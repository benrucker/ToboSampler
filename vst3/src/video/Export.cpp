#include "Export.h"
#include "Compose.h"
#include "engine/MediaDecode.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace tobo {

namespace {

constexpr int kOutRate = 48000;

// ---------------------------------------------------------------- where every picture is, frame by frame

struct SlotTrack {
    std::vector<double> want;      // NaN: nothing
    std::vector<float> weight;
    std::vector<uint8_t> turn;
    std::vector<uint8_t> on;       // 1: a note holds the picture in that frame
};

struct Plan {
    int nslot = 1;
    bool layers = false;
    int64_t fa = 0, fb = -1;       // the frames the take covers
    SlotTrack slot[16];
};

struct Log {
    const Take &t;
    explicit Log(const Take &take) : t(take) {}

    const double *point(int64_t k) const
    {
        if (k < t.kmin || k > t.kmax)
            return nullptr;
        const double *p = t.log.data() + (size_t)((k - t.kmin) * t.stride);
        return p[0] == t.id ? p : nullptr;
    }
    bool raw(int64_t k, int s, double &v) const
    {
        const double *p = point(k);
        if (!p)
            return false;
        v = p[1 + s];
        return true;
    }
    // The position without the turn that rides on it.
    bool grid(int64_t k, int s, double &v) const
    {
        if (!raw(k, s, v))
            return false;
        if (v >= 0)
            v -= 1000000.0 * std::floor(v / 1000000.0);
        return true;
    }
    bool turnAt(double tm, int s, int &turn) const
    {
        double v;
        if (!raw((int64_t)std::floor(tm * kRecHz + 0.5), s, v) || !(v >= 0))
            return false;
        turn = (int)std::floor(v / 1000000.0);
        return true;
    }
    double weight(int64_t k, int s) const
    {
        if (!t.layers)
            return 0;
        const double *p = point(k);
        return p ? p[17 + s] : 0;
    }
    bool headAt(double tm, int s, double &v) const
    {
        const double x = tm * kRecHz;
        const int64_t k = (int64_t)std::floor(x);
        double a, b;
        if (grid(k, s, a) && grid(k + 1, s, b) && a >= 0 && b >= a && b - a < 0.1) {
            v = a + (b - a) * (x - (double)k);
            return true;
        }
        return grid((int64_t)std::floor(x + 0.5), s, v);
    }
};

// The pictures of a take for `nf` frames that begin at song position `T0`.
void makePlan(const Take &take, double fps, double T0, int64_t nf, Plan &plan)
{
    const Log log(take);
    plan.nslot = take.nslot;
    plan.layers = take.layers;
    plan.fa = std::max<int64_t>(0, (int64_t)std::floor((take.tStart - T0) * fps));
    plan.fb = std::min<int64_t>(nf - 1, (int64_t)std::floor(((double)take.kmax / kRecHz - T0) * fps));
    const int64_t fa = plan.fa, fb = plan.fb;
    const double none = std::numeric_limits<double>::quiet_NaN();

    for (int s = 0; s < take.nslot; ++s) {
        SlotTrack &tr = plan.slot[s];
        tr.want.assign((size_t)nf, none);
        tr.weight.assign((size_t)nf, 0.0f);
        tr.turn.assign((size_t)nf, 0);
        tr.on.assign((size_t)nf, 0);

        double first = none;
        int64_t ffirst = -1;
        for (int64_t f = fa; f <= fb; ++f) {
            const double tm = T0 + ((double)f + 0.5) / fps;
            double h;
            if (log.headAt(tm, s, h) && h >= 0) {
                tr.want[(size_t)f] = h;
                tr.on[(size_t)f] = 1;
                if (ffirst < 0) {
                    first = h;
                    ffirst = f;
                }
                if (take.layers)
                    tr.weight[(size_t)f] = (float)log.weight((int64_t)std::floor(tm * kRecHz + 0.5), s);
            }
        }
        if (ffirst < 0)
            continue;                                   // never played: its place stays black

        // A picture stays where it stopped. The single picture also shows before its first note.
        const int64_t from = take.nslot == 1 ? fa : ffirst;
        double last = first;
        for (int64_t f = from; f <= fb; ++f) {
            if (std::isnan(tr.want[(size_t)f]))
                tr.want[(size_t)f] = last;
            else
                last = tr.want[(size_t)f];
        }
        int lt = -1;
        for (int64_t f = ffirst; f <= fb; ++f) {
            int tv;
            if (log.turnAt(T0 + ((double)f + 0.5) / fps, s, tv))
                lt = tv;
            tr.turn[(size_t)f] = (uint8_t)(lt >= 0 ? (lt & 7) : 0);
        }
        for (int64_t f = from; f < ffirst; ++f)
            tr.turn[(size_t)f] = tr.turn[(size_t)ffirst];
    }
}

// ---------------------------------------------------------------- the file

struct Out {
    AVFormatContext *oc = nullptr;
    AVCodecContext *venc = nullptr, *aenc = nullptr;
    AVStream *vst = nullptr, *ast = nullptr;
    AVFrame *vframe = nullptr, *aframe = nullptr;
    AVPacket *pkt = nullptr;
    SwsContext *sws = nullptr;
    SwrContext *swr = nullptr;
    AVAudioFifo *fifo = nullptr;

