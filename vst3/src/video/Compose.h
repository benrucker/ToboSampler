// One picture of the output, made the way REAPER's video processor made it: the single picture, the grid of the chord
// video, the blended layers of the grain video, each turned and mirrored as the note asks.
#pragma once

#include "VideoSource.h"
#include <memory>
#include <string>

namespace tobo {

struct SlotView {
    double head = -1;      // seconds of the file; below 0: nothing to show
    double weight = 0;     // layers only
    int turn = 0;          // 0..7 (quarter turns clockwise, +4 mirrored)
};

struct Scene {
    int n = 1;             // pictures (1: the single one; 2..16: grid or layers)
    bool layers = false;
    SlotView slot[16];

    bool operator==(const Scene &o) const;
    bool operator!=(const Scene &o) const { return !(*this == o); }
};

class Compositor {
public:
    Compositor();
    ~Compositor();

    // Empty path: no file. True when the file has pictures.
    bool setFile(const std::string &pathUtf8);
    const std::string &file() const { return m_path; }
    bool ok() const { return m_ok; }
    const VideoInfo &info() const { return m_info; }

    // BGRA, opaque.
    void render(const Scene &scene, uint8_t *dst, int w, int h, int stride);

private:
    VideoSource *source(int slot, int total);
    void blit(int slot, int total, const SlotView &v, uint8_t *dst, int stride, int x, int y, int w, int h, double alpha);

    std::string m_path;
    bool m_ok = false;
    VideoInfo m_info;
    std::unique_ptr<VideoSource> m_src[16];
    int m_threadsFor = 0;
};

} // namespace tobo
