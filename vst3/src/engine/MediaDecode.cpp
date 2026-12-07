#include "MediaDecode.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/samplefmt.h>
}

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

#if defined(_WIN32)
#   include <windows.h>
#endif

struct ysfx_audio_reader_s {
    std::vector<double> data;     // interleaved
    uint32_t channels = 0;
    double sampleRate = 0;
    uint64_t pos = 0;             // values read so far
    uint64_t total = 0;           // values the file holds (more than data when the decoding stopped at the limit)
};
namespace tobo {

// ---------------------------------------------------------------- the libraries

#if defined(_WIN32)
static std::wstring moduleDirectoryW()
{
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)&moduleDirectoryW, &mod);
    std::wstring path(32768, L'\0');
    DWORD n = GetModuleFileNameW(mod, path.data(), (DWORD)path.size());
    path.resize(n);
    size_t cut = path.find_last_of(L"\\/");
    if (cut != std::wstring::npos)
        path.resize(cut);
    return path;
}

std::string moduleDirectory()
{
    std::wstring w = moduleDirectoryW();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

bool ffmpegAvailable()
{
    // The libraries are linked delay-loaded: Windows would look for them next to the host's program, not next to the
    // plugin. Loading each by its full path first makes the later look-up by name find the loaded one.
    static std::once_flag once;
    static bool ok = false;
    std::call_once(once, [] {
        const std::wstring dir = moduleDirectoryW();
        static const wchar_t *names[] = {L"avutil-60.dll", L"swresample-6.dll", L"swscale-9.dll", L"avcodec-62.dll", L"avformat-62.dll"};
        bool all = true;
        for (const wchar_t *name : names) {
            std::wstring full = dir + L"\\" + name;
            if (!LoadLibraryExW(full.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH))
                all = false;
        }
        if (all)
            av_log_set_level(AV_LOG_QUIET);
        ok = all;
    });
    return ok;
}
#else
std::string moduleDirectory() { return "."; }
bool ffmpegAvailable() { return true; }
#endif

// ---------------------------------------------------------------- the sound of a file

using Reader = ysfx_audio_reader_s;

static bool hasSuffix(const char *path, const char *suffix)
{
    size_t n = strlen(path), m = strlen(suffix);
    if (n < m + 1 || path[n - m - 1] != '.')
        return false;
    for (size_t i = 0; i < m; ++i) {
        char c = path[n - m + i];
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c != suffix[i])
            return false;
    }
    return true;
}

static bool canHandle(const char *path)
{
    // (text and raw data files are ysfx's own; everything else is tried as media)
    if (hasSuffix(path, "txt") || hasSuffix(path, "raw"))
        return false;
    return ffmpegAvailable();
}

template <class T, class F> static void appendSamples(std::vector<double> &out, const AVFrame *fr, int ch, bool planar, F conv)
{
    const int n = fr->nb_samples;
    size_t base = out.size();
    out.resize(base + (size_t)n * ch);
    double *dst = out.data() + base;
    if (planar) {
        for (int c = 0; c < ch; ++c) {
            const T *src = (const T *)fr->extended_data[c];
            for (int i = 0; i < n; ++i)
                dst[(size_t)i * ch + c] = conv(src[i]);
        }
    } else {
        const T *src = (const T *)fr->extended_data[0];
        for (size_t i = 0, e = (size_t)n * ch; i < e; ++i)
            dst[i] = conv(src[i]);
    }
}

