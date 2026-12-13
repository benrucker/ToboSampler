// The sampler's panel. It is the JSFX's own @gfx code that draws it and takes the mouse, on a thread of its own, into
// a picture that this component shows: every knob, menu and editor behaves as in REAPER because it is the same code.
#pragma once

#include "Processor.h"
#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <functional>
#include <string>
#include <vector>

class PanelView : public juce::Component,
                  public juce::FileDragAndDropTarget,
                  private juce::Thread,
                  private juce::AsyncUpdater {
public:
    explicit PanelView(ToboProcessor &p);
    ~PanelView() override;

    void paint(juce::Graphics &g) override;
    void resized() override;

    void mouseMove(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override { mouse(e); }
    void mouseDown(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &e) override;
    void mouseEnter(const juce::MouseEvent &e) override;
    void mouseExit(const juce::MouseEvent &e) override;
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override;
    void modifierKeysChanged(const juce::ModifierKeys &mods) override;
    bool keyPressed(const juce::KeyPress &key) override;
    void focusGained(FocusChangeType) override { m_focus = true; }
    void focusLost(FocusChangeType) override { m_focus = false; }

    bool isInterestedInFileDrag(const juce::StringArray &) override { return true; }
    void filesDropped(const juce::StringArray &files, int x, int y) override;

    std::function<void()> onLogo;      // the logo was clicked
    void setHidden(bool hidden);       // the host has the window hidden: nothing is drawn until it shows again

private:
    void run() override;
    void handleAsyncUpdate() override;
    void poke();                       // something was done to the panel: draw now, and at the full rate
    void mouse(const juce::MouseEvent &e);
    void updateSize();
    bool overLogo(juce::Point<float> at) const;
    static const char *dropFile(void *user, int32_t index);

    ToboProcessor &m_proc;
    tobo::Engine &m_engine;

    // what the mouse and the keys did, for the drawing thread
    juce::CriticalSection m_inLock;
    int m_pxW = 0, m_pxH = 0;
    double m_scale = 1.0;
    int m_mx = -1000, m_my = -1000;
    uint32_t m_buttons = 0, m_mods = 0;
    uint32_t m_pressed = 0;       // buttons that went down since the panel last looked (a tap can be shorter than a frame)
    double m_wheel = 0, m_hwheel = 0;
    std::vector<uint32_t> m_keys;
    std::vector<std::string> m_dropNew;
    bool m_dropPending = false;
    std::atomic<bool> m_focus{false}, m_over{false};
    bool m_logoDown = false;

    std::vector<std::string> m_drop;           // (the drawing thread's)

    // the picture, for painting
    juce::CriticalSection m_frontLock;
    std::vector<uint32_t> m_front;
    int m_frontW = 0, m_frontH = 0;
    bool m_frontNew = false;
    int m_dirtyX0 = 0, m_dirtyY0 = 0, m_dirtyX1 = 0, m_dirtyY1 = 0;    // what changed since the last paint, in pixels
    std::atomic<uint32_t> m_inputSeq{0};
    std::atomic<bool> m_hidden{false};
    juce::Image m_image;
};
