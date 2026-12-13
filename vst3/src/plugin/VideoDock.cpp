#include "VideoDock.h"
#include "Shown.h"

#include <cmath>

static juce::String clock(double s)
{
    if (!(s > 0))
        s = 0;
    const int m = (int)(s / 60);
    return juce::String(m) + ":" + juce::String(s - m * 60.0, 1).paddedLeft('0', 4);
}

static juce::String modeName(int mode, int n)
{
    if (mode == 2) return "GRID " + juce::String(n);
    if (mode == 3) return "LAYERS " + juce::String(n);
    return "ONE PICTURE";
}

static juce::String gridName(const tobo::Layout &l, int n)
{
    int c = 1, r = 1;
    l.grid(n, c, r);
    return "GRID " + juce::String(c) + " x " + juce::String(r);
}

// ---------------------------------------------------------------- the picture

MonitorView::MonitorView(ToboProcessor &p) : m_proc(p), m_monitor(p.monitor())
{
    setOpaque(true);
    m_monitor.addChangeListener(this);
    startTimer(200);
}

MonitorView::~MonitorView()
{
    stopTimer();
    m_monitor.removeChangeListener(this);
    m_monitor.removeClient(this);
}

void MonitorView::refreshClient()
{
    int w = 0, h = 0;
    if (getWidth() >= 8 && getHeight() >= 8 && onScreen(*this)) {
        const float s = juce::Component::getApproximateScaleFactorForComponent(this);
        w = (int)std::lround(getWidth() * s);
        h = (int)std::lround(getHeight() * s);
    }
    if (w == m_toldW && h == m_toldH)
        return;
    m_toldW = w;
    m_toldH = h;
    if (w < 8 || h < 8)
        m_monitor.removeClient(this);
    else
        m_monitor.setClient(this, w, h);
}

void MonitorView::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colours::black);
    const tobo::Monitor::Status st = m_monitor.status();
    const juce::Image img = m_monitor.image();
    if (img.isValid() && st.picture) {
        g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        g.drawImage(img, getLocalBounds().toFloat(), juce::RectanglePlacement::centred);
        return;
    }
    g.setColour(theme::dim);
    g.setFont(theme::font(juce::jlimit(12.0f, 22.0f, (float)getHeight() / 12.0f)));
    juce::String msg = "NO VIDEO";
    if (st.file.isNotEmpty() && !st.video)
        msg = "THIS SAMPLE HAS NO PICTURE";
    else if (st.video && st.width <= 0)
        msg = "THIS VIDEO COULD NOT BE OPENED";
    g.drawText(msg, getLocalBounds(), juce::Justification::centred, false);
}

juce::Rectangle<float> MonitorView::frameArea()
{
    const juce::Image img = m_monitor.image();
    if (!img.isValid() || getWidth() < 8 || getHeight() < 8)
        return {};
    return juce::RectanglePlacement(juce::RectanglePlacement::centred).appliedTo(img.getBounds().toFloat(), getLocalBounds().toFloat());
}

bool MonitorView::canLayOut()
{
    const tobo::Monitor::Status st = m_monitor.status();
    return st.video && st.width > 0 && st.picture;
}

void MonitorView::mouseDown(const juce::MouseEvent &)
{
    m_moving = canLayOut();
    m_moved = false;
    m_from = tobo::Stage::get().settings(m_proc.member()).layout;
}

void MonitorView::mouseDrag(const juce::MouseEvent &e)
{
    const juce::Rectangle<float> area = frameArea();
    if (!m_moving || area.isEmpty() || (!m_moved && e.getDistanceFromDragStart() < 3))
        return;
    m_moved = true;
    tobo::Layout l = tobo::Stage::get().settings(m_proc.member()).layout;
    l.x = m_from.x + (double)e.getDistanceFromDragStartX() / area.getWidth();
    l.y = m_from.y + (double)e.getDistanceFromDragStartY() / area.getHeight();
    // (the middle holds on a little)
    if (std::abs(l.x) < 0.012)
        l.x = 0;
    if (std::abs(l.y) < 0.012)
        l.y = 0;
    tobo::Stage::get().setLayout(m_proc.member(), l);
}

void MonitorView::mouseUp(const juce::MouseEvent &)
{
    if (m_moving && m_moved)
        m_proc.stateChanged();
    m_moving = false;
}

void MonitorView::mouseDoubleClick(const juce::MouseEvent &)
{
    if (!canLayOut())
        return;
    tobo::Layout l = tobo::Stage::get().settings(m_proc.member()).layout;
    l.x = l.y = 0;
    l.scale = 1;
    tobo::Stage::get().setLayout(m_proc.member(), l);
    m_proc.stateChanged();
}

void MonitorView::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel)
{
    if (!canLayOut() || wheel.deltaY == 0)
        return;
    tobo::Layout l = tobo::Stage::get().settings(m_proc.member()).layout;
    l.scale = std::round(l.scale * std::exp((wheel.isReversed ? -1.0 : 1.0) * wheel.deltaY * 0.6) * 100.0) / 100.0;
    if (std::abs(l.scale - 1.0) < 0.03)
        l.scale = 1;
    tobo::Stage::get().setLayout(m_proc.member(), l);
    m_proc.stateChanged();
}

