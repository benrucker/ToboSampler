// Every Bebo Sampler in the host at once. REAPER put the pictures of all its tracks into one video; here each sampler
// is a layer of a stack, and any one of them can show the whole stack and export it. The samplers find each other in
// this list (they all live in the host's one process).
#pragma once

#include "Capture.h"
#include "Compose.h"
#include "Export.h"

#include <atomic>
#include <functional>
#include <vector>

namespace tobo {

// How a sampler sits in the stack (saved with the sampler).
struct LayerSettings {
    int order = -1;            // its place, 0 the bottom; below 0: not placed yet (it goes on top)
    double opacity = 1.0;      // (these two as StageMember has them at the moment)
    double master = 1.0;
    int blend = 0;             // Blend
    int silent = 0;            // while no note sounds: 0 by its place (the bottom stays, the rest hide), 1 stays, 2 hides
    Layout layout;             // where its pictures are in the frame
};

// What a sampler hands to the stage. It stays where it is for as long as it is on the stage.
struct StageMember {
    StageMember();

    Engine *engine = nullptr;
    Capture *capture = nullptr;
    std::function<void()> changed;     // (message thread) the stage changed what this sampler saves

    // What the host automates, from any thread (its audio thread too), 0..1: this sampler's opacity in the stack, and
    // its say in the opacity of the whole picture (every sampler has one; they multiply).
    std::atomic<double> opacity{1.0}, master{1.0};

    const uint64_t uid;

private:
    friend class Stage;
    LayerSettings layer;
    uint64_t seq = 0;
    double pathCount = -1;
    int pathAge = 1000;
    std::string path;
};

// A sampler as it is at this moment.
struct LiveLayer {
    uint64_t uid = 0;
    std::string path;
    bool video = false;
    Scene scene;               // every picture, sounding or not
    unsigned sounding = 0;     // bit k: a note holds picture k
    double opacity = 1;
    double master = 1;         // its say in the opacity of the whole picture
    int blend = 0;
    bool hide = false;         // pictures without a note are not shown
    Layout layout;

    // The scene as the stack shows it.
    Scene shown() const;
};

class Stage {
public:
    static Stage &get();

    void join(StageMember &m);
    void leave(StageMember &m);

    // ---- any thread ----
    // The samplers from the bottom of the stack up. With `only`: that one alone, with its own layout
    // and opacities and nothing of the stack's (no blend, no hiding).
    void live(std::vector<LiveLayer> &out, StageMember *only);
    LayerSettings settings(const StageMember &m);
    // (the order is left alone)
    void setLook(StageMember &m, double opacity, int blend, int silent);
    void setMaster(StageMember &m, double master);
    void setOrder(StageMember &m, int order);
    void setLayout(StageMember &m, const Layout &layout);
    // Which place of how many. `keeps`: it is the lowest sampler with pictures, the one that stays when left to itself.
    void place(StageMember &m, int &index, int &count, bool &keeps);

    // ---- message thread ----
    // One step up (+1) or down (-1) the stack.
    void move(StageMember &m, int delta);
    // The whole stack turned over: the front becomes the back.
    void reverse();

    struct Summary {
        int samplers = 0;
        int withVideo = 0;
        Capture::State state = Capture::State::Idle;
        double seconds = 0;        // of the pass being recorded
        int takes = 0;             // samplers holding a take
        int videoTakes = 0;
        double takeSeconds = 0;    // from the first take's start to the last one's end
        juce::String message;
    };
    Summary summary();
    void armAll();
    void stopAll();
    // The takes of all samplers as the layers of one export, from the bottom up.
    void exportLayers(std::vector<ExportLayer> &out);

private:
    Stage() = default;
    void sort();
    void writeOrder();
    void refreshPath(StageMember &m);

    juce::CriticalSection m_lock;
    std::vector<StageMember *> m_members;      // from the bottom up
    uint64_t m_seq = 0;
};

} // namespace tobo
