#include "VideoSource.h"
#include "engine/MediaDecode.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <list>
#include <vector>

namespace tobo {

bool isVideoFile(const std::string &path)
{
    static const char *exts[] = {"mp4", "mov", "m4v", "mkv", "webm", "avi", "wmv", "mpg", "mpeg", "flv"};
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos)
        return false;
    std::string e = path.substr(dot + 1);
    for (char &c : e)
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
    for (const char *x : exts)
        if (e == x)
            return true;
    return false;
}

// The pictures all the open sources keep, together: with many of them open (many samplers, the chord video's sixteen
// pictures of each) every one keeps fewer.
static std::atomic<int> g_open{0};
constexpr size_t kAllCaches = (size_t)768 << 20;
constexpr size_t kLeastCache = (size_t)8 << 20;

struct VideoSource::Impl {
    AVFormatContext *fmt = nullptr;
    AVCodecContext *dec = nullptr;
    AVFrame *frame = nullptr;
    AVPacket *pkt = nullptr;
    SwsContext *sws = nullptr;
    int stream = -1;
    double tb = 0;                 // seconds in one unit of the stream's time
    double origin = 0;             // the stream's time at the sampler's zero
    int rot = 0;                   // quarter turns clockwise to show it upright
    VideoInfo info;
    double frameDur = 1.0 / 30;
    bool haveFrame = false;        // `frame` holds picture number `frameKey`
    int64_t frameKey = -1;
    bool draining = false;

    struct Pic {
        int64_t key;
        int w, h;
        std::vector<uint8_t> px;
    };
    std::list<Pic> cache;          // newest first; of every size asked for
    size_t cacheBytes = 0;
    int cw = 0, ch = 0;            // the size being asked for
    size_t cacheLimit = 0;
    bool counted = false;

    size_t limit() const
    {
        const size_t n = (size_t)std::max(1, g_open.load(std::memory_order_relaxed));
        return std::min(cacheLimit, std::max(kAllCaches / n, kLeastCache));
    }

    // Room for a picture of `bytes`: the oldest go (one always stays beside the new one).
    void makeRoom(size_t bytes)
    {
        const size_t most = limit();
        while (cache.size() >= 2 && cacheBytes + bytes > most) {
            cacheBytes -= cache.back().px.size();
            cache.pop_back();
        }
    }
    std::vector<uint8_t> tmp;

    ~Impl() { closeAll(); }

    void closeAll()
    {
        if (sws) sws_freeContext(sws);
        if (frame) av_frame_free(&frame);
        if (pkt) av_packet_free(&pkt);
        if (dec) avcodec_free_context(&dec);
        if (fmt) avformat_close_input(&fmt);
        sws = nullptr;
        stream = -1;
        haveFrame = false;
        frameKey = -1;
        draining = false;
        cache.clear();
        cacheBytes = 0;
        if (counted) {
            counted = false;
            g_open.fetch_sub(1, std::memory_order_relaxed);
        }
    }

    // The next picture of the file into `frame`.
    bool decodeNext()
    {
        for (;;) {
            int r = avcodec_receive_frame(dec, frame);
            if (r == 0) {
                int64_t pts = frame->best_effort_timestamp;
                if (pts == AV_NOPTS_VALUE)
                    frameKey = frameKey + 1;
                else
                    frameKey = (int64_t)std::floor((pts * tb - origin) / frameDur + 0.5);
                haveFrame = true;
                return true;
            }
            if (r != AVERROR(EAGAIN) || draining) {
                haveFrame = false;
                return false;
            }
            for (;;) {
                r = av_read_frame(fmt, pkt);
                if (r < 0) {
                    draining = true;
                    avcodec_send_packet(dec, nullptr);
                    break;
                }
                if (pkt->stream_index == stream) {
                    avcodec_send_packet(dec, pkt);
                    av_packet_unref(pkt);
                    break;
                }
                av_packet_unref(pkt);
            }
        }
    }

