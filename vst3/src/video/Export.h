// Takes made into a video file: H.264 and AAC in an MP4, the pictures placed by the rules of REAPER's render script.
// One take is one sampler's video. Several are the samplers of the host as layers, one over the other, each at its
// own place in the song.
#pragma once

#include "Capture.h"
#include "Compose.h"
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace tobo {

struct ExportLayer {
    std::shared_ptr<const Take> take;
    // The opacities as they stand now: this layer's, and its share of the whole picture's (the shares of all layers
    // multiply). One that the host moved during the capture is exported as it moved, whatever stands here.
    double opacity = 1;
    double master = 1;
    bool alone = false;        // exported as if there were no stack: its own opacity is left out
    int blend = 0;             // Blend
    bool hide = false;         // its pictures show only while their note sounds
    Layout layout;
};

struct ExportSettings {
    int width = 0, height = 0;         // 0: the size of the video file (of the bottom layer)
    int fpsNum = 0, fpsDen = 1;        // 0: the rate of the video file (of the bottom layer)
    int audio = 0;                     // 0 the samplers' sound, 1 a sound file, 2 none
    std::string audioPath;             // (its start is where the capture began)
    std::string outPath;
};

class Exporter : private juce::Thread {
public:
    Exporter();
    ~Exporter() override;

    bool start(std::shared_ptr<const Take> take, const ExportSettings &settings);
    // From the bottom layer up.
    bool start(std::vector<ExportLayer> layers, const ExportSettings &settings);
    void cancel();
    bool running() const { return isThreadRunning(); }
    float progress() const { return m_progress.load(); }
    // After it ended: empty when the file was written, else what went wrong.
    juce::String error() const;
    bool finished() const { return m_finished.load(); }
    const ExportSettings &settings() const { return m_settings; }

private:
    void run() override;
    juce::String work();

    std::vector<ExportLayer> m_layers;
    ExportSettings m_settings;
    std::atomic<float> m_progress{0};
    std::atomic<bool> m_finished{false};
    juce::CriticalSection m_lock;
    juce::String m_error;
};

} // namespace tobo