// ---------------------------------------------------------------- a number to drag

DragNumber::DragNumber(const juce::String &label, double low, double high, double rest, const juce::String &unit, bool signedText)
    : m_label(label), m_unit(unit), m_low(low), m_high(high), m_rest(rest), m_value(rest), m_signed(signedText)
{
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    setWantsKeyboardFocus(false);
}

void DragNumber::setValue(double v)
{
    v = juce::jlimit(m_low, m_high, std::round(v));
    if (v != m_value) {
        m_value = v;
        repaint();
    }
}

void DragNumber::change(double v, bool done)
{
    const double before = m_value;
    setValue(v);
    if (m_value != before && onChange)
        onChange();
    if (done && onDone)
        onDone();
}

void DragNumber::paint(juce::Graphics &g)
{
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(theme::well);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(m_held ? theme::accent : theme::line);
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
    const float a = isEnabled() ? 1.0f : 0.4f;
    g.setColour(theme::dim.withAlpha(a));
    g.setFont(theme::font(11.0f, true));
    g.drawText(m_label, getLocalBounds().reduced(6, 0), juce::Justification::centredLeft, false);
    g.setColour((m_value == m_rest ? theme::dim.brighter(0.3f) : theme::text).withAlpha(a));
    g.setFont(theme::font(12.5f));
    const int v = (int)std::lround(m_value);
    g.drawText((m_signed && v > 0 ? "+" : "") + juce::String(v) + m_unit, getLocalBounds().reduced(6, 0), juce::Justification::centredRight, false);
}

void DragNumber::mouseDown(const juce::MouseEvent &)
{
    m_from = m_value;
    m_held = true;
    repaint();
}

void DragNumber::mouseDrag(const juce::MouseEvent &e)
{
    if (m_held)
        change(m_from + e.getDistanceFromDragStartX() * (e.mods.isShiftDown() ? 0.25 : 1.0), false);
}

void DragNumber::mouseUp(const juce::MouseEvent &)
{
    m_held = false;
    repaint();
    if (onDone)
        onDone();
}

void DragNumber::mouseDoubleClick(const juce::MouseEvent &)
{
    change(m_rest, true);
}

void DragNumber::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel)
{
    if (wheel.deltaY != 0)
        change(m_value + ((wheel.deltaY > 0) != wheel.isReversed ? 1.0 : -1.0), true);
}

// ---------------------------------------------------------------- the file to drag

void FileChip::setFile(const juce::File &f)
{
    m_file = f;
    repaint();
}

void FileChip::paint(juce::Graphics &g)
{
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(theme::cyan);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(theme::cyan.brighter(0.35f));
    g.fillRoundedRectangle(r.withHeight(3.0f), 1.5f);
    g.setColour(juce::Colour(0xff101114));
    g.setFont(theme::font(11.5f, true));
    g.drawText("DRAG INTO LIVE:  " + m_file.getFileName(), getLocalBounds().reduced(8, 0).translated(0, 1), juce::Justification::centredLeft, true);
}

void FileChip::mouseDrag(const juce::MouseEvent &e)
{
    if (m_dragging || e.getDistanceFromDragStart() < 4 || !m_file.existsAsFile())
        return;
    m_dragging = true;
    juce::Component::SafePointer<FileChip> safe(this);
    juce::DragAndDropContainer::performExternalDragDropOfFiles({m_file.getFullPathName()}, false, this, [safe] {
        if (safe != nullptr)
            safe->m_dragging = false;
    });
}

// ---------------------------------------------------------------- a step up or down

void StepButton::paintButton(juce::Graphics &g, bool over, bool down)
{
    getLookAndFeel().drawButtonBackground(g, *this, findColour(juce::TextButton::buttonColourId), over, down);
    const float cx = (float)getWidth() * 0.5f, cy = (float)getHeight() * 0.5f, d = m_up ? -1.0f : 1.0f;
    juce::Path p;
    p.addTriangle(cx - 5.0f, cy - 3.0f * d, cx + 5.0f, cy - 3.0f * d, cx, cy + 3.5f * d);
    g.setColour(theme::text.withAlpha(isEnabled() ? 1.0f : 0.3f));
    g.fillPath(p);
}

// ---------------------------------------------------------------- the dock

namespace {
constexpr int kPad = 12;
constexpr int kInner = VideoDock::kWidth - 2 * kPad;
constexpr int kMonY = 40, kMonH = 189;
constexpr int kLayY = 276;         // the stack
constexpr int kPlaceY = 366;       // the layout
constexpr int kCapY = 456;
constexpr int kExpY = 520;
constexpr int kLabel = 58;
}

