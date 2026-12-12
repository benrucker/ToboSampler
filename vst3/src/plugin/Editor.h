// The plugin's window: the sampler's panel, and beside it the video dock (which folds away behind a rail). A click on
// the panel's logo lays the About card over it.
#pragma once

#include "About.h"
#include "PanelView.h"
#include "Processor.h"
#include "VideoDock.h"

#include <juce_audio_processors/juce_audio_processors.h>

class ToboEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit ToboEditor(ToboProcessor &p);
    ~ToboEditor() override;

    void paint(juce::Graphics &g) override;
    void resized() override;

    void showAbout(bool show);
    bool aboutShown() const { return m_about && m_about->isVisible(); }

    static constexpr int kPanelW = 1152;        // the panel's own measure, as in the JSFX
    static constexpr int kPanelH = 636;
    static constexpr int kPanelHKeys = 752;     // with its keyboard shown
    static constexpr int kRailW = 22;

private:
    class Rail;

    void timerCallback() override;
    int unitsWide() const;
    int unitsHigh() const { return m_keys ? kPanelHKeys : kPanelH; }
    void applySize();
    void toggleDock();
    void openSample();

    ToboProcessor &m_proc;
    std::unique_ptr<PanelView> m_panel;
    std::unique_ptr<Rail> m_rail;
    std::unique_ptr<VideoDock> m_dock;
    std::unique_ptr<AboutCard> m_about;     // (made when first asked for)
    std::unique_ptr<juce::FileChooser> m_chooser;
    bool m_keys = false;
    bool m_applying = false;
    double m_openSeen = 0;
};
