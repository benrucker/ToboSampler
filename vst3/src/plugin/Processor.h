// The plugin as the host sees it: an instrument with the sampler's 142 sliders as its parameters, and after them the two
// opacities of the video side. The sampler itself is the JSFX, running in the engine; this is the glue to the host, plus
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
    int exportSize = 0;            // 0 the file's own, 1 1920x1080, 2 1280x720, 3 1080x1920, 4 1080x1080
    int exportFps = 0;             // 0 the file's own, then 24, 25, 30, 50, 60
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
    // The picture in a window of its own.
    void showMonitorWindow(bool show);
    bool monitorWindowShown() const { return m_monitorWindow != nullptr; }
    // The shape of the monitor's picture follows the export size, and what it shows follows the scope.
    void applyMonitorAspect();
    // Tell the host that something it saves has changed.
    void stateChanged();
    static void exportSizeOf(int choice, int &w, int &h);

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
    std::unique_ptr<juce::Component> m_monitorWindow;
    double m_ownTime = 0;
    std::vector<float> m_scratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ToboProcessor)
};