VideoDock::VideoDock(ToboProcessor &p) : m_proc(p), m_monitor(p)
{
    setLookAndFeel(&m_look);
    setOpaque(true);
    addAndMakeVisible(m_monitor);
    for (juce::Button *b : {(juce::Button *)&m_popout, (juce::Button *)&m_scopeAll, (juce::Button *)&m_scopeThis, (juce::Button *)&m_up,
                            (juce::Button *)&m_down, (juce::Button *)&m_capture, (juce::Button *)&m_export, (juce::Button *)&m_show,
                            (juce::Button *)&m_reverse, (juce::Button *)&m_resetPlace}) {
        addAndMakeVisible(b);
        b->setWantsKeyboardFocus(false);
    }
    for (juce::ComboBox *c : {&m_blend, &m_silent, &m_size, &m_fps, &m_audio, &m_turn, &m_pivot, &m_tracks, &m_cols, &m_rows}) {
        addAndMakeVisible(c);
        c->setWantsKeyboardFocus(false);
    }
    for (DragNumber *d : {&m_posX, &m_posY, &m_scale}) {
        addAndMakeVisible(d);
        d->onChange = [this] { layoutEdited(false); };
        d->onDone = [this] { layoutEdited(true); };
    }
    addChildComponent(m_chip);
    m_show.setVisible(false);

    // The two opacities are the host's parameters (it can automate them): the sliders move those.
    struct Fader {
        juce::Slider *slider;
        juce::AudioProcessorParameter *param;
    };
    for (const Fader f : {Fader{&m_opacity, m_proc.opacityParam()}, Fader{&m_master, m_proc.masterParam()}}) {
        juce::Slider *s = f.slider;
        juce::AudioProcessorParameter *param = f.param;
        addAndMakeVisible(s);
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        s->setRange(0.0, 100.0, 1.0);
        s->setDoubleClickReturnValue(true, 100.0);
        s->setWantsKeyboardFocus(false);
        if (!param)
            continue;
        s->onDragStart = [param] { param->beginChangeGesture(); };
        s->onDragEnd = [param] { param->endChangeGesture(); };
        s->onValueChange = [this, s, param] {
            // (a double click tells no drag: a gesture of its own then)
            const bool held = s->isMouseButtonDown();
            if (!held)
                param->beginChangeGesture();
            param->setValueNotifyingHost((float)(s->getValue() / 100.0));
            if (!held)
                param->endChangeGesture();
            m_proc.stateChanged();
            repaint();
        };
    }
    m_blend.addItemList({"Normal", "Screen", "Add", "Multiply", "Lighten", "Darken", "Difference"}, 1);
    m_silent.addItemList({"Auto", "Keep picture", "Hide picture"}, 1);

    m_turn.addItemList({"Off", "Flip", "Right 90", "Left 90"}, 1);
    m_pivot.addItemList({"Own middle", "Frame middle"}, 1);
    // (the sampler's VIDEO TRACKS, which its options hold too: at 1 there is one picture and no grid)
    m_tracks.addItem("Off", 1);
    for (int i = 2; i <= 16; ++i)
        m_tracks.addItem(juce::String(i) + " tracks", i);
    m_cols.addItem("Auto cols", 1);
    m_rows.addItem("Auto rows", 1);
    for (int i = 1; i <= 16; ++i) {
        m_cols.addItem(juce::String(i) + (i == 1 ? " col" : " cols"), i + 1);
        m_rows.addItem(juce::String(i) + (i == 1 ? " row" : " rows"), i + 1);
    }
    m_tracksVar = m_proc.engine().isLoaded() ? m_proc.engine().var("vid_n") : nullptr;
    for (const tobo::SliderInfo &s : m_proc.engine().sliders())
        if (juce::String::fromUTF8(s.name.c_str()).containsIgnoreCase("Video Turn"))
            m_turnSlider = s.index;

    m_size.addItemList({"Source size", "1920 x 1080", "1280 x 720", "1080 x 1920 (9:16)", "1080 x 1080 (1:1)"}, 1);
    m_fps.addItemList({"Source fps", "24 fps", "25 fps", "30 fps", "50 fps", "60 fps"}, 1);
    m_audio.addItemList({"Sampler output", "Audio file...", "None"}, 1);
    const UiSettings &u = m_proc.ui();
    m_size.setSelectedId(u.exportSize + 1, juce::dontSendNotification);
    m_fps.setSelectedId(u.exportFps + 1, juce::dontSendNotification);
    showAudioName();

    m_scopeAll.onClick = [this] { setScope(0); };
    m_scopeThis.onClick = [this] { setScope(1); };
    m_up.onClick = [this] {
        tobo::Stage::get().move(m_proc.member(), 1);
        refresh();
    };
    m_down.onClick = [this] {
        tobo::Stage::get().move(m_proc.member(), -1);
        refresh();
    };
    m_reverse.onClick = [this] {
        tobo::Stage::get().reverse();
        refresh();
    };
    m_resetPlace.onClick = [this] {
        m_posX.setValue(0);
        m_posY.setValue(0);
        m_scale.setValue(100);
        layoutEdited(true);
    };
    m_turn.onChange = [this] { setTurnChoice(m_turn.getSelectedId() - 1); };
    m_tracks.onChange = [this] { setTracks(m_tracks.getSelectedId()); };
    for (juce::ComboBox *c : {&m_pivot, &m_cols, &m_rows})
        c->onChange = [this] { layoutEdited(true); };
    m_blend.onChange = [this] { lookChanged(); };
    m_silent.onChange = [this] { lookChanged(); };
    m_size.onChange = [this] {
        m_proc.ui().exportSize = m_size.getSelectedId() - 1;
        m_proc.applyMonitorAspect();
    };
    m_fps.onChange = [this] { m_proc.ui().exportFps = m_fps.getSelectedId() - 1; };
    m_audio.onChange = [this] { audioChoiceChanged(); };
    m_popout.onClick = [this] { m_proc.showMonitorWindow(!m_proc.monitorWindowShown()); };
    m_capture.onClick = [this] { captureClicked(); };
    m_export.onClick = [this] { exportClicked(); };
    m_show.onClick = [this] {
        if (m_lastOut.existsAsFile())
            m_lastOut.revealToUser();
    };

    m_proc.applyMonitorAspect();
    refresh();
    startTimerHz(10);
}

