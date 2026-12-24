// The plugin as the host sees it: an instrument with the sampler's sliders as its parameters (the first 142, then the two
// opacities of the video side, then the sliders added since, so that no parameter ever moves). The sampler itself is the JSFX, running in the engine; this is the glue to the host, plus
// the video side (monitor, capture, export), which lives here and not in the window so that it goes on while the window
// is closed.
#pragma once

#include "engine/Engine.h"
#include "video/Capture.h"
#include "video/Export.h"
#include "video/Monitor.h"
#include "video/Stage.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

class SliderParam;

// What the window remembers (saved with the project).
struct UiSettings {
    double scale = 1.0;            // the panel: 1 is 1152 points wide
    bool dockOpen = true;
    int exportAudio = 0;           // 0 the sampler's sound, 1 a sound file, 2 none
    juce::String exportAudioFile;
    juce::String exportFolder;
    int scope = 0;                 // the video side shows and exports: 0 every sampler as a stack, 1 this one alone
};

// The panel's picture: kept here, the JSFX expects what it drew to still be there the next time it is shown.
struct PanelBuffer {
    std::vector<uint32_t> pixels;
    int width = 0, height = 0;
};

class ToboProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    ToboProcessor();
    ~ToboProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Bebo Sampler"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &dest) override;
    void setStateInformation(const void *data, int size) override;

    // ---- for the window ----
    tobo::Engine &engine() { return m_engine; }
    tobo::Capture &capture() { return m_capture; }
    tobo::Monitor &monitor() { return m_monitor; }
    tobo::Exporter &exporter() { return m_exporter; }
    // This sampler among all the samplers of the host.
    tobo::StageMember &member() { return m_member; }
    UiSettings &ui() { return m_ui; }
    PanelBuffer &panelBuffer() { return m_panel; }
    // The video opacities as the host's parameters: this sampler's in the stack, and the whole picture's.
    juce::AudioProcessorParameter *opacityParam() { return m_opacityParam; }
    juce::AudioProcessorParameter *masterParam() { return m_masterParam; }
    const juce::String &loadError() const { return m_loadError; }
    // The compositor: the one window of all samplers (it opens with this sampler picked).
    void showCompositor();
    bool compositorShown() const;
    // (message thread) The sampler whose member of the stage that is. Null when it has gone.
    static ToboProcessor *ofMember(uint64_t uid);
    // VIDEO TRACKS and NOTE TURN are the sampler's own settings (the panel's options hold them too).
    int videoTracks();                 // 1..16; 0 when there is no sampler
    void setVideoTracks(int n);
    bool videoGrid();                  // (from two tracks on; the grain video's pictures are layers, not a grid)
    int videoTurn();                   // 0..3; below 0 when there is no such slider
    void setVideoTurn(int choice);
    // What the monitor shows follows the scope.
    void applyScope();
    // Tell the host that something it saves has changed.
    void stateChanged();

private:
    void timerCallback() override;

    tobo::Engine m_engine;
    tobo::Capture m_capture;
    tobo::StageMember m_member;
    tobo::Monitor m_monitor;
    tobo::Exporter m_exporter;
    UiSettings m_ui;
    PanelBuffer m_panel;
    juce::String m_loadError;
    std::vector<SliderParam *> m_params;
    std::vector<juce::uint32> m_gestureAt;     // 0: no gesture open
    juce::AudioProcessorParameter *m_opacityParam = nullptr, *m_masterParam = nullptr;
    int m_turnSlider = -1;
    double *m_tracksVar = nullptr;
    double m_ownTime = 0;
    std::vector<float> m_scratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ToboProcessor)
};
