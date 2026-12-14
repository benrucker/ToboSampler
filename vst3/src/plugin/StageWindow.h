// The compositor: one window for every sampler of the host. The picture of the whole stack with the samplers as its
// layers, to pick, move and size by hand; the list of them from the front to the back; the picked one's settings; and
// what is the same for all of them (the frame, the master opacity, the capture, the export). A sampler's own dock
// goes on working beside it: both show and set the same things.
#pragma once

#include "Processor.h"
#include "Theme.h"
#include "VideoDock.h"

// A sampler as the compositor shows it at this moment.
struct StageRow {
    uint64_t uid = 0;
    juce::String name;             // its file
    bool video = false;            // the file has pictures
    bool showing = false;          // and one of them is in the frame now
    double opacity = 1, master = 1;
    tobo::Layout layout;
    juce::Rectangle<float> box;    // where its pictures are: in frame widths and heights, from the frame's top left
    std::vector<juce::Rectangle<float>> painted;   // the parts of the box it paints now (a grid: the pictures in its cells)
    float w1 = 1, h1 = 1;          // the box at SIZE 100%
    bool mirrored = false;         // turned over about the frame's middle line: its X counts the other way

    bool operator==(const StageRow &o) const
    {
        return uid == o.uid && name == o.name && video == o.video && showing == o.showing && opacity == o.opacity && master == o.master &&
               layout == o.layout && box == o.box && painted == o.painted && w1 == o.w1 && h1 == o.h1 && mirrored == o.mirrored;
    }
};

class StageView;

// The picture of the stack. A click picks the sampler whose picture is under it (the one in front, and only where it
// paints: the empty parts of a grid are not it; with ALT the picked one stays, anywhere in its outline), a drag moves it, the corners of the picked one and the wheel size it, a double click puts it back.
// (The picked one that shows nothing at the moment is moved by a drag in its outline all the same.)
class StagePicture : public juce::Component, private juce::ChangeListener, private juce::Timer {
public:
    StagePicture(StageView &view, tobo::Monitor &monitor);
    ~StagePicture() override;
    void paint(juce::Graphics &g) override;
    void resized() override { refreshClient(); }
    void parentHierarchyChanged() override { refreshClient(); }
    void visibilityChanged() override { refreshClient(); }
    void refreshClient();

    // Where the frame is drawn in this view, and a sampler's pictures in it.
    juce::Rectangle<float> frameArea();
    juce::Rectangle<float> boxInView(const StageRow &row);
    // A corner of that box to take hold of (0 the top left, then clockwise): kept inside the view when the corner is not.
    juce::Point<float> handle(const StageRow &row, int corner);

    void mouseMove(const juce::MouseEvent &e) override;
    void mouseDown(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &e) override;
    void mouseDoubleClick(const juce::MouseEvent &e) override;
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster *) override { repaint(); }
    void timerCallback() override { refreshClient(); }
    // The corner of the picked sampler under that point; below 0: none.
    int cornerAt(juce::Point<float> at);
    // The sampler whose picture is under that point (the one in front); 0: none.
    uint64_t pictureAt(juce::Point<float> at, bool keepPicked);
    // The one a press there takes hold of: that one, or the picked one when it shows nothing and the point is in its
    // outline (`under`: the one seen there, then).
    uint64_t heldAt(juce::Point<float> at, bool keepPicked, uint64_t *under = nullptr);

    StageView &m_view;
    tobo::Monitor &m_monitor;
    enum class Hold { None, Move, Size } m_hold = Hold::None;
    uint64_t m_uid = 0;                // whose pictures are held
    uint64_t m_under = 0;              // (held without being seen: the one seen there, which a click without a drag picks)
    tobo::Layout m_from;
    bool m_moved = false;
    int m_corner = 0;
    juce::Point<float> m_grab;         // from the pointer to the corner itself
    juce::Point<float> m_anchor;       // the corner across, which stays (in frame widths and heights)
    int m_toldW = 0, m_toldH = 0;
};

// The samplers from the front to the back. A click picks one; a drag up or down gives it another place.
class StageList : public juce::Component {
public:
    static constexpr int kRowH = 26;

    explicit StageList(StageView &view) : m_view(view) {}
    void paint(juce::Graphics &g) override;
    void mouseDown(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &) override { m_held = 0; }

private:
    StageView &m_view;
    uint64_t m_held = 0;
};

class StageView : public juce::Component, private juce::Timer {
public:
    StageView();
    ~StageView() override;

    void paint(juce::Graphics &g) override;
    void resized() override;

    // The samplers from the bottom up, as they were when last looked at (ten times a second, and after every change
    // made here).
    const std::vector<StageRow> &rows() const { return m_rows; }
    const StageRow *row(uint64_t uid) const;
    void refreshRows();
    // The picked sampler; 0: there is none.
    uint64_t selected() const;
    void select(uint64_t uid);
    StagePicture &picture() { return m_picture; }
    StageList &list() { return m_list; }

private:
    void timerCallback() override;
    void refresh();
    ToboProcessor *picked();
    void lookChanged();
    void layoutEdited(bool done);
    void masterEdited();
    void captureClicked();
    void exportClicked();
    void audioChoiceChanged();
    void showAudioName();
    void startExport(const juce::File &out);

    theme::Look m_look;
    tobo::Monitor m_monitor;
    StagePicture m_picture;
    StageList m_list;
    juce::Viewport m_listPort;
    std::vector<StageRow> m_rows;

    juce::TextButton m_reverse{"REVERSE"};
    StepButton m_up{true}, m_down{false};
    juce::Slider m_opacity, m_master;
    juce::ComboBox m_blend, m_silent;
    DragNumber m_posX{"X", -100, 100, 0, "%", true}, m_posY{"Y", -100, 100, 0, "%", true}, m_scale{"SIZE", 10, 400, 100, "%", false};
    juce::TextButton m_resetPlace{"RESET"};
    juce::ComboBox m_turn, m_pivot, m_tracks, m_cols, m_rowsBox;
    juce::ComboBox m_size, m_fps, m_audio;
    juce::TextButton m_capture{"ARM CAPTURE"};
    juce::TextButton m_export{"EXPORT MP4..."};
    juce::TextButton m_show{"SHOW IN FOLDER"};
    FileChip m_chip;
    std::unique_ptr<juce::FileChooser> m_chooser;

    int m_layerY = 0, m_frameY = 0, m_capY = 0, m_expY = 0;
    juce::String m_name, m_place, m_capStatus, m_capHint, m_expStatus;
    bool m_capLive = false, m_expError = false, m_canExport = false, m_wasExporting = false;
    uint64_t m_opacityHeld = 0;                // whose opacity the slider has hold of
    std::vector<uint64_t> m_masterHeld;        // (and the master: every sampler has a say in it)
    juce::File m_lastOut;
    int m_blink = 0;
};

// The one window. (message thread)
namespace StageWindow {
// Opens it (or brings it to the front) with that sampler picked. What it exports with starts as that sampler's dock has it.
void show(uint64_t uid, const UiSettings &from);
bool shown();
// Closes it; what it was set to stays for the next time.
void close();
// The last sampler has gone: the window and all it kept.
void shutDown();
}