VideoDock::~VideoDock()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VideoDock::layoutChanged()
{
    m_monitor.refreshClient();
}

void VideoDock::resized()
{
    m_popout.setBounds(kWidth - kPad - 74, 10, 74, 22);
    m_scopeAll.setBounds(kPad + 74, 10, 102, 22);
    m_scopeThis.setBounds(kPad + 178, 10, 76, 22);
    m_monitor.setBounds(kPad, kMonY, kInner, kMonH);

    m_reverse.setBounds(kWidth - kPad - 56 - 6 - 66, kLayY, 66, 22);
    m_up.setBounds(kWidth - kPad - 56, kLayY, 26, 22);
    m_down.setBounds(kWidth - kPad - 26, kLayY, 26, 22);
    m_opacity.setBounds(kPad + kLabel, kLayY + 27, 70, 22);
    m_master.setBounds(kPad + 222, kLayY + 27, kInner - 222 - 36, 22);
    m_blend.setBounds(kPad + kLabel, kLayY + 54, 104, 24);
    m_silent.setBounds(kPad + 222, kLayY + 54, kInner - 222, 24);

    m_posX.setBounds(kPad + 82, kPlaceY, 56, 22);
    m_posY.setBounds(kPad + 144, kPlaceY, 56, 22);
    m_scale.setBounds(kPad + 206, kPlaceY, 74, 22);
    m_resetPlace.setBounds(kPad + 286, kPlaceY, kInner - 286, 22);
    m_turn.setBounds(kPad + kLabel, kPlaceY + 27, 104, 24);
    m_pivot.setBounds(kPad + 222, kPlaceY + 27, kInner - 222, 24);
    m_tracks.setBounds(kPad + kLabel, kPlaceY + 54, 86, 24);
    m_cols.setBounds(kPad + kLabel + 92, kPlaceY + 54, 90, 24);
    m_rows.setBounds(kPad + kLabel + 188, kPlaceY + 54, kInner - kLabel - 188, 24);

    m_capture.setBounds(kPad, kCapY + 26, 132, 26);

    m_size.setBounds(kPad + 84, kExpY, 150, 24);
    m_fps.setBounds(kPad + 240, kExpY, kInner - 240, 24);
    m_audio.setBounds(kPad + kLabel, kExpY + 27, kInner - kLabel, 24);
    m_export.setBounds(kPad, kExpY + 55, kInner, 28);
    m_show.setBounds(kPad, kExpY + 87, 124, 22);
    m_chip.setBounds(kPad + 132, kExpY + 87, kInner - 132, 22);
    layoutChanged();
}