    void seekTo(int64_t key)
    {
        int64_t ts = (int64_t)std::floor((origin + (double)key * frameDur) / tb);
        av_seek_frame(fmt, stream, ts, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(dec);
        draining = false;
        haveFrame = false;
        frameKey = -1;
    }

    // `frame`, scaled and turned upright, kept under `key`.
    const uint8_t *keep(int64_t key)
    {
        const int w = cw, h = ch;
        const bool side = (rot & 1) != 0;
        const int sw = side ? h : w, sh = side ? w : h;
        sws = sws_getCachedContext(sws, frame->width, frame->height, (AVPixelFormat)frame->format, sw, sh, AV_PIX_FMT_BGRA,
                                   SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!sws)
            return nullptr;

        const size_t bytes = (size_t)w * h * 4;
        makeRoom(bytes);
        cache.emplace_front();
        Pic &pic = cache.front();
        pic.key = key;
        pic.w = w;
        pic.h = h;
        pic.px.resize(bytes);
        cacheBytes += bytes;

        if (rot == 0) {
            uint8_t *dst[4] = {pic.px.data(), nullptr, nullptr, nullptr};
            int ls[4] = {w * 4, 0, 0, 0};
            sws_scale(sws, frame->data, frame->linesize, 0, frame->height, dst, ls);
        } else {
            tmp.resize((size_t)sw * sh * 4);
            uint8_t *dst[4] = {tmp.data(), nullptr, nullptr, nullptr};
            int ls[4] = {sw * 4, 0, 0, 0};
            sws_scale(sws, frame->data, frame->linesize, 0, frame->height, dst, ls);
            const uint32_t *s = (const uint32_t *)tmp.data();
            uint32_t *d = (uint32_t *)pic.px.data();
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    int sx, sy;
                    if (rot == 1) { sx = y; sy = sh - 1 - x; }
                    else if (rot == 2) { sx = sw - 1 - x; sy = sh - 1 - y; }
                    else { sx = sw - 1 - y; sy = x; }
                    d[(size_t)y * w + x] = s[(size_t)sy * sw + sx];
                }
            }
        }
        return pic.px.data();
    }
};

VideoSource::VideoSource() : d(new Impl) {}
VideoSource::~VideoSource() {}

bool VideoSource::isOpen() const { return d->stream >= 0; }
const VideoInfo &VideoSource::info() const { return d->info; }
void VideoSource::close() { d->closeAll(); }

