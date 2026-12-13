#include "Editor.h"
#include "Shown.h"
#include "Theme.h"

#include <cmath>

// ---------------------------------------------------------------- the rail: folds the video dock in and out

class ToboEditor::Rail : public juce::Component {
public:
    std::function<void()> onClick;
    bool open = true;

    Rail()
    {
        setOpaque(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus(false);
    }
    void paint(juce::Graphics &g) override
    {
        g.fillAll(m_over ? theme::panel.brighter(0.06f) : theme::panel);
        g.setColour(theme::line);
        g.fillRect(0, 0, 1, getHeight());

        const float w = (float)getWidth();
        // the block that names it, standing on its end
        const juce::Rectangle<float> block(4.0f, 10.0f, w - 8.0f, 66.0f);
        g.setColour(theme::lilac);
        g.fillRoundedRectangle(block, 3.0f);
        g.setColour(theme::lilac.brighter(0.35f));
        g.fillRoundedRectangle(block.withWidth(3.0f), 1.5f);
        {
            juce::Graphics::ScopedSaveState save(g);
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, block.getCentreX(), block.getCentreY()));
            g.setColour(juce::Colour(0xff101114));
            g.setFont(theme::font(11.5f, true));
            g.drawText("VIDEO", block.withSizeKeepingCentre(block.getHeight(), block.getWidth()).translated(0.0f, 1.0f), juce::Justification::centred, false);
        }
        // the arrow: which way the dock goes
        juce::Path p;
        const float cx = w * 0.5f, cy = 92.0f, d = open ? 1.0f : -1.0f;
        p.addTriangle(cx - 3.0f * d, cy - 5.0f, cx - 3.0f * d, cy + 5.0f, cx + 3.5f * d, cy);
        g.setColour(m_over ? theme::text : theme::dim);
        g.fillPath(p);
    }
    void mouseEnter(const juce::MouseEvent &) override { m_over = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { m_over = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mouseWasClicked() && onClick)
            onClick();
    }

private:
    bool m_over = false;
};

// ---------------------------------------------------------------- the window

ToboEditor::ToboEditor(ToboProcessor &p) : juce::AudioProcessorEditor(p), m_proc(p)
{
    setOpaque(true);
    tobo::Engine &e = m_proc.engine();
    if (e.isLoaded()) {
        m_keys = e.gmem(71) != 0;
        m_openSeen = e.gmem(80);
        m_panel.reset(new PanelView(m_proc));
        m_panel->onLogo = [this] { showAbout(true); };
        addAndMakeVisible(*m_panel);
    }
    m_rail.reset(new Rail());
    m_rail->open = m_proc.ui().dockOpen;
    m_rail->onClick = [this] { toggleDock(); };
    addAndMakeVisible(*m_rail);
    m_dock.reset(new VideoDock(m_proc));
    addChildComponent(*m_dock);
    m_dock->setVisible(m_proc.ui().dockOpen);

    // (a window that would not fit on any screen starts smaller: the dock makes it wider than the panel was in REAPER)
    {
        double fit = 0;
        for (const auto &d : juce::Desktop::getInstance().getDisplays().displays)
            fit = std::max(fit, std::min((d.userArea.getWidth() - 24.0) / unitsWide(), (d.userArea.getHeight() - 90.0) / kPanelHKeys));
        if (fit > 0.3 && m_proc.ui().scale > fit)
            m_proc.ui().scale = std::max(0.5, std::floor(fit * 20.0) / 20.0);
    }
    setResizable(true, true);
    applySize();
    startTimerHz(30);
}

ToboEditor::~ToboEditor()
{
    stopTimer();
    m_chooser.reset();
    m_about.reset();
    m_dock.reset();
    m_rail.reset();
    m_panel.reset();
}

int ToboEditor::unitsWide() const
{
    return kPanelW + kRailW + (m_proc.ui().dockOpen ? VideoDock::kWidth : 0);
}

void ToboEditor::applySize()
{
    const double u = juce::jlimit(0.5, 3.0, m_proc.ui().scale);
    const int W = unitsWide(), H = unitsHigh();
    m_applying = true;
    if (auto *c = getConstrainer()) {
        c->setFixedAspectRatio((double)W / (double)H);
        c->setSizeLimits((int)std::ceil(W * 0.5), (int)std::ceil(H * 0.5), W * 3, H * 3);
    }
    setSize((int)std::lround(W * u), (int)std::lround(H * u));
    m_applying = false;
    resized();
}

