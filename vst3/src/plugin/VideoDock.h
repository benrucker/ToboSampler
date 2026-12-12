// The video side of the window: the picture as it plays (what REAPER's video window showed), the stack that the
// samplers of the host make together, the capture pass and the export to a video file (what REAPER's render did).
#pragma once

#include "Processor.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

// The live picture, in the dock and in the window of its own.
class MonitorView : public juce::Component, private juce::ChangeListener {
public:
    explicit MonitorView(tobo::Monitor &m);
    ~MonitorView() override;
    void paint(juce::Graphics &g) override;
    void resized() override { refreshClient(); }
    void parentHierarchyChanged() override { refreshClient(); }
    void visibilityChanged() override { refreshClient(); }
    // Tells the monitor how many pixels this view has (or that it is not shown).
    void refreshClient();

private:
    void changeListenerCallback(juce::ChangeBroadcaster *) override { repaint(); }
    tobo::Monitor &m_monitor;
};

// The exported file as something to drag into the host.
class FileChip : public juce::Component {
public:
    void setFile(const juce::File &f);
    void paint(juce::Graphics &g) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &) override { m_dragging = false; }

private:
    juce::File m_file;
    bool m_dragging = false;
};

// A step up or down the stack.
class StepButton : public juce::Button {
public:
    explicit StepButton(bool up) : juce::Button(up ? "up" : "down"), m_up(up) {}
    void paintButton(juce::Graphics &g, bool over, bool down) override;

private:
    bool m_up;
};

class VideoDock : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 360;

    explicit VideoDock(ToboProcessor &p);
    ~VideoDock() override;

    void paint(juce::Graphics &g) override;
    void resized() override;
    // The window changed its scale: the monitor has another number of pixels.
    void layoutChanged();

private:
    void timerCallback() override;
    void refresh();
    void setScope(int scope);
    void lookChanged();
    void captureClicked();
    void exportClicked();
    void audioChoiceChanged();
    void showAudioName();
    // What an export would hold now, from the bottom up.
    void exportLayers(std::vector<tobo::ExportLayer> &out);
    void startExport(const juce::File &out);

    ToboProcessor &m_proc;
    theme::Look m_look;
    MonitorView m_monitor;
    juce::TextButton m_scopeAll{"ALL SAMPLERS"}, m_scopeThis{"THIS ONE"};
    juce::TextButton m_popout{"POP OUT"};
    StepButton m_up{true}, m_down{false};
    juce::Slider m_opacity;
    juce::ComboBox m_blend, m_silent;
    juce::TextButton m_capture{"ARM CAPTURE"};
    juce::ComboBox m_size, m_fps, m_audio;
    juce::TextButton m_export{"EXPORT MP4..."};
    juce::TextButton m_show{"SHOW IN FOLDER"};
    FileChip m_chip;
    std::unique_ptr<juce::FileChooser> m_chooser;

    juce::String m_info1, m_info2, m_place, m_capStatus, m_capHint, m_expStatus;
    bool m_capLive = false, m_expError = false, m_canExport = false;
    juce::File m_lastOut;
    bool m_wasExporting = false;
    int m_blink = 0;
};
