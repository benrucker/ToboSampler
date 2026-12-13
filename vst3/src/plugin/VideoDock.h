// The video side of the window: the picture as it plays (what REAPER's video window showed), the stack that the
// samplers of the host make together, the capture pass and the export to a video file (what REAPER's render did).
#pragma once

#include "Processor.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

// The live picture, in the dock and in the window of its own. This sampler's pictures are laid out in it by hand: a
// drag moves them in the frame, the wheel makes them larger or smaller, a double click puts them back.
class MonitorView : public juce::Component, private juce::ChangeListener, private juce::Timer {
public:
    explicit MonitorView(ToboProcessor &p);
    ~MonitorView() override;
    void paint(juce::Graphics &g) override;
    void resized() override { refreshClient(); }
    void parentHierarchyChanged() override { refreshClient(); }
    void visibilityChanged() override { refreshClient(); }
    // Tells the monitor how many pixels this view has (or that it is not shown: the host may hide the window and say
    // nothing, so this is asked again every so often).
    void refreshClient();

    void mouseDown(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &e) override;
    void mouseDoubleClick(const juce::MouseEvent &e) override;
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster *) override { repaint(); }
    void timerCallback() override { refreshClient(); }
    // Where the frame is drawn in this view.
    juce::Rectangle<float> frameArea();
    bool canLayOut();

    ToboProcessor &m_proc;
    tobo::Monitor &m_monitor;
    tobo::Layout m_from;
    bool m_moving = false, m_moved = false;
    int m_toldW = 0, m_toldH = 0;      // what the monitor was last told (0: that nobody is looking)
};

// A number to drag: sideways changes it, the wheel too, a double click puts it back.
class DragNumber : public juce::Component {
public:
    DragNumber(const juce::String &label, double low, double high, double rest, const juce::String &unit, bool signedText);
    double value() const { return m_value; }
    // (says nothing)
    void setValue(double v);
    bool held() const { return m_held; }
    std::function<void()> onChange;        // as it changes
    std::function<void()> onDone;          // let go

    void paint(juce::Graphics &g) override;
    void mouseDown(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &e) override;
    void mouseDoubleClick(const juce::MouseEvent &e) override;
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel) override;

private:
    void change(double v, bool done);
    juce::String m_label, m_unit;
    double m_low, m_high, m_rest, m_value, m_from = 0;
    bool m_signed, m_held = false;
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
    void layoutEdited(bool done);
    // VIDEO TRACKS is the sampler's own setting (the panel's options hold it too): 0 when there is no sampler.
    int tracks();
    void setTracks(int n);
    // NOTE TURN is the sampler's own slider (the panel's options hold it too).
    int turnChoice();
    void setTurnChoice(int choice);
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
    juce::TextButton m_reverse{"REVERSE"};
    DragNumber m_posX{"X", -100, 100, 0, "%", true}, m_posY{"Y", -100, 100, 0, "%", true}, m_scale{"SIZE", 10, 400, 100, "%", false};
    juce::TextButton m_resetPlace{"RESET"};
    juce::ComboBox m_turn, m_pivot, m_tracks, m_cols, m_rows;
    int m_turnSlider = -1;
    double *m_tracksVar = nullptr;
    juce::Slider m_opacity, m_master;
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