void ToboEditor::resized()
{
    const int W = unitsWide(), H = unitsHigh();
    if (getWidth() < 8 || getHeight() < 8)
        return;
    const double u = std::min((double)getWidth() / W, (double)getHeight() / H);
    if (!m_applying)
        m_proc.ui().scale = juce::jlimit(0.5, 3.0, u);

    const int pw = std::min(getWidth(), (int)std::lround(kPanelW * u));
    if (m_panel)
        m_panel->setBounds(0, 0, pw, getHeight());
    // (the rail and the dock are laid out in the panel's measure and scaled as one)
    const juce::AffineTransform t = juce::AffineTransform::scale((float)u);
    m_rail->setTransform(t);
    m_rail->setBounds(kPanelW, 0, kRailW, H);
    m_dock->setTransform(t);
    m_dock->setBounds(kPanelW + kRailW, 0, VideoDock::kWidth, H);
    m_dock->layoutChanged();
    if (m_about) {
        m_about->setTransform(t);
        m_about->setBounds(0, 0, W, H);
        m_about->setCardCentre({kPanelW / 2, H / 2});
    }
}

void ToboEditor::showAbout(bool show)
{
    if (!show) {
        if (m_about)
            m_about->close();
        return;
    }
    if (!m_about) {
        m_about.reset(new AboutCard());
        // (the keys go back to the panel, where they were)
        m_about->onClose = [this] {
            if (m_panel)
                m_panel->grabKeyboardFocus();
        };
        addChildComponent(*m_about);
        resized();
    }
    m_about->open();
}

void ToboEditor::paint(juce::Graphics &g)
{
    g.fillAll(theme::desk);
    if (!m_panel) {
        const juce::Rectangle<int> r = getLocalBounds().withWidth(std::max(100, m_rail->getBoundsInParent().getX())).reduced(40);
        g.setColour(theme::text);
        g.setFont(theme::font(20.0f, true));
        g.drawText("Bebo Sampler could not start", r.withHeight(30), juce::Justification::topLeft, false);
        g.setColour(theme::dim);
        g.setFont(theme::font(14.0f));
        g.drawFittedText(m_proc.loadError(), r.withTrimmedTop(40), juce::Justification::topLeft, 20, 1.0f);
    }
}

void ToboEditor::toggleDock()
{
    UiSettings &u = m_proc.ui();
    u.dockOpen = !u.dockOpen;
    m_rail->open = u.dockOpen;
    m_dock->setVisible(u.dockOpen);
    applySize();
    repaint();
}

void ToboEditor::timerCallback()
{
    // A window the host has hidden draws nothing (and starts again the moment it is back).
    if (m_panel)
        m_panel->setHidden(!onScreen(*this));

    tobo::Engine &e = m_proc.engine();
    if (!e.isLoaded())
        return;

    // The panel's Open Sample waits for someone to show a file dialog, and for a sign that someone is there.
    e.setGmem(81, std::fmod(e.gmem(81) + 1.0, 1000000.0));
    const double asked = e.gmem(80);
    if (asked != m_openSeen) {
        m_openSeen = asked;
        openSample();
    }

    const bool keys = e.gmem(71) != 0;
    if (keys != m_keys) {
        m_keys = keys;
        applySize();
    }
}

void ToboEditor::openSample()
{
    if (m_chooser)
        return;
    juce::File start;
    const std::string loaded = m_proc.engine().loadedPath();
    if (!loaded.empty())
        start = juce::File(juce::String::fromUTF8(loaded.c_str())).getParentDirectory();
    if (!start.isDirectory())
        start = juce::File(m_proc.ui().exportFolder);
    if (!start.isDirectory())
        start = juce::File::getSpecialLocation(juce::File::userMusicDirectory);

    m_chooser.reset(new juce::FileChooser("Open a sample (sound or video)", start,
                                          "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.opus;*.m4a;*.aac;*.wma;*.wv;*.mp4;*.mov;*.m4v;*.mkv;*.webm;*.avi;*.wmv;*.mpg;*.mpeg;*.flv"));
    juce::Component::SafePointer<ToboEditor> safe(this);
    m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser &fc) {
        if (safe == nullptr)
            return;
        const juce::File f = fc.getResult();
        if (f.existsAsFile()) {
            safe->m_proc.engine().requestLoad(f.getFullPathName().toStdString());
            safe->m_proc.updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
        }
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->m_chooser.reset();
        });
    });
}
