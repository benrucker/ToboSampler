// A capture pass: while it is armed and the transport runs, the sampler writes down where every picture was, 120 times
// a second (its record log, the one REAPER's render script read), and the sound it made is kept beside it. What comes
// out is a take: everything the export needs to make the video afterwards.
#pragma once

#include "engine/Engine.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace tobo {

constexpr double kRecHz = 120.0;
constexpr uint32_t kRecBase = 1000000;

struct Take {
    int stride = 2;                // values a point: 2 one picture, 17 the chord video, 33 the grain video
    int nslot = 1;
    bool layers = false;
    double id = 0;
    double tStart = 0;             // song position where the pass began (s)
    int64_t kmin = 0, kmax = 0;    // points held: kmin..kmax (point k is song position k / 120)
    std::vector<double> log;
    std::string videoPath;
    bool full = false;             // the log ran out of room before the pass ended

    juce::File audioFile;          // the sampler's sound: float32, stereo, no header; none when nothing was kept
    double audioRate = 0;
    double audioT0 = 0;            // song position of its first sample
    int64_t audioFrames = 0;

    ~Take();
    double seconds() const { return (double)kmax / kRecHz - tStart; }
};

class Capture : private juce::Thread {
public:
    enum class State { Idle, Armed, Recording, Finishing };

    explicit Capture(Engine &engine);
    ~Capture() override;

    // ---- message thread ----
    void arm();
    void stop();                               // ends the pass, or takes the arming back
    void poll();                               // about 30 times a second
    State state() const { return m_state; }
    double seconds() const { return m_seconds; }
    juce::String message() const { return m_message; }
    std::shared_ptr<const Take> take() const { return m_take; }
    void dropTake() { m_take.reset(); }

    // ---- audio thread ----
    void audioBlock(const TimeInfo &time, const float *left, const float *right, int numFrames, double sampleRate, bool offline);

private:
    void run() override;
    void beginFinish();
    void complete();
    void closeAudio(bool keep);

    struct Marker {
        double pos;
        double rate;
        int frames;
    };

    Engine &m_engine;
    State m_state = State::Idle;
    double m_id = 0;
    double m_seconds = 0;
    juce::String m_message;
    std::shared_ptr<const Take> m_take;
    juce::uint32 m_finishAt = 0;
    juce::uint32 m_stoppedSince = 0;

    std::atomic<bool> m_audioOn{false};
    std::atomic<bool> m_playing{false};
    std::atomic<juce::uint32> m_lastBlock{0};

    juce::AbstractFifo m_sampleFifo;
    std::vector<float> m_samples;              // interleaved stereo
    juce::AbstractFifo m_markerFifo;
    std::vector<Marker> m_markers;

    juce::CriticalSection m_fileLock;
    std::unique_ptr<juce::FileOutputStream> m_out;
    juce::File m_file;
    bool m_haveT0 = false;
    double m_t0 = 0, m_rate = 0;
    int64_t m_fileFrames = 0;
    std::vector<float> m_chunk;
};

} // namespace tobo