static ysfx_audio_reader_t *openReader(const char *path)
{
    if (!ffmpegAvailable())
        return nullptr;

    AVFormatContext *fmt = nullptr;
    if (avformat_open_input(&fmt, path, nullptr, nullptr) < 0)
        return nullptr;

    Reader *rd = nullptr;
    AVCodecContext *ctx = nullptr;
    AVPacket *pkt = nullptr;
    AVFrame *fr = nullptr;

    do {
        if (avformat_find_stream_info(fmt, nullptr) < 0)
            break;
        const AVCodec *codec = nullptr;
        int si = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (si < 0 || !codec)
            break;
        for (unsigned i = 0; i < fmt->nb_streams; ++i)
            fmt->streams[i]->discard = ((int)i == si) ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
        AVStream *st = fmt->streams[si];
        ctx = avcodec_alloc_context3(codec);
        if (!ctx || avcodec_parameters_to_context(ctx, st->codecpar) < 0)
            break;
        ctx->pkt_timebase = st->time_base;
        if (avcodec_open2(ctx, codec, nullptr) < 0)
            break;
        pkt = av_packet_alloc();
        fr = av_frame_alloc();
        if (!pkt || !fr)
            break;

        rd = new Reader;
        const uint64_t limitFrames = kMaxSampleFrames + 4096;
        bool hitLimit = false;
        bool eof = false;

        auto take = [&](const AVFrame *f) {
            const int ch = f->ch_layout.nb_channels;
            if (ch < 1 || f->nb_samples < 1)
                return;
            if (rd->channels == 0) {
                rd->channels = (uint32_t)ch;
                rd->sampleRate = f->sample_rate > 0 ? f->sample_rate : ctx->sample_rate;
                rd->data.reserve((size_t)std::min<uint64_t>(limitFrames, 1 << 22) * ch / 4);
            }
            if ((uint32_t)ch != rd->channels)
                return;                           // (a stream that changes its channels midway: those parts are left out)
            const AVSampleFormat sf = (AVSampleFormat)f->format;
            const bool planar = av_sample_fmt_is_planar(sf) != 0;
            switch (av_get_packed_sample_fmt(sf)) {
            case AV_SAMPLE_FMT_U8:  appendSamples<uint8_t>(rd->data, f, ch, planar, [](uint8_t v) { return ((int)v - 128) / 128.0; }); break;
            case AV_SAMPLE_FMT_S16: appendSamples<int16_t>(rd->data, f, ch, planar, [](int16_t v) { return v / 32768.0; }); break;
            case AV_SAMPLE_FMT_S32: appendSamples<int32_t>(rd->data, f, ch, planar, [](int32_t v) { return v / 2147483648.0; }); break;
            case AV_SAMPLE_FMT_S64: appendSamples<int64_t>(rd->data, f, ch, planar, [](int64_t v) { return (double)v / 9223372036854775808.0; }); break;
            case AV_SAMPLE_FMT_FLT: appendSamples<float>(rd->data, f, ch, planar, [](float v) { return (double)v; }); break;
            case AV_SAMPLE_FMT_DBL: appendSamples<double>(rd->data, f, ch, planar, [](double v) { return v; }); break;
            default: break;
            }
            if (rd->data.size() / rd->channels >= limitFrames)
                hitLimit = true;
        };

        while (!eof && !hitLimit) {
            int r = av_read_frame(fmt, pkt);
            if (r < 0) {
                avcodec_send_packet(ctx, nullptr);          // drain
                eof = true;
            } else {
                if (pkt->stream_index == si)
                    avcodec_send_packet(ctx, pkt);
                av_packet_unref(pkt);
            }
            while (!hitLimit && avcodec_receive_frame(ctx, fr) >= 0) {
                take(fr);
                av_frame_unref(fr);
            }
        }

        if (rd->channels == 0 || rd->data.empty()) {
            delete rd;
            rd = nullptr;
            break;
        }
        // (values that are not numbers would poison the analysis)
        for (double &v : rd->data)
            if (!(v == v) || v > 1e6 || v < -1e6)
                v = 0;

        rd->total = rd->data.size();
        if (hitLimit) {
            // the whole length, for what the sampler says about a file it had to cut
            double dur = 0;
            if (st->duration > 0 && st->time_base.den > 0)
                dur = st->duration * av_q2d(st->time_base);
            else if (fmt->duration > 0)
                dur = fmt->duration / (double)AV_TIME_BASE;
            uint64_t est = (uint64_t)(dur * rd->sampleRate) * rd->channels;
            rd->total = std::max<uint64_t>(rd->total, est);
        }
    } while (false);

    if (fr) av_frame_free(&fr);
    if (pkt) av_packet_free(&pkt);
    if (ctx) avcodec_free_context(&ctx);
    avformat_close_input(&fmt);
    return rd;
}

static void closeReader(ysfx_audio_reader_t *reader)
{
    delete reader;
}

static ysfx_audio_file_info_t readerInfo(ysfx_audio_reader_t *reader)
{
    ysfx_audio_file_info_t info;
    info.channels = reader->channels;
    info.sample_rate = reader->sampleRate;
    return info;
}

static uint64_t readerAvail(ysfx_audio_reader_t *reader)
{
    return reader->total > reader->pos ? reader->total - reader->pos : 0;
}

static void readerRewind(ysfx_audio_reader_t *reader)
{
    reader->pos = 0;
}

static uint64_t readerRead(ysfx_audio_reader_t *reader, ysfx_real *samples, uint64_t count)
{
    uint64_t have = reader->data.size() > reader->pos ? reader->data.size() - reader->pos : 0;
    uint64_t n = std::min(have, count);
    if (n > 0)
        memcpy(samples, reader->data.data() + reader->pos, (size_t)n * sizeof(double));
    reader->pos += n;
    return n;
}

ysfx_audio_format_t ffmpegAudioFormat()
{
    ysfx_audio_format_t f;
    f.can_handle = &canHandle;
    f.open = &openReader;
    f.close = &closeReader;
    f.info = &readerInfo;
    f.avail = &readerAvail;
    f.rewind = &readerRewind;
    f.read = &readerRead;
    return f;
}

} // namespace tobo