    // a sound file as the sound
    AVFormatContext *afmt = nullptr;
    AVCodecContext *adec = nullptr;
    AVFrame *ain = nullptr;
    AVPacket *apkt = nullptr;
    int astream = -1;

    // the takes' own sound: every one of them, added up
    struct Raw {
        std::unique_ptr<juce::FileInputStream> in;
        double start = 0;          // where in the file (frames) the video begins
        double ratio = 1;          // its frames to one frame of the mix
        int64_t frames = 0;
        std::vector<float> buf;
    };
    std::vector<Raw> raws;
    int64_t rawDone = 0, rawNeed = 0;
    std::vector<float> rawBuf;

    int64_t totalOut = 0, produced = 0, encoded = 0;
    bool srcEnd = true;
    std::vector<float> bufL, bufR;
    bool failed = false;

    ~Out()
    {
        if (sws) sws_freeContext(sws);
        if (swr) swr_free(&swr);
        if (fifo) av_audio_fifo_free(fifo);
        if (vframe) av_frame_free(&vframe);
        if (aframe) av_frame_free(&aframe);
        if (ain) av_frame_free(&ain);
        if (pkt) av_packet_free(&pkt);
        if (apkt) av_packet_free(&apkt);
        if (venc) avcodec_free_context(&venc);
        if (aenc) avcodec_free_context(&aenc);
        if (adec) avcodec_free_context(&adec);
        if (afmt) avformat_close_input(&afmt);
        if (oc) {
            if (oc->pb)
                avio_closep(&oc->pb);
            avformat_free_context(oc);
        }
    }

    void drain(AVCodecContext *enc, AVStream *st)
    {
        while (avcodec_receive_packet(enc, pkt) == 0) {
            av_packet_rescale_ts(pkt, enc->time_base, st->time_base);
            pkt->stream_index = st->index;
            if (av_interleaved_write_frame(oc, pkt) < 0)
                failed = true;
            av_packet_unref(pkt);
        }
    }

    void pushConverted(const uint8_t **in, int nin)
    {
        if (!swr)
            return;
        const int cap = swr_get_out_samples(swr, nin) + 256;
        bufL.resize((size_t)cap);
        bufR.resize((size_t)cap);
        uint8_t *outp[2] = {(uint8_t *)bufL.data(), (uint8_t *)bufR.data()};
        int got = swr_convert(swr, outp, cap, in, nin);
        if (got <= 0)
            return;
        got = (int)std::min<int64_t>(got, totalOut - produced);
        if (got > 0) {
            av_audio_fifo_write(fifo, (void **)outp, got);
            produced += got;
        }
    }

