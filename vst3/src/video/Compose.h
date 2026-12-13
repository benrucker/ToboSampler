// One picture of the output, made the way REAPER's video processor made it: the single picture, the grid of the chord
// video, the blended layers of the grain video, each turned and mirrored as the note asks.
#pragma once

#include "VideoSource.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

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

// How a sampler's pictures sit in the frame (saved with the sampler).
struct Layout {
    double x = 0, y = 0;   // where their middle is, from the frame's middle: in frame widths to the right, heights down
    double scale = 1;      // 1: as large as the frame
    int pivot = 0;         // a mirrored picture turns over: 0 where it is, 1 about the middle line of the whole frame
    int cols = 0, rows = 0; // the grid of the chord video; 0: as many as the pictures need

    bool operator==(const Layout &o) const
    {
        return x == o.x && y == o.y && scale == o.scale && pivot == o.pivot && cols == o.cols && rows == o.rows;
    }
    bool operator!=(const Layout &o) const { return !(*this == o); }
    // Within what the window offers.
    Layout limited() const;
    // The columns and rows that `n` pictures are laid out in.
    void grid(int n, int &c, int &r) const;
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

    // What is under the pictures: black, nothing (see-through: alpha is 255 where a picture is and 0 elsewhere), or
    // whatever `dst` holds already (not for the layers of the grain video, which are an average of their own).
    enum class Ground { Black, Clear, Keep };

    // BGRA.
    void render(const Scene &scene, uint8_t *dst, int w, int h, int stride, Ground ground = Ground::Black, const Layout &layout = Layout{});

private:
    // The frame being drawn into.
    struct Frame {
        uint8_t *px;
        int stride, w, h;
        bool mirrorAboutMiddle;
    };
    VideoSource *source(int slot, int total);
    // Into the area (x, y, w, h) of the frame; what falls outside the frame is left out.
    void blit(int slot, int total, const SlotView &v, const Frame &f, int x, int y, int w, int h, double alpha);

    std::string m_path;
    bool m_ok = false;
    VideoInfo m_info;
    std::unique_ptr<VideoSource> m_src[16];
    int m_unused[16] = {};         // pictures drawn since that one's decoder was last asked for anything
    int m_threadsFor = 0;
};

// ---------------------------------------------------------------- several samplers, one over the other

enum class Blend { Normal, Screen, Add, Multiply, Lighten, Darken, Difference, Count };

// One sampler's pictures as a layer of the stack.
struct LayerView {
    uint64_t key = 0;          // whose it is
    std::string path;
    Scene scene;
    double opacity = 1;
    int blend = 0;
    Layout layout;

    bool operator==(const LayerView &o) const
    {
        return key == o.key && opacity == o.opacity && blend == o.blend && path == o.path && scene == o.scene && layout == o.layout;
    }
};

class LayerStack {
public:
    // The compositor of a layer's file, opened when first asked for. Null when the file has no pictures.
    Compositor *layer(uint64_t key, const std::string &path);
    // Lets go of the files of everyone not named.
    void keepOnly(const std::vector<uint64_t> &keys);
    void clear() { m_comp.clear(); }

    // BGRA, opaque: the layers from the first (the bottom) to the last, on black. `master`: the opacity of all of it
    // together (below 1 it fades to black).
    void render(const std::vector<LayerView> &layers, uint8_t *dst, int w, int h, int stride, double master = 1.0);

private:
    std::map<uint64_t, std::unique_ptr<Compositor>> m_comp;
    std::vector<uint8_t> m_scratch;
};

} // namespace tobo