bool VideoSource::open(const std::string &path, int threads, size_t cacheBytes)
{
    close();
    if (!ffmpegAvailable())
        return false;
    Impl &m = *d;
    m.cacheLimit = cacheBytes;

    if (avformat_open_input(&m.fmt, path.c_str(), nullptr, nullptr) < 0)
        return false;
    if (avformat_find_stream_info(m.fmt, nullptr) < 0) {
        close();
        return false;
    }
    const AVCodec *codec = nullptr;
    int vs = av_find_best_stream(m.fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (vs < 0 || !codec) {
        close();
        return false;
    }
    AVStream *st = m.fmt->streams[vs];
    if (st->disposition & AV_DISPOSITION_ATTACHED_PIC) {       // (a cover picture is not a video)
        close();
        return false;
    }
    m.dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(m.dec, st->codecpar);
    m.dec->thread_count = threads;
    m.dec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    if (avcodec_open2(m.dec, codec, nullptr) < 0) {
        close();
        return false;
    }
    for (unsigned i = 0; i < m.fmt->nb_streams; ++i)
        if ((int)i != vs)
            m.fmt->streams[i]->discard = AVDISCARD_ALL;

    m.frame = av_frame_alloc();
    m.pkt = av_packet_alloc();
    m.tb = av_q2d(st->time_base);

    // The sampler counts from the first sample of the sound.
    double origin = (st->start_time != AV_NOPTS_VALUE) ? st->start_time * m.tb : 0;
    int as = av_find_best_stream(m.fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (as >= 0 && m.fmt->streams[as]->start_time != AV_NOPTS_VALUE)
        origin = m.fmt->streams[as]->start_time * av_q2d(m.fmt->streams[as]->time_base);
    m.origin = origin;

    AVRational fr = av_guess_frame_rate(m.fmt, st, nullptr);
    if (fr.num <= 0 || fr.den <= 0 || av_q2d(fr) > 1000)
        fr = AVRational{30, 1};
    m.info.fpsNum = fr.num;
    m.info.fpsDen = fr.den;
    m.info.fps = av_q2d(fr);
    m.frameDur = 1.0 / m.info.fps;

    m.rot = 0;
    if (const AVPacketSideData *sd = av_packet_side_data_get(st->codecpar->coded_side_data, st->codecpar->nb_coded_side_data,
                                                             AV_PKT_DATA_DISPLAYMATRIX)) {
        if (sd->size >= 9 * sizeof(int32_t)) {
            double theta = -av_display_rotation_get((const int32_t *)sd->data);
            if (std::isfinite(theta))
                m.rot = (((int)std::lround(theta / 90.0)) % 4 + 4) % 4;
        }
    }

    int w = m.dec->width, h = m.dec->height;
    AVRational sar = av_guess_sample_aspect_ratio(m.fmt, st, nullptr);
    if (sar.num > 0 && sar.den > 0 && sar.num != sar.den)
        w = (int)std::lround(w * av_q2d(sar));
    if (m.rot & 1)
        std::swap(w, h);
    m.info.width = std::max(2, w);
    m.info.height = std::max(2, h);
    m.info.duration = (m.fmt->duration != AV_NOPTS_VALUE) ? (double)m.fmt->duration / AV_TIME_BASE : 0;
    m.stream = vs;
    m.counted = true;
    g_open.fetch_add(1, std::memory_order_relaxed);
    return true;
}

const uint8_t *VideoSource::frameAt(double t, int w, int h)
{
    Impl &m = *d;
    if (m.stream < 0 || w < 1 || h < 1)
        return nullptr;
    m.cw = w;
    m.ch = h;
    if (!(t >= 0))
        t = 0;
    if (m.info.duration > 0 && t > m.info.duration - m.frameDur)
        t = std::max(0.0, m.info.duration - m.frameDur);
    const int64_t want = (int64_t)std::floor(t / m.frameDur + 1e-4);

    for (auto it = m.cache.begin(); it != m.cache.end(); ++it) {
        if (it->key == want && it->w == w && it->h == h) {
            if (it != m.cache.begin())
                m.cache.splice(m.cache.begin(), m.cache, it);
            return m.cache.front().px.data();
        }
    }

    if (m.haveFrame && m.frameKey == want)
        return m.keep(want);

    const int64_t ahead = (int64_t)std::ceil(m.info.fps);
    bool jumped = false;
    if (!m.haveFrame || m.frameKey > want || want - m.frameKey > ahead) {
        m.seekTo(want);
        jumped = true;
    }
    // After a jump, the pictures just before are kept as well: playing backwards asks for them next.
    const size_t bytes = (size_t)w * h * 4;
    const int64_t back = std::max<int64_t>(3, jumped ? std::min<int64_t>(48, (int64_t)(m.limit() / bytes) / 2) : 0);

    for (int guard = 0; guard < 100000; ++guard) {
        if (!m.decodeNext())
            break;
        if (m.frameKey >= want)
            break;
        if (m.frameKey >= want - back)
            m.keep(m.frameKey);
    }
    if (!m.haveFrame || !m.frame->data[0]) {
        // The file ended before that picture: the last one there was stays, and answers for this one from now on.
        for (auto it = m.cache.begin(); it != m.cache.end(); ++it) {
            if (it->w != w || it->h != h)
                continue;
            Impl::Pic copy = *it;
            copy.key = want;
            m.makeRoom(copy.px.size());
            m.cacheBytes += copy.px.size();
            m.cache.push_front(std::move(copy));
            return m.cache.front().px.data();
        }
        return nullptr;
    }
    return m.keep(want);
}

} // namespace tobo