    void produceRaw()
    {
        if (rawDone >= rawNeed) {
            pushConverted(nullptr, 0);
            srcEnd = true;
            return;
        }
        const int n = (int)std::min<int64_t>(4096, rawNeed - rawDone);
        rawBuf.assign((size_t)n * 2, 0.0f);
        for (Raw &r : raws) {
            // The stretch of the file these frames come from (at another rate than the mix: a line between neighbours).
            const bool same = r.ratio == 1.0;
            const double p0 = r.start + (double)rawDone * r.ratio;
            const int64_t at = same ? (int64_t)std::llround(p0) : (int64_t)std::floor(p0);
            const int span = same ? n : (int)std::ceil((double)n * r.ratio) + 2;
            r.buf.assign((size_t)span * 2, 0.0f);
            const int64_t a = std::max<int64_t>(at, 0), b = std::min<int64_t>(at + span, r.frames);
            if (b <= a)
                continue;
            r.in->setPosition(a * 8);
            r.in->read(r.buf.data() + (size_t)(a - at) * 2, (int)((b - a) * 8));
            if (same) {
                for (size_t i = 0; i < (size_t)n * 2; ++i)
                    rawBuf[i] += r.buf[i];
                continue;
            }
            for (int i = 0; i < n; ++i) {
                const double p = r.start + (double)(rawDone + i) * r.ratio - (double)at;
                const int64_t i0 = std::min<int64_t>(span - 2, std::max<int64_t>(0, (int64_t)std::floor(p)));
                const float t = (float)std::min(1.0, std::max(0.0, p - (double)i0));
                rawBuf[(size_t)i * 2] += r.buf[(size_t)i0 * 2] * (1.0f - t) + r.buf[(size_t)i0 * 2 + 2] * t;
                rawBuf[(size_t)i * 2 + 1] += r.buf[(size_t)i0 * 2 + 1] * (1.0f - t) + r.buf[(size_t)i0 * 2 + 3] * t;
            }
        }
        const uint8_t *in[1] = {(const uint8_t *)rawBuf.data()};
        pushConverted(in, n);
        rawDone += n;
    }

    void produceFile()
    {
        for (int guard = 0; guard < 100000; ++guard) {
            int r = avcodec_receive_frame(adec, ain);
            if (r == 0) {
                if (!swr) {
                    AVChannelLayout stereo;
                    av_channel_layout_default(&stereo, 2);
                    AVChannelLayout inl;
                    if (ain->ch_layout.nb_channels > 0 && ain->ch_layout.order != AV_CHANNEL_ORDER_UNSPEC)
                        av_channel_layout_copy(&inl, &ain->ch_layout);
                    else
                        av_channel_layout_default(&inl, std::max(1, ain->ch_layout.nb_channels));
                    swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_FLTP, kOutRate, &inl, (AVSampleFormat)ain->format,
                                        ain->sample_rate, 0, nullptr);
                    if (!swr || swr_init(swr) < 0) {
                        if (swr) swr_free(&swr);
                        srcEnd = true;
                        return;
                    }
                }
                pushConverted((const uint8_t **)ain->extended_data, ain->nb_samples);
                av_frame_unref(ain);
                return;
            }
            if (r != AVERROR(EAGAIN)) {
                pushConverted(nullptr, 0);
                srcEnd = true;
                return;
            }
            r = av_read_frame(afmt, apkt);
            if (r < 0) {
                avcodec_send_packet(adec, nullptr);
                continue;
            }
            if (apkt->stream_index == astream)
                avcodec_send_packet(adec, apkt);
            av_packet_unref(apkt);
        }
        srcEnd = true;
    }

    // The sound up to `target` samples of the output made and encoded.
    void audioAdvance(int64_t target, bool final)
    {
        if (!aenc)
            return;
        while (!srcEnd && produced < std::min(target, totalOut)) {
            if (rawNeed > 0)
                produceRaw();
            else
                produceFile();
        }
        if (produced >= totalOut)
            srcEnd = true;
        const int fs = aenc->frame_size > 0 ? aenc->frame_size : 1024;
        for (;;) {
            const int have = av_audio_fifo_size(fifo);
            if (have < fs && !(final && have > 0))
                break;
            if (av_frame_make_writable(aframe) < 0)
                break;
            const int n = std::min(have, fs);
            av_audio_fifo_read(fifo, (void **)aframe->data, n);
            if (n < fs)
                av_samples_set_silence(aframe->data, n, fs - n, 2, AV_SAMPLE_FMT_FLTP);
            aframe->pts = encoded;
            encoded += fs;
            if (avcodec_send_frame(aenc, aframe) < 0)
                break;
            drain(aenc, ast);
        }
    }
};

} // namespace

// ---------------------------------------------------------------- the thread

Exporter::Exporter() : juce::Thread("TOBO export") {}

Exporter::~Exporter()
{
    stopThread(10000);
}

bool Exporter::start(std::shared_ptr<const Take> take, const ExportSettings &settings)
{
    if (!take)
        return false;
    ExportLayer one;
    one.take = std::move(take);
    one.alone = true;
    return start(std::vector<ExportLayer>{one}, settings);
}

