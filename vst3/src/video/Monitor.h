// The live picture: what REAPER's video window showed while playing. A thread reads where the samplers say every
// picture is and composes it for whoever is looking (the dock, the window of its own): this sampler alone, or the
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
    ~Monitor() override;

    // Who is looking, and how many pixels they have for it. The thread rests while nobody is.
    void setClient(void *who, int pixelW, int pixelH);
    void removeClient(void *who);
    // The shape of the picture: 0 for the video file's own (in the stack: the bottom one's).
    void setAspect(int w, int h);
    // Every sampler, or this one alone.
    void setAll(bool all);

    juce::Image image();
    Status status();

private:
    void run() override;

    Engine &m_engine;
    StageMember &m_member;
    juce::CriticalSection m_lock;
    std::map<void *, std::pair<int, int>> m_clients;
    int m_aspectW = 0, m_aspectH = 0;
    bool m_all = true;
    juce::Image m_image;
    Status m_status;
};

} // namespace tobo
