// The live picture: what REAPER's video window showed while playing. A thread reads where the samplers say every
// picture is and composes it for whoever is looking (a sampler's dock, the compositor): one sampler alone, or the
// stack of every sampler in the host.
#pragma once

#include "Compose.h"
#include "Stage.h"
#include "engine/Engine.h"
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include <map>

namespace tobo {

class Monitor : private juce::Thread, public juce::ChangeBroadcaster {
public:
    struct Status {
        // this sampler's own sample
        bool video = false;
        juce::String file;
        int width = 0, height = 0;
        double fps = 0, duration = 0;
        int mode = 0;              // 0 none, 1 one picture, 2 grid, 3 layers
        int n = 1;
        // what is shown
        bool picture = false;
        int samplers = 0;          // how many have pictures in it
    };

    Monitor(Engine &engine, StageMember &member);
    // No sampler's own: the whole stack, always (the compositor's).
    Monitor();
    ~Monitor() override;

    // Who is looking, and how many pixels they have for it. The thread rests while nobody is.
    void setClient(void *who, int pixelW, int pixelH);
    void removeClient(void *who);
    // Every sampler, or this one alone (the shape of the picture is the stage's frame either way).
    void setAll(bool all);

    juce::Image image();
    Status status();
    // How large the pictures of that sampler's file are, once it is in the picture. False while it is not known.
    bool sizeOf(uint64_t uid, int &width, int &height);

private:
    void run() override;

    struct Sized {
        uint64_t uid;
        int width, height;
        bool operator==(const Sized &o) const { return uid == o.uid && width == o.width && height == o.height; }
    };

    Engine *m_engine = nullptr;        // (both null: nobody's own)
    StageMember *m_member = nullptr;
    juce::CriticalSection m_lock;
    std::map<void *, std::pair<int, int>> m_clients;
    bool m_all = true;
    juce::Image m_image;
    Status m_status;
    std::vector<Sized> m_sizes;
};

} // namespace tobo