void VideoDock::paint(juce::Graphics &g)
{
    g.fillAll(theme::panel);
    g.setColour(theme::line);
    g.fillRect(0, 0, 1, getHeight());

    theme::tag(g, juce::Rectangle<float>((float)kPad, 10.0f, 66.0f, 22.0f), "VIDEO", theme::lilac);
    g.setColour(theme::well);
    g.fillRect(m_monitor.getBounds().expanded(1));

    g.setColour(theme::text);
    g.setFont(theme::font(13.0f));
    g.drawText(m_info1, kPad, kMonY + kMonH + 4, kInner, 16, juce::Justification::centredLeft, true);
    g.setColour(theme::dim);
    g.setFont(theme::font(12.0f));
    g.drawText(m_info2, kPad, kMonY + kMonH + 20, kInner, 16, juce::Justification::centredLeft, true);

    // ---- the stack
    g.setColour(theme::line);
    g.fillRect(kPad, kLayY - 6, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kLayY, 66.0f, 22.0f), "STACK", theme::cyan);
    g.setColour(theme::text);
    g.setFont(theme::font(13.0f, true));
    g.drawFittedText(m_place, kPad + 76, kLayY, kInner - 76 - 62 - 72, 22, juce::Justification::centredLeft, 1, 0.8f);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    g.drawText("OPACITY", kPad, kLayY + 27, kLabel - 2, 22, juce::Justification::centredLeft, false);
    g.drawText("MASTER", kPad + 172, kLayY + 27, 48, 22, juce::Justification::centredLeft, false);
    g.drawText("BLEND", kPad, kLayY + 54, kLabel - 2, 24, juce::Justification::centredLeft, false);
    g.drawText("SILENT", kPad + 172, kLayY + 54, 48, 24, juce::Justification::centredLeft, false);
    g.setFont(theme::font(12.0f));
    g.setColour(m_opacity.isEnabled() ? theme::text : theme::dim);
    g.drawText(juce::String((int)std::lround(m_opacity.getValue())) + "%", kPad + kLabel + 70, kLayY + 27, 34, 22, juce::Justification::centredRight, false);
    g.setColour(theme::text);
    g.drawText(juce::String((int)std::lround(m_master.getValue())) + "%", kWidth - kPad - 36, kLayY + 27, 36, 22, juce::Justification::centredRight, false);

    // ---- the layout
    g.setColour(theme::line);
    g.fillRect(kPad, kPlaceY - 6, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kPlaceY, 74.0f, 22.0f), "LAYOUT", theme::lilac);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    g.drawText("TURN", kPad, kPlaceY + 27, kLabel - 2, 24, juce::Justification::centredLeft, false);
    g.drawText("ABOUT", kPad + 172, kPlaceY + 27, 48, 24, juce::Justification::centredLeft, false);
    g.drawText("GRID", kPad, kPlaceY + 54, kLabel - 2, 24, juce::Justification::centredLeft, false);

    // ---- capture
    g.setColour(theme::line);
    g.fillRect(kPad, kCapY - 6, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kCapY, 84.0f, 22.0f), "CAPTURE", theme::peach);
    {
        const juce::Rectangle<int> r(kPad + 94, kCapY, kInner - 94, 22);
        if (m_capLive) {
            const bool on = (m_blink / 5) % 2 == 0;
            g.setColour(theme::red.withAlpha(on ? 1.0f : 0.35f));
            g.fillEllipse((float)r.getX(), (float)r.getCentreY() - 5.0f, 10.0f, 10.0f);
        }
        g.setColour(theme::text);
        g.setFont(theme::font(13.0f, true));
        g.drawText(m_capStatus, r.withTrimmedLeft(m_capLive ? 16 : 0), juce::Justification::centredLeft, true);
    }
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f));
    g.drawFittedText(m_capHint, kPad + 140, kCapY + 26, kInner - 140, 26, juce::Justification::centredLeft, 2, 0.8f);

    // ---- export
    g.setColour(theme::line);
    g.fillRect(kPad, kExpY - 6, kInner, 1);
    theme::tag(g, juce::Rectangle<float>((float)kPad, (float)kExpY + 1.0f, 76.0f, 22.0f), "EXPORT", theme::pink);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    g.drawText("AUDIO", kPad, kExpY + 27, kLabel - 2, 24, juce::Justification::centredLeft, false);

    // (the saved file takes the place of the words about it)
    const juce::Rectangle<int> bar(kPad, kExpY + 90, kInner, 16);
    if (m_chip.isVisible() && !m_proc.exporter().running()) {
    } else if (m_proc.exporter().running()) {
        g.setColour(theme::well);
        g.fillRoundedRectangle(bar.toFloat(), 3.0f);
        g.setColour(theme::pink);
        g.fillRoundedRectangle(bar.toFloat().withWidth(std::max(4.0f, (float)bar.getWidth() * m_proc.exporter().progress())), 3.0f);
        g.setColour(theme::text);
        g.setFont(theme::font(11.0f, true));
        g.drawText(juce::String((int)std::floor(m_proc.exporter().progress() * 100.0f)) + "%", bar, juce::Justification::centred, false);
    } else {
        g.setColour(m_expError ? theme::red : theme::dim);
        g.setFont(theme::font(12.0f));
        g.drawText(m_expStatus, bar, juce::Justification::centredLeft, true);
    }
}

void VideoDock::timerCallback()
{
    ++m_blink;
    refresh();
}