bool Exporter::start(std::vector<ExportLayer> layers, const ExportSettings &settings)
{
    layers.erase(std::remove_if(layers.begin(), layers.end(), [](const ExportLayer &l) { return !l.take; }), layers.end());
    if (isThreadRunning() || layers.empty())
        return false;
    m_layers = std::move(layers);
    m_settings = settings;
    m_progress = 0;
    m_finished = false;
    {
        const juce::ScopedLock lock(m_lock);
        m_error.clear();
    }
    startThread();
    return true;
}

void Exporter::cancel()
{
    signalThreadShouldExit();
}

juce::String Exporter::error() const
{
    const juce::ScopedLock lock(m_lock);
    return m_error;
}

void Exporter::run()
{
    juce::String err = work();
    if (err.isNotEmpty())
        juce::File(juce::String::fromUTF8(m_settings.outPath.c_str())).deleteFile();
    {
        const juce::ScopedLock lock(m_lock);
        m_error = err;
    }
    m_layers.clear();
    m_finished = true;
}

juce::String Exporter::work()
{
    if (!ffmpegAvailable())
        return "The video libraries are missing.";

    // The layers that have pictures, from the bottom up. The video is as long as all the takes together: from where
    // the first began in the song to where the last ended.
    struct Pic {
        const ExportLayer *layer;
        uint64_t key;
        Plan plan;
    };
    LayerStack stack;
    std::vector<Pic> pics;
    double T0 = 0, T1 = 0;
    for (size_t i = 0; i < m_layers.size(); ++i) {
        const Take &take = *m_layers[i].take;
        const double a = take.tStart, b = (double)take.kmax / kRecHz;
        T0 = i == 0 ? a : std::min(T0, a);
        T1 = i == 0 ? b : std::max(T1, b);
        if (isVideoFile(take.videoPath) && stack.layer(i + 1, take.videoPath))
            pics.push_back(Pic{&m_layers[i], i + 1, Plan{}});
    }
    if (pics.empty())
        return m_layers.size() == 1 ? "The video file could not be opened." : "None of the video files could be opened.";
    const VideoInfo vi = stack.layer(pics[0].key, pics[0].layer->take->videoPath)->info();

    int W = m_settings.width > 0 ? m_settings.width : vi.width;
    int H = m_settings.height > 0 ? m_settings.height : vi.height;
    W = std::max(16, W & ~1);
    H = std::max(16, H & ~1);
    int fn = m_settings.fpsNum > 0 ? m_settings.fpsNum : vi.fpsNum;
    int fd = m_settings.fpsNum > 0 ? std::max(1, m_settings.fpsDen) : vi.fpsDen;
    if (fn <= 0 || fd <= 0) {
        fn = 30;
        fd = 1;
    }
    const double fps = (double)fn / fd;

    const int64_t frames = (int64_t)std::floor((T1 - T0) * fps) + 1;
    if (frames < 1)
        return "The capture holds no pictures.";
    for (Pic &p : pics)
        makePlan(*p.layer->take, fps, T0, frames, p.plan);
    const double seconds = (double)frames / fps;

    Out o;
    const char *path = m_settings.outPath.c_str();
    if (avformat_alloc_output_context2(&o.oc, nullptr, "mp4", path) < 0 || !o.oc)
        return "The file could not be made.";
    o.pkt = av_packet_alloc();

    // ---- pictures
    const AVCodec *vc = avcodec_find_encoder_by_name("libx264");
    const bool x264 = vc != nullptr;
    if (!vc)
        vc = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!vc)
        return "No H.264 encoder.";
    o.venc = avcodec_alloc_context3(vc);
    o.venc->width = W;
    o.venc->height = H;
    o.venc->time_base = AVRational{fd, fn};
    o.venc->framerate = AVRational{fn, fd};
    o.venc->pix_fmt = AV_PIX_FMT_YUV420P;
    o.venc->colorspace = AVCOL_SPC_BT709;
    o.venc->color_primaries = AVCOL_PRI_BT709;
    o.venc->color_trc = AVCOL_TRC_BT709;
    o.venc->color_range = AVCOL_RANGE_MPEG;
    if (o.oc->oformat->flags & AVFMT_GLOBALHEADER)
        o.venc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    {
        AVDictionary *opts = nullptr;
        if (x264) {
            av_dict_set(&opts, "preset", "medium", 0);
            av_dict_set(&opts, "crf", "18", 0);
        } else {
            o.venc->bit_rate = (int64_t)(W * (double)H * fps * 0.12);
        }
        const int r = avcodec_open2(o.venc, vc, &opts);
        av_dict_free(&opts);
        if (r < 0)
            return "The video encoder did not start.";
    }
    o.vst = avformat_new_stream(o.oc, nullptr);
    o.vst->time_base = o.venc->time_base;
    avcodec_parameters_from_context(o.vst->codecpar, o.venc);

    o.vframe = av_frame_alloc();
    o.vframe->format = AV_PIX_FMT_YUV420P;
    o.vframe->width = W;
    o.vframe->height = H;
    if (av_frame_get_buffer(o.vframe, 0) < 0)
        return "Out of memory.";
    o.sws = sws_getContext(W, H, AV_PIX_FMT_BGRA, W, H, AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!o.sws)
        return "Out of memory.";
    sws_setColorspaceDetails(o.sws, sws_getCoefficients(SWS_CS_DEFAULT), 1, sws_getCoefficients(SWS_CS_ITU709), 0, 0, 1 << 16, 1 << 16);

    // ---- sound
    bool wantAudio = false;
    if (m_settings.audio == 0) {
        // Every take's sound (a sampler without pictures is heard too), at the rate of the first.
        double rate = 0;
        for (const ExportLayer &l : m_layers) {
            const Take &take = *l.take;
            if (!take.audioFile.existsAsFile() || take.audioFrames < 1 || !(take.audioRate > 0))
                continue;
            Out::Raw r;
            r.in.reset(new juce::FileInputStream(take.audioFile));
            if (!r.in->openedOk())
                continue;
            if (rate == 0)
                rate = take.audioRate;
            r.frames = take.audioFrames;
            r.ratio = take.audioRate / rate;
            r.start = (T0 - take.audioT0) * take.audioRate;
            o.raws.push_back(std::move(r));
        }
        if (!o.raws.empty()) {
            o.rawNeed = (int64_t)std::ceil(seconds * rate);
            AVChannelLayout stereo;
            av_channel_layout_default(&stereo, 2);
            swr_alloc_set_opts2(&o.swr, &stereo, AV_SAMPLE_FMT_FLTP, kOutRate, &stereo, AV_SAMPLE_FMT_FLT, (int)std::lround(rate), 0, nullptr);
            if (o.swr && swr_init(o.swr) >= 0)
                wantAudio = true;
            else
                o.rawNeed = 0;
        }
    } else if (m_settings.audio == 1 && !m_settings.audioPath.empty()) {
        if (avformat_open_input(&o.afmt, m_settings.audioPath.c_str(), nullptr, nullptr) < 0)
            return "The sound file could not be opened.";
        if (avformat_find_stream_info(o.afmt, nullptr) < 0)
            return "The sound file could not be read.";
        const AVCodec *dc = nullptr;
        o.astream = av_find_best_stream(o.afmt, AVMEDIA_TYPE_AUDIO, -1, -1, &dc, 0);
        if (o.astream < 0 || !dc)
            return "The sound file holds no sound.";
        o.adec = avcodec_alloc_context3(dc);
        avcodec_parameters_to_context(o.adec, o.afmt->streams[o.astream]->codecpar);
        if (avcodec_open2(o.adec, dc, nullptr) < 0)
            return "The sound file could not be decoded.";
        o.ain = av_frame_alloc();
        o.apkt = av_packet_alloc();
        wantAudio = true;
    }
    if (wantAudio) {
        const AVCodec *ac = avcodec_find_encoder(AV_CODEC_ID_AAC);
        if (!ac)
            return "No AAC encoder.";
        o.aenc = avcodec_alloc_context3(ac);
        o.aenc->sample_rate = kOutRate;
        av_channel_layout_default(&o.aenc->ch_layout, 2);
        o.aenc->sample_fmt = AV_SAMPLE_FMT_FLTP;
        o.aenc->bit_rate = 256000;
        o.aenc->time_base = AVRational{1, kOutRate};
        if (o.oc->oformat->flags & AVFMT_GLOBALHEADER)
            o.aenc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if (avcodec_open2(o.aenc, ac, nullptr) < 0)
            return "The sound encoder did not start.";
        o.ast = avformat_new_stream(o.oc, nullptr);
        o.ast->time_base = o.aenc->time_base;
        avcodec_parameters_from_context(o.ast->codecpar, o.aenc);

        const int fs = o.aenc->frame_size > 0 ? o.aenc->frame_size : 1024;
        o.aframe = av_frame_alloc();
        o.aframe->nb_samples = fs;
        o.aframe->format = AV_SAMPLE_FMT_FLTP;
        o.aframe->sample_rate = kOutRate;
        av_channel_layout_copy(&o.aframe->ch_layout, &o.aenc->ch_layout);
        if (av_frame_get_buffer(o.aframe, 0) < 0)
            return "Out of memory.";
        o.fifo = av_audio_fifo_alloc(AV_SAMPLE_FMT_FLTP, 2, kOutRate);
        o.totalOut = (int64_t)std::ceil(seconds * kOutRate);
        o.srcEnd = false;
    }

    if (avio_open(&o.oc->pb, path, AVIO_FLAG_WRITE) < 0)
        return "The file could not be written there.";
    {
        AVDictionary *fo = nullptr;
        av_dict_set(&fo, "movflags", "+faststart", 0);
        const int r = avformat_write_header(o.oc, &fo);
        av_dict_free(&fo);
        if (r < 0)
            return "The file could not be started.";
    }

    // ---- frame by frame
    std::vector<uint8_t> canvas((size_t)W * H * 4);
    std::vector<LayerView> views;
    for (int64_t f = 0; f < frames; ++f) {
        if (threadShouldExit())
            return "Cancelled.";

        // (the whole picture's opacity: every sampler has a say in it, one without pictures too)
        const double tm = T0 + ((double)f + 0.5) / fps;
        double master = 1;
        for (const ExportLayer &l : m_layers)
            master *= l.take->lookAt(tm, 1, l.master);

        views.clear();
        for (const Pic &p : pics) {
            if (f < p.plan.fa || f > p.plan.fb)
                continue;                               // (the song is not in this take here)
            LayerView v;
            v.key = p.key;
            v.path = p.layer->take->videoPath;
            v.opacity = p.layer->alone ? 1.0 : p.layer->take->lookAt(tm, 0, p.layer->opacity);
            v.layout = p.layer->layout;
            v.blend = p.layer->blend;
            v.scene.n = p.plan.nslot;
            v.scene.layers = p.plan.layers;
            for (int s = 0; s < p.plan.nslot; ++s) {
                const SlotTrack &tr = p.plan.slot[s];
                if (tr.want.empty() || std::isnan(tr.want[(size_t)f]))
                    continue;
                if (p.layer->hide && !p.plan.layers && !tr.on[(size_t)f])
                    continue;
                v.scene.slot[s].head = tr.want[(size_t)f];
                v.scene.slot[s].weight = tr.weight[(size_t)f];
                v.scene.slot[s].turn = tr.turn[(size_t)f];
            }
            views.push_back(std::move(v));
        }
        stack.render(views, canvas.data(), W, H, W * 4, master);

        if (av_frame_make_writable(o.vframe) < 0)
            return "Out of memory.";
        const uint8_t *src[4] = {canvas.data(), nullptr, nullptr, nullptr};
        const int srcLine[4] = {W * 4, 0, 0, 0};
        sws_scale(o.sws, src, srcLine, 0, H, o.vframe->data, o.vframe->linesize);
        o.vframe->pts = f;
        if (avcodec_send_frame(o.venc, o.vframe) < 0)
            return "The video encoder stopped.";
        o.drain(o.venc, o.vst);

        o.audioAdvance((int64_t)std::ceil((double)(f + 1) / fps * kOutRate), false);
        if (o.failed)
            return "Writing the file failed (is the disk full?).";
        m_progress = (float)((double)(f + 1) / (double)frames);
    }

    avcodec_send_frame(o.venc, nullptr);
    o.drain(o.venc, o.vst);
    if (o.aenc) {
        o.audioAdvance(o.totalOut, true);
        avcodec_send_frame(o.aenc, nullptr);
        o.drain(o.aenc, o.ast);
    }
    if (av_write_trailer(o.oc) < 0 || o.failed)
        return "Writing the file failed (is the disk full?).";
    avio_closep(&o.oc->pb);
    m_progress = 1;
    return {};
}

} // namespace tobo
