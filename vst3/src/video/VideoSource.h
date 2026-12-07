// The pictures of a video file: the frame shown at a time of the file, at the size asked for. One of these per picture
// on the screen (the chord video and the grain video show the same file at up to 16 positions at once).
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace tobo {

struct VideoInfo {
    int width = 0, height = 0;         // as shown (the file's rotation and pixel shape applied)
    int fpsNum = 30, fpsDen = 1;
    double fps = 30;
    double duration = 0;               // s
};

// By its extension (the list REAPER's script used).
bool isVideoFile(const std::string &path);

class VideoSource {
public:
    VideoSource();
    ~VideoSource();

    // `threads`: of the decoder (0 = its own choice); `cacheBytes`: pictures kept for going back to them.
    bool open(const std::string &pathUtf8, int threads, size_t cacheBytes);
    void close();
    bool isOpen() const;
    const VideoInfo &info() const;

    // The picture at `t` (seconds of the file's sound, as the sampler counts them), scaled to w x h: BGRA, w * 4 bytes a
    // row. Stays valid until the next call. Null when there is none.
    const uint8_t *frameAt(double t, int w, int h);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace tobo
