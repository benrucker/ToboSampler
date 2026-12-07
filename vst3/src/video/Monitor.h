// The live picture: what REAPER's video window showed while playing. A thread reads where the sampler says every
// picture is and composes it for whoever is looking (the dock, the window of its own).
#pragma once

#include "Compose.h"
#include "engine/Engine.h"
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include <map>

namespace tobo {

class Monitor : private juce::Thread, public juce::ChangeBroadcaster {
public:
    struct Status {
        bool video = false;
        juce::String file;
        int width = 0, height = 0;
        double fps = 0, duration = 0;
        int mode = 0;              // 0 none, 1 one picture, 2 grid, 3 layers
        int n = 1;
    };

    explicit Monitor(Engine &engine);
    ~Monitor() override;

    // Who is looking, and how many pixels they have for it. The thread rests while nobody is.
    void setClient(void *who, int pixelW, int pixelH);
    void removeClient(void *who);
    // The shape of the picture: 0 for the video file's own.
    void setAspect(int w, int h);

    juce::Image image();
    Status status();

private:
    void run() override;

    Engine &m_engine;
    juce::CriticalSection m_lock;
    std::map<void *, std::pair<int, int>> m_clients;
    int m_aspectW = 0, m_aspectH = 0;
    juce::Image m_image;
    Status m_status;
};

} // namespace tobo