void VideoDock::refresh()
{
    using S = tobo::Capture::State;
    tobo::Stage &stage = tobo::Stage::get();
    const tobo::Stage::Summary sum = stage.summary();
    const bool all = m_proc.ui().scope == 0;
    const bool multi = all && sum.samplers > 1;        // more than this one is shown, captured and exported

    const tobo::Monitor::Status st = m_proc.monitor().status();
    const bool videoOk = st.video && st.width > 0;
    if (m_proc.loadError().isNotEmpty()) {
        m_info1 = "The sampler did not start";
        m_info2 = m_proc.loadError();
    } else if (st.file.isEmpty()) {
        m_info1 = "No sample loaded";
        m_info2 = st.picture ? "The picture is the other samplers'" : "Load a video file in the sampler to see it here";
    } else {
        m_info1 = st.file;
        if (videoOk)
            m_info2 = juce::String(st.width) + " x " + juce::String(st.height) + "   " + juce::String(st.fps, 2) + " fps   " +
                      (st.mode == 2 ? gridName(stage.settings(m_proc.member()).layout, st.n) : st.mode > 0 ? modeName(st.mode, st.n) : juce::String()) +
                      (multi ? "   " + juce::String(sum.samplers) + " SAMPLERS" : juce::String());
        else if (st.video)
            m_info2 = "This video could not be opened";
        else
            m_info2 = st.picture ? "Sound only: the picture is the other samplers'" : "Sound only: no picture to show";
    }

    // ---- the stack
    m_scopeAll.setToggleState(all, juce::dontSendNotification);
    m_scopeThis.setToggleState(!all, juce::dontSendNotification);
    {
        int index = 0, count = 1;
        bool keeps = true;
        stage.place(m_proc.member(), index, count, keeps);
        const tobo::LayerSettings ls = stage.settings(m_proc.member());
        // (shown alone, a sampler still has its place in the stack and its look there: the others show it so)
        if (count < 2)
            m_place = "THE ONLY SAMPLER";
        else
            m_place = juce::String(index == count - 1 ? "FRONT   " : index == 0 ? "BACK   " : "") + juce::String(index + 1) + " OF " + juce::String(count);
        m_reverse.setEnabled(count > 1);
        m_up.setEnabled(index < count - 1);
        m_down.setEnabled(index > 0);
        // (the host may be moving these two: the sliders and the numbers beside them follow)
        const double shown = m_opacity.getValue() + m_master.getValue() * 1000.0;
        if (!m_opacity.isMouseButtonDown())
            m_opacity.setValue(ls.opacity * 100.0, juce::dontSendNotification);
        if (!m_master.isMouseButtonDown())
            m_master.setValue(ls.master * 100.0, juce::dontSendNotification);
        if (shown != m_opacity.getValue() + m_master.getValue() * 1000.0)
            repaint(0, kLayY + 27, kWidth, 22);
        m_blend.setSelectedId(ls.blend + 1, juce::dontSendNotification);
        // Left to itself, the lowest sampler with pictures keeps its picture between notes and the ones above it do not.
        const juce::String autoName = keeps ? "Auto (keep)" : "Auto (hide)";
        if (m_silent.getItemText(0) != autoName)
            m_silent.changeItemText(1, autoName);
        m_silent.setSelectedId(ls.silent + 1, juce::dontSendNotification);

        // ---- the layout (this sampler's own, in the stack or alone)
        if (!m_posX.held() && !m_posY.held() && !m_scale.held()) {
            m_posX.setValue(ls.layout.x * 100.0);
            m_posY.setValue(ls.layout.y * 100.0);
            m_scale.setValue(ls.layout.scale * 100.0);
        }
        m_resetPlace.setEnabled(ls.layout.x != 0 || ls.layout.y != 0 || ls.layout.scale != 1);
        const int turn = turnChoice();
        m_turn.setEnabled(turn >= 0);
        m_turn.setSelectedId(std::max(0, turn) + 1, juce::dontSendNotification);
        m_pivot.setEnabled(turn == 1);                  // (only a mirrored picture can change sides)
        m_pivot.setSelectedId(ls.layout.pivot + 1, juce::dontSendNotification);
        // (the grid is there from two video tracks on; the grain video's pictures are layers, not a grid)
        const int tracks = this->tracks();
        const bool grid = tracks >= 2 && m_proc.engine().gmem(9380) != 1;
        m_tracks.setEnabled(tracks >= 1);
        m_tracks.setSelectedId(std::max(1, tracks), juce::dontSendNotification);
        m_cols.setEnabled(grid);
        m_rows.setEnabled(grid);
        m_cols.setSelectedId(ls.layout.cols + 1, juce::dontSendNotification);
        m_rows.setSelectedId(ls.layout.rows + 1, juce::dontSendNotification);
    }

    // ---- capture
    tobo::Capture &cap = m_proc.capture();
    const auto take = cap.take();
    const S state = all ? sum.state : cap.state();
    const bool anyTake = all ? sum.takes > 0 : take != nullptr;
    const bool canArm = all ? sum.withVideo > 0 : videoOk;
    const juce::String message = all ? sum.message : cap.message();
    m_canExport = (all ? sum.videoTakes > 0 : take != nullptr) && state == S::Idle;
    m_capLive = false;
    m_capHint = multi ? "Arm, then play in Live: every sampler is captured." : "Arm, then play in Live. Stopping Live ends the take.";
    switch (state) {
    case S::Idle:
        m_capture.setButtonText(anyTake ? "NEW CAPTURE" : multi ? "ARM ALL" : "ARM CAPTURE");
        m_capture.setEnabled(canArm && !m_proc.exporter().running());
        if (multi)
            m_capStatus = anyTake ? juce::String(sum.takes) + (sum.takes == 1 ? " TAKE  " : " TAKES  ") + clock(sum.takeSeconds) : juce::String();
        else
            m_capStatus = take ? "TAKE  " + clock(take->seconds()) + "   " + (take->nslot == 1 ? juce::String("ONE PICTURE") : modeName(take->layers ? 3 : 2, take->nslot))
                               : juce::String();
        if (message.isNotEmpty())
            m_capHint = message;
        else if (!canArm)
            m_capHint = multi ? "Capturing needs a video file loaded in a sampler." : "Capturing needs a video file loaded in the sampler.";
        else if (anyTake)
            m_capHint = multi ? "Ready to export. A new capture replaces the takes." : "Ready to export. A new capture replaces the take.";
        break;
    case S::Armed:
        m_capture.setButtonText("DISARM");
        m_capture.setEnabled(true);
        m_capStatus = "ARMED: press play";
        m_capLive = true;
        break;
    case S::Recording:
        m_capture.setButtonText("STOP");
        m_capture.setEnabled(true);
        m_capStatus = "REC  " + clock(all ? sum.seconds : cap.seconds());
        m_capLive = true;
        break;
    case S::Finishing:
        m_capture.setButtonText("STOP");
        m_capture.setEnabled(false);
        m_capStatus = "FINISHING";
        break;
    }
    m_capture.setColour(juce::TextButton::buttonColourId, m_capLive ? theme::red.darker(0.25f) : juce::Colour(0xff2c2e34));

    // ---- export
    tobo::Exporter &ex = m_proc.exporter();
    const bool running = ex.running();
    if (m_wasExporting && !running && ex.finished()) {
        const juce::String err = ex.error();
        m_expError = err.isNotEmpty() && err != "Cancelled.";
        m_lastOut = juce::File(juce::String::fromUTF8(ex.settings().outPath.c_str()));
        if (err.isEmpty()) {
            m_expStatus = "Saved " + m_lastOut.getFileName();
            m_chip.setFile(m_lastOut);
            m_chip.setVisible(true);
            m_show.setVisible(true);
        } else {
            m_expStatus = err;
        }
    }
    m_wasExporting = running;
    const bool ready = !running && (all ? sum.videoTakes > 0 : take != nullptr);
    m_export.setButtonText(running ? "CANCEL" : "EXPORT MP4...");
    m_export.setEnabled(running || m_canExport);
    m_export.setColour(juce::TextButton::buttonColourId, ready ? theme::pink : juce::Colour(0xff2c2e34));
    m_export.setColour(juce::TextButton::textColourOffId, ready ? theme::onBlock : theme::text);
    if (!running && !ready && m_expStatus.isEmpty())
        m_expStatus = "Capture a take first";
    else if (ready && m_expStatus == "Capture a take first")
        m_expStatus.clear();
    for (juce::ComboBox *c : {&m_size, &m_fps, &m_audio})
        c->setEnabled(!running);

    m_popout.setToggleState(m_proc.monitorWindowShown(), juce::dontSendNotification);
    repaint();
}

