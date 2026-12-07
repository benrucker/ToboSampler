// The sampler itself: ToboSampler.jsfx, unchanged, running in an EEL2 runtime (ysfx). This class is everything the
// shell needs to reach it: audio and MIDI in and out, the sliders, the saved state, the memory the JSFX shares with the
// video side (gmem), and running a line of the JSFX's own code.
#pragma once

#include "ysfx.h"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tobo {

struct TimeInfo {
    double tempo = 120;
    bool playing = false;
    bool recording = false;
    double timeSeconds = 0;
    double beatPosition = 0;
    int timeSigNum = 4;
    int timeSigDen = 4;
};

struct SliderInfo {
    int index = 0;                 // 0-based (slider1 = 0)
    std::string name;
    double min = 0, max = 1, def = 0, inc = 0;
    bool isEnum = false;
    std::vector<std::string> enumNames;
};

class Engine {
public:
    Engine();
    ~Engine();

    // Loads and compiles the JSFX, runs its @init. `dataRoot` is where its pictures are (the folder holding "gfx").
    bool load(const std::string &jsfxPath);
    const std::string &lastError() const { return m_error; }
    bool isLoaded() const { return m_ready; }

    // The rate and the block: may be called again at any time (the JSFX reads them every block).
    void prepare(double sampleRate, int blockSize);

    // ---- audio thread ----
    void sendMidi(int offset, const uint8_t *data, int size);
    // Fills `outs`; silence when the state is being saved or loaded at that moment.
    void process(const TimeInfo &time, float *const *outs, int numOuts, int numFrames);

    // ---- sliders ----
    const std::vector<SliderInfo> &sliders() const { return m_sliders; }
    double sliderValue(int index) const;
    void setSliderValue(int index, double value);          // (as automation: no notification back)
    // What the panel changed since the last call: bit i of mask[i / 64] for slider i. `touched` holds the sliders
    // that are held right now (a knob being dragged).
    void fetchSliderChanges(uint64_t changed[4], uint64_t touched[4]);
    bool fetchWantUndoPoint();

    // ---- state: the sliders and the JSFX's @serialize data ----
    std::vector<uint8_t> saveState();
    bool loadState(const uint8_t *data, size_t size);

    // ---- inside ----
    ysfx_t *fx() { return m_fx; }
    double *var(const char *name);                         // null when the JSFX has no such variable
    double readVar(const char *name);
    double mem(uint32_t addr);
    void setMem(uint32_t addr, double value);
    double gmem(uint32_t addr);
    void setGmem(uint32_t addr, double value);
    void readGmem(uint32_t addr, double *dest, uint32_t count);
    // A piece of the JSFX's language that may use its functions and variables; run it from one thread only.
    int compile(const char *code);                         // a handle, or -1 (lastError says why)
    void run(int handle);

    // The path of the file that is loaded (what the JSFX tells the video side), UTF-8; empty when none.
    std::string loadedPath();
    // Asks the JSFX to load a file (as its Open Sample does).
    void requestLoad(const std::string &pathUtf8);

    // The instance's own name for the shared memory (so two instances do not talk over each other).
    const std::string &gmemName() const { return m_gmemName; }

private:
    void loaderThread();

    ysfx_t *m_fx = nullptr;
    bool m_ready = false;
    std::string m_error;
    std::string m_gmemName;
    void **m_gmemCtx = nullptr;
    std::vector<SliderInfo> m_sliders;
    std::vector<void *> m_codes;
    std::mutex m_processLock;        // the audio against saving / loading the state
    std::thread m_loader;
    std::atomic<bool> m_quit{false};
    int m_loaderCode = -1;
    double m_sampleRate = 44100;
    int m_blockSize = 512;
};

} // namespace tobo