void VideoDock::setScope(int scope)
{
    if (m_proc.ui().scope != scope) {
        m_proc.ui().scope = scope;
        m_proc.applyMonitorAspect();
        m_proc.stateChanged();
    }
    refresh();
}

void VideoDock::lookChanged()
{
    tobo::Stage &stage = tobo::Stage::get();
    stage.setLook(m_proc.member(), stage.settings(m_proc.member()).opacity, m_blend.getSelectedId() - 1, m_silent.getSelectedId() - 1);
    m_proc.stateChanged();
    repaint();
}

void VideoDock::layoutEdited(bool done)
{
    tobo::Layout l;
    l.x = m_posX.value() / 100.0;
    l.y = m_posY.value() / 100.0;
    l.scale = m_scale.value() / 100.0;
    l.pivot = std::max(0, m_pivot.getSelectedId() - 1);
    l.cols = std::max(0, m_cols.getSelectedId() - 1);
    l.rows = std::max(0, m_rows.getSelectedId() - 1);
    tobo::Stage::get().setLayout(m_proc.member(), l);
    if (done)
        m_proc.stateChanged();
    repaint();
}

int VideoDock::tracks()
{
    return m_tracksVar ? juce::jlimit(1, 16, (int)std::lround(*m_tracksVar)) : 0;
}

void VideoDock::setTracks(int n)
{
    if (!m_tracksVar || n < 1 || n == tracks())
        return;
    *m_tracksVar = juce::jlimit(1, 16, n);
    m_proc.stateChanged();
    refresh();
}

int VideoDock::turnChoice()
{
    if (m_turnSlider < 0 || !m_proc.engine().isLoaded())
        return -1;
    return juce::jlimit(0, 3, (int)std::lround(m_proc.engine().sliderValue(m_turnSlider)));
}

void VideoDock::setTurnChoice(int choice)
{
    if (m_turnSlider < 0 || choice < 0 || choice == turnChoice())
        return;
    // (through the host's parameter, so that the host knows of it and can undo it)
    const juce::String id = "s" + juce::String(m_turnSlider + 1);
    for (juce::AudioProcessorParameter *p : m_proc.getParameters()) {
        auto *withId = dynamic_cast<juce::AudioProcessorParameterWithID *>(p);
        if (!withId || withId->paramID != id)
            continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost((float)juce::jlimit(0, 3, choice) / 3.0f);
        p->endChangeGesture();
        break;
    }
    refresh();
}

void VideoDock::captureClicked()
{
    using S = tobo::Capture::State;
    tobo::Stage &stage = tobo::Stage::get();
    tobo::Capture &cap = m_proc.capture();
    const bool all = m_proc.ui().scope == 0;
    if ((all ? stage.summary().state : cap.state()) == S::Idle) {
        m_expStatus.clear();
        m_expError = false;
        if (all)
            stage.armAll();
        else
            cap.arm();
    } else if (all) {
        stage.stopAll();
    } else {
        cap.stop();
    }
    refresh();
}

// The combo box names the sound file once one is picked.
void VideoDock::showAudioName()
{
    const UiSettings &u = m_proc.ui();
    const juce::String name = juce::File(u.exportAudioFile).getFileName();
    m_audio.changeItemText(2, u.exportAudio == 1 && name.isNotEmpty() ? "File: " + name : juce::String("Audio file..."));
    m_audio.setSelectedId(u.exportAudio + 1, juce::dontSendNotification);
}

void VideoDock::audioChoiceChanged()
{
    const int choice = m_audio.getSelectedId() - 1;
    if (choice != 1) {
        m_proc.ui().exportAudio = choice;
        showAudioName();
        return;
    }
    juce::File start(m_proc.ui().exportAudioFile);
    if (!start.existsAsFile())
        start = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    m_chooser.reset(new juce::FileChooser("The sound for the video (it starts where the capture started)", start,
                                          "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg;*.opus;*.wma;*.mp4;*.mov"));
    juce::Component::SafePointer<VideoDock> safe(this);
    m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser &fc) {
        if (safe == nullptr)
            return;
        const juce::File f = fc.getResult();
        UiSettings &u = safe->m_proc.ui();
        if (f.existsAsFile()) {
            u.exportAudioFile = f.getFullPathName();
            u.exportAudio = 1;
        } else if (!juce::File(u.exportAudioFile).existsAsFile()) {
            u.exportAudio = 0;
        } else {
            u.exportAudio = 1;
        }
        safe->showAudioName();
    });
}

void VideoDock::exportLayers(std::vector<tobo::ExportLayer> &out)
{
    out.clear();
    if (m_proc.ui().scope == 0) {
        tobo::Stage::get().exportLayers(out);
        return;
    }
    tobo::ExportLayer one;
    const tobo::LayerSettings ls = tobo::Stage::get().settings(m_proc.member());
    one.take = m_proc.capture().take();
    one.layout = ls.layout;
    one.opacity = ls.opacity;
    one.master = ls.master;
    if (one.take)
        out.push_back(std::move(one));
}

void VideoDock::exportClicked()
{
    tobo::Exporter &ex = m_proc.exporter();
    if (ex.running()) {
        ex.cancel();
        return;
    }
    std::vector<tobo::ExportLayer> layers;
    exportLayers(layers);
    juce::File video;
    for (const tobo::ExportLayer &l : layers) {
        if (tobo::isVideoFile(l.take->videoPath)) {
            video = juce::File(juce::String::fromUTF8(l.take->videoPath.c_str()));
            break;
        }
    }
    if (video == juce::File())
        return;

    juce::File folder(m_proc.ui().exportFolder);
    if (!folder.isDirectory())
        folder = video.getParentDirectory();
    if (!folder.isDirectory())
        folder = juce::File::getSpecialLocation(juce::File::userMoviesDirectory);
    const juce::File suggestion = folder.getNonexistentChildFile(video.getFileNameWithoutExtension() + " - Bebo", ".mp4", true);

    m_chooser.reset(new juce::FileChooser("Export the video", suggestion, "*.mp4"));
    juce::Component::SafePointer<VideoDock> safe(this);
    m_chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                           [safe](const juce::FileChooser &fc) {
                               if (safe == nullptr)
                                   return;
                               juce::File f = fc.getResult();
                               if (f == juce::File())
                                   return;
                               if (!f.hasFileExtension("mp4"))
                                   f = f.withFileExtension("mp4");
                               safe->startExport(f);
                           });
}

void VideoDock::startExport(const juce::File &out)
{
    std::vector<tobo::ExportLayer> layers;
    exportLayers(layers);
    if (layers.empty())
        return;
    UiSettings &u = m_proc.ui();
    u.exportFolder = out.getParentDirectory().getFullPathName();

    tobo::ExportSettings s;
    ToboProcessor::exportSizeOf(u.exportSize, s.width, s.height);
    static const int rates[] = {0, 24, 25, 30, 50, 60};
    s.fpsNum = rates[juce::jlimit(0, 5, u.exportFps)];
    s.fpsDen = 1;
    s.audio = u.exportAudio;
    s.audioPath = u.exportAudioFile.toStdString();
    s.outPath = out.getFullPathName().toStdString();

    m_lastOut = out;
    m_chip.setVisible(false);
    m_show.setVisible(false);
    m_expError = false;
    m_expStatus.clear();
    if (!m_proc.exporter().start(std::move(layers), s)) {
        m_expStatus = "The export did not start";
        m_expError = true;
    }
    m_wasExporting = true;
    refresh();
}
