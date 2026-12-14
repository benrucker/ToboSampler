#include "StageWindow.h"
#include "Shown.h"

#include <cmath>

namespace {

constexpr int kSide = 360;                 // the column beside the picture, laid out as a sampler's dock is
constexpr int kPad = 12;
constexpr int kInner = kSide - 2 * kPad;
constexpr int kLabel = 58;
constexpr int kListY = 40;
constexpr int kLayerH = 172, kFrameH = 60, kCapH = 64, kExpH = 92;
constexpr float kEdge = 18.0f, kFoot = 28.0f;      // around the frame: room for a picture that reaches out of it

// What outlasts the window: closed and opened again, it is as it was; an export goes on without it.
struct Held {
    tobo::Exporter exporter;
    int audio = 0;                         // 0 the samplers' sound, 1 a sound file, 2 none
    juce::String audioFile, folder;
    bool seeded = false;
    uint64_t selected = 0;
    juce::Rectangle<int> bounds;
};
std::unique_ptr<Held> s_held;

Held &held()
{
    if (!s_held)
        s_held.reset(new Held);
    return *s_held;
}

juce::String clock(double s)
{
    if (!(s > 0))
        s = 0;
    const int m = (int)(s / 60);
    return juce::String(m) + ":" + juce::String(s - m * 60.0, 1).paddedLeft('0', 4);
}

// A value of the host's parameter, as one gesture of its own unless one is open.
void setParam(juce::AudioProcessorParameter *p, float v, bool inGesture)
{
    if (!p || std::abs(p->getValue() - v) < 1e-6f)
        return;
    if (!inGesture)
        p->beginChangeGesture();
    p->setValueNotifyingHost(v);
    if (!inGesture)
        p->endChangeGesture();
}

} // namespace

// ---------------------------------------------------------------- the picture

StagePicture::StagePicture(StageView &view, tobo::Monitor &monitor) : m_view(view), m_monitor(monitor)
{
    setOpaque(true);
    m_monitor.addChangeListener(this);
    startTimer(200);
}

StagePicture::~StagePicture()
{
    stopTimer();
    m_monitor.removeChangeListener(this);
    m_monitor.removeClient(this);
}

void StagePicture::refreshClient()
{
    int w = 0, h = 0;
    if (getWidth() >= 64 && getHeight() >= 64 && onScreen(*this)) {
        const float s = juce::Component::getApproximateScaleFactorForComponent(this);
        w = (int)std::lround(((float)getWidth() - 2.0f * kEdge) * s);
        h = (int)std::lround(((float)getHeight() - kEdge - kFoot) * s);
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

juce::Rectangle<float> StagePicture::frameArea()
{
    const juce::Rectangle<float> room((float)kEdge, (float)kEdge, (float)getWidth() - 2.0f * kEdge, (float)getHeight() - kEdge - kFoot);
    if (room.getWidth() < 8 || room.getHeight() < 8)
        return {};
    // (no picture yet: the frame as it is set, else a wide one)
    float w = 16, h = 9;
    const juce::Image img = m_monitor.image();
    if (img.isValid()) {
        w = (float)img.getWidth();
        h = (float)img.getHeight();
    } else {
        int fw = 0, fh = 0;
        tobo::Stage::get().frame().pixels(fw, fh);
        if (fw > 0 && fh > 0) {
            w = (float)fw;
            h = (float)fh;
        }
    }
    return juce::RectanglePlacement(juce::RectanglePlacement::centred).appliedTo(juce::Rectangle<float>(0, 0, w, h), room);
}

juce::Rectangle<float> StagePicture::boxInView(const StageRow &row)
{
    const juce::Rectangle<float> area = frameArea();
    return {area.getX() + row.box.getX() * area.getWidth(), area.getY() + row.box.getY() * area.getHeight(), row.box.getWidth() * area.getWidth(),
            row.box.getHeight() * area.getHeight()};
}

static juce::Point<float> cornerOf(const juce::Rectangle<float> &r, int corner)
{
    return {corner == 1 || corner == 2 ? r.getRight() : r.getX(), corner >= 2 ? r.getBottom() : r.getY()};
}

juce::Point<float> StagePicture::handle(const StageRow &row, int corner)
{
    const juce::Point<float> p = cornerOf(boxInView(row), corner);
    return {juce::jlimit(7.0f, std::max(7.0f, (float)getWidth() - 7.0f), p.x), juce::jlimit(7.0f, std::max(7.0f, (float)getHeight() - 7.0f), p.y)};
}

void StagePicture::paint(juce::Graphics &g)
{
    g.fillAll(theme::desk);
    const juce::Rectangle<float> area = frameArea();
    if (area.isEmpty())
        return;
    g.setColour(juce::Colours::black);
    g.fillRect(area);
    const tobo::Monitor::Status st = m_monitor.status();
    const juce::Image img = m_monitor.image();
    if (img.isValid() && st.picture) {
        g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        g.drawImage(img, area);
    } else {
        g.setColour(theme::dim);
        g.setFont(theme::font(juce::jlimit(12.0f, 22.0f, area.getHeight() / 12.0f)));
        g.drawText(m_view.rows().empty() ? "NO SAMPLER" : "NO VIDEO", area, juce::Justification::centred, false);
    }
    // (the frame's edge: what is outside it is not in the video)
    g.setColour(theme::line);
    g.drawRect(area.expanded(1.0f), 1.0f);

    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f));
    g.drawText("Click a picture to pick its sampler.  Drag: move.  Corners or wheel: size.  Double click: put back.  ALT: keep the picked one.",
               juce::Rectangle<float>(kEdge, (float)getHeight() - kFoot + 4.0f, (float)getWidth() - 2.0f * kEdge, 18.0f), juce::Justification::centredLeft, true);

    // ---- the picked sampler's pictures
    const StageRow *row = m_view.row(m_view.selected());
    if (!row || !row->video)
        return;
    const juce::Rectangle<float> box = boxInView(*row);
    g.setColour(theme::accent.withAlpha(row->showing ? 1.0f : 0.55f));
    if (row->showing) {
        g.drawRect(box, 1.5f);
    } else {
        // (not in the frame at the moment: where it will be)
        const float dash[] = {5.0f, 4.0f};
        juce::Path p;
        p.addRectangle(box);
        juce::Path dashed;
        juce::PathStrokeType(1.5f).createDashedStroke(dashed, p, dash, 2);
        g.fillPath(dashed);
    }
    for (int c = 0; c < 4; ++c) {
        const juce::Point<float> h = handle(*row, c);
        const juce::Rectangle<float> r(h.x - 4.5f, h.y - 4.5f, 9.0f, 9.0f);
        g.setColour(theme::onBlock);
        g.fillRect(r.expanded(1.0f));
        g.setColour(theme::accent);
        g.fillRect(r);
    }
    // its name, on the box
    g.setFont(theme::font(11.0f, true));
    const float nameW = std::min(220.0f, juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), row->name) + 14.0f);
    juce::Rectangle<float> tag(box.getX() + 8.0f, box.getY() - 17.0f, nameW, 16.0f);
    tag.setPosition(juce::jlimit(2.0f, std::max(2.0f, (float)getWidth() - nameW - 2.0f), tag.getX()), juce::jlimit(1.0f, std::max(1.0f, (float)getHeight() - 18.0f), tag.getY()));
    g.setColour(theme::accent);
    g.fillRoundedRectangle(tag, 2.0f);
    g.setColour(theme::onBlock);
    g.drawText(row->name, tag.reduced(6.0f, 0.0f), juce::Justification::centredLeft, true);
}

int StagePicture::cornerAt(juce::Point<float> at)
{
    const StageRow *row = m_view.row(m_view.selected());
    if (!row || !row->video)
        return -1;
    for (int c = 0; c < 4; ++c)
        if (handle(*row, c).getDistanceFrom(at) <= 9.0f)
            return c;
    return -1;
}

uint64_t StagePicture::pictureAt(juce::Point<float> at, bool keepPicked)
{
    if (keepPicked) {
        const StageRow *row = m_view.row(m_view.selected());
        if (row && row->video && boxInView(*row).contains(at))
            return row->uid;
    }
    // (only where a picture is painted: the rest of its outline is someone else's, or nobody's)
    const juce::Rectangle<float> area = frameArea();
    if (area.isEmpty())
        return 0;
    const juce::Point<float> p((at.x - area.getX()) / area.getWidth(), (at.y - area.getY()) / area.getHeight());
    const std::vector<StageRow> &rows = m_view.rows();
    for (size_t i = rows.size(); i-- > 0;) {
        if (!rows[i].showing)
            continue;
        for (const juce::Rectangle<float> &r : rows[i].painted)
            if (r.contains(p))
                return rows[i].uid;
    }
    return 0;
}

uint64_t StagePicture::heldAt(juce::Point<float> at, bool keepPicked, uint64_t *under)
{
    const uint64_t uid = pictureAt(at, keepPicked);
    const StageRow *picked = m_view.row(m_view.selected());
    if (picked && picked->video && !picked->showing && uid != picked->uid && boxInView(*picked).contains(at)) {
        if (under)
            *under = uid;
        return picked->uid;
    }
    return uid;
}

void StagePicture::mouseMove(const juce::MouseEvent &e)
{
    const int c = cornerAt(e.position);
    if (c >= 0)
        setMouseCursor(c == 0 || c == 2 ? juce::MouseCursor::TopLeftCornerResizeCursor : juce::MouseCursor::TopRightCornerResizeCursor);
    else
        setMouseCursor(heldAt(e.position, e.mods.isAltDown()) != 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void StagePicture::mouseDown(const juce::MouseEvent &e)
{
    m_hold = Hold::None;
    m_moved = false;
    m_under = 0;
    m_view.refreshRows();
    const int c = cornerAt(e.position);
    if (c >= 0) {
        const StageRow *row = m_view.row(m_view.selected());
        m_hold = Hold::Size;
        m_uid = row->uid;
        m_corner = c;
        m_grab = cornerOf(boxInView(*row), c) - e.position;
        m_anchor = cornerOf(row->box, (c + 2) % 4);
        return;
    }
    // (The picked one may show nothing now: its outline is all there is to take hold of, so a drag in it is for it. A
    // click is still for the one seen there.)
    const uint64_t uid = heldAt(e.position, e.mods.isAltDown(), &m_under);
    if (uid == 0)
        return;
    m_view.select(uid);
    m_hold = Hold::Move;
    m_uid = uid;
    m_from = m_view.row(uid)->layout;
}

void StagePicture::mouseDrag(const juce::MouseEvent &e)
{
    const juce::Rectangle<float> area = frameArea();
    const StageRow *row = m_view.row(m_uid);
    ToboProcessor *proc = ToboProcessor::ofMember(m_uid);
    if (m_hold == Hold::None || area.isEmpty() || !row || !proc || (!m_moved && e.getDistanceFromDragStart() < 3))
        return;
    m_moved = true;
    tobo::Layout l = row->layout;
    if (m_hold == Hold::Move) {
        l.x = m_from.x + (row->mirrored ? -1.0 : 1.0) * (double)e.getDistanceFromDragStartX() / area.getWidth();
        l.y = m_from.y + (double)e.getDistanceFromDragStartY() / area.getHeight();
        // (the middle holds on a little)
        if (std::abs(l.x) < 0.012)
            l.x = 0;
        if (std::abs(l.y) < 0.012)
            l.y = 0;
    } else {
        // The corner follows the pointer along the box's diagonal; the corner across stays where it is.
        const float sx = m_corner == 1 || m_corner == 2 ? 1.0f : -1.0f, sy = m_corner >= 2 ? 1.0f : -1.0f;
        const juce::Point<float> to = e.position + m_grab;
        const juce::Point<float> from(area.getX() + m_anchor.x * area.getWidth(), area.getY() + m_anchor.y * area.getHeight());
        const float dx = sx * row->w1 * area.getWidth(), dy = sy * row->h1 * area.getHeight();
        double s = ((to.x - from.x) * dx + (to.y - from.y) * dy) / std::max(1.0f, dx * dx + dy * dy);
        s = std::round(juce::jlimit(0.1, 4.0, s) * 100.0) / 100.0;
        if (std::abs(s - 1.0) < 0.015)
            s = 1;
        const double cx = m_anchor.x + sx * row->w1 * s * 0.5, cy = m_anchor.y + sy * row->h1 * s * 0.5;
        l.scale = s;
        l.x = row->mirrored ? 0.5 - cx : cx - 0.5;
        l.y = cy - 0.5;
    }
    tobo::Stage::get().setLayout(proc->member(), l);
    m_view.refreshRows();
}

void StagePicture::mouseUp(const juce::MouseEvent &)
{
    if (m_hold != Hold::None && m_moved) {
        if (ToboProcessor *proc = ToboProcessor::ofMember(m_uid))
            proc->stateChanged();
    } else if (m_hold == Hold::Move && m_under != 0) {
        m_view.select(m_under);
    }
    m_hold = Hold::None;
    m_under = 0;
}

void StagePicture::mouseDoubleClick(const juce::MouseEvent &e)
{
    const uint64_t uid = heldAt(e.position, e.mods.isAltDown());
    ToboProcessor *proc = ToboProcessor::ofMember(uid);
    if (!proc || cornerAt(e.position) >= 0)
        return;
    tobo::Layout l = tobo::Stage::get().settings(proc->member()).layout;
    l.x = l.y = 0;
    l.scale = 1;
    tobo::Stage::get().setLayout(proc->member(), l);
    proc->stateChanged();
    m_view.refreshRows();
}

void StagePicture::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel)
{
    const StageRow *row = m_view.row(m_view.selected());
    ToboProcessor *proc = row && row->video ? ToboProcessor::ofMember(row->uid) : nullptr;
    if (!proc || wheel.deltaY == 0)
        return;
    tobo::Layout l = tobo::Stage::get().settings(proc->member()).layout;
    l.scale = std::round(l.scale * std::exp((wheel.isReversed ? -1.0 : 1.0) * wheel.deltaY * 0.6) * 100.0) / 100.0;
    if (std::abs(l.scale - 1.0) < 0.03)
        l.scale = 1;
    tobo::Stage::get().setLayout(proc->member(), l);
    proc->stateChanged();
    m_view.refreshRows();
}

// ---------------------------------------------------------------- the list

void StageList::paint(juce::Graphics &g)
{
    const std::vector<StageRow> &rows = m_view.rows();
    const int n = (int)rows.size(), w = getWidth();
    const uint64_t picked = m_view.selected();
    for (int i = 0; i < n; ++i) {
        const StageRow &r = rows[(size_t)(n - 1 - i)];             // (the front is at the top)
        const juce::Rectangle<int> row(0, i * kRowH, w, kRowH);
        if (r.uid == picked) {
            g.setColour(theme::accent.withAlpha(0.2f));
            g.fillRect(row.reduced(0, 1));
            g.setColour(theme::accent);
            g.fillRect(row.getX(), row.getY() + 1, 3, kRowH - 2);
        }
        g.setColour(theme::line);
        g.fillRect(0, row.getBottom() - 1, w, 1);
        g.setColour(theme::dim);
        g.setFont(theme::font(11.5f, true));
        g.drawText(juce::String(n - i), row.withX(9).withWidth(20), juce::Justification::centredLeft, false);
        g.setColour(r.video ? theme::text : theme::dim);
        g.setFont(theme::font(13.0f));
        g.drawText(r.name, row.withX(30).withWidth(w - 30 - 92), juce::Justification::centredLeft, true);
        g.setFont(theme::font(12.0f));
        if (!r.video) {
            g.setColour(theme::dim);
            g.drawText("no picture", row.withX(w - 90).withWidth(84), juce::Justification::centredRight, false);
            continue;
        }
        g.setColour(r.opacity > 0 ? theme::text : theme::dim);
        g.drawText(juce::String((int)std::lround(r.opacity * 100.0)) + "%", row.withX(w - 90).withWidth(56), juce::Justification::centredRight, false);
        // in the frame now, or hidden
        const juce::Rectangle<float> dot((float)w - 22.0f, (float)row.getCentreY() - 5.0f, 10.0f, 10.0f);
        if (r.showing) {
            g.setColour(theme::cyan);
            g.fillEllipse(dot);
        } else {
            g.setColour(theme::dim);
            g.drawEllipse(dot.reduced(1.0f), 1.5f);
        }
    }
}

void StageList::mouseDown(const juce::MouseEvent &e)
{
    const std::vector<StageRow> &rows = m_view.rows();
    const int n = (int)rows.size(), i = e.y / kRowH;
    m_held = 0;
    if (e.y < 0 || i >= n)
        return;
    m_held = rows[(size_t)(n - 1 - i)].uid;
    m_view.select(m_held);
}

void StageList::mouseDrag(const juce::MouseEvent &e)
{
    const std::vector<StageRow> &rows = m_view.rows();
    const int n = (int)rows.size();
    ToboProcessor *proc = ToboProcessor::ofMember(m_held);
    if (!proc || n < 2 || e.getDistanceFromDragStart() < 4)
        return;
    int at = -1;
    for (int i = 0; i < n; ++i)
        if (rows[(size_t)i].uid == m_held)
            at = i;
    // (the row under the pointer is the place it takes, there and then)
    const int to = n - 1 - juce::jlimit(0, n - 1, (int)std::floor((double)e.y / kRowH));
    if (at < 0 || to == at)
        return;
    tobo::Stage::get().moveTo(proc->member(), to);
    m_view.refreshRows();
}

// ---------------------------------------------------------------- the window's content

StageView::StageView() : m_picture(*this, m_monitor), m_list(*this)
{
    setLookAndFeel(&m_look);
    setOpaque(true);
    addAndMakeVisible(m_picture);
    addAndMakeVisible(m_listPort);
    m_listPort.setViewedComponent(&m_list, false);
    m_listPort.setScrollBarsShown(true, false);
    m_listPort.setScrollBarThickness(8);
    for (juce::Button *b : {(juce::Button *)&m_reverse, (juce::Button *)&m_up, (juce::Button *)&m_down, (juce::Button *)&m_resetPlace,
                            (juce::Button *)&m_capture, (juce::Button *)&m_export, (juce::Button *)&m_show}) {
        addAndMakeVisible(b);
        b->setWantsKeyboardFocus(false);
    }
    for (juce::ComboBox *c : {&m_blend, &m_silent, &m_turn, &m_pivot, &m_tracks, &m_cols, &m_rowsBox, &m_size, &m_fps, &m_audio}) {
        addAndMakeVisible(c);
        c->setWantsKeyboardFocus(false);
    }
    for (DragNumber *d : {&m_posX, &m_posY, &m_scale}) {
        addAndMakeVisible(d);
        d->onChange = [this] { layoutEdited(false); };
        d->onDone = [this] { layoutEdited(true); };
    }
    for (juce::Slider *s : {&m_opacity, &m_master}) {
        addAndMakeVisible(s);
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        s->setRange(0.0, 100.0, 1.0);
        s->setDoubleClickReturnValue(true, 100.0);
        s->setWantsKeyboardFocus(false);
    }
    addChildComponent(m_chip);
    m_show.setVisible(false);

    // The opacities are the host's parameters, each sampler's own: the sliders move those of the sampler they are for.
    m_opacity.onDragStart = [this] {
        if (ToboProcessor *p = picked()) {
            m_opacityHeld = p->member().uid;
            p->opacityParam()->beginChangeGesture();
        }
    };
    m_opacity.onDragEnd = [this] {
        if (ToboProcessor *p = ToboProcessor::ofMember(m_opacityHeld))
            p->opacityParam()->endChangeGesture();
        m_opacityHeld = 0;
    };
    m_opacity.onValueChange = [this] {
        ToboProcessor *p = m_opacityHeld ? ToboProcessor::ofMember(m_opacityHeld) : picked();
        if (!p)
            return;
        setParam(p->opacityParam(), (float)(m_opacity.getValue() / 100.0), m_opacityHeld != 0);
        p->stateChanged();
        refreshRows();
    };
    m_master.onDragStart = [this] {
        m_masterHeld.clear();
        for (const StageRow &r : m_rows) {
            if (ToboProcessor *p = ToboProcessor::ofMember(r.uid)) {
                m_masterHeld.push_back(r.uid);
                p->masterParam()->beginChangeGesture();
            }
        }
    };
    m_master.onDragEnd = [this] {
        for (const uint64_t uid : m_masterHeld)
            if (ToboProcessor *p = ToboProcessor::ofMember(uid))
                p->masterParam()->endChangeGesture();
        m_masterHeld.clear();
    };
    m_master.onValueChange = [this] { masterEdited(); };

    m_blend.addItemList({"Normal", "Screen", "Add", "Multiply", "Lighten", "Darken", "Difference"}, 1);
    m_silent.addItemList({"Auto", "Keep picture", "Hide picture"}, 1);
    m_turn.addItemList({"Off", "Flip", "Right 90", "Left 90"}, 1);
    m_pivot.addItemList({"Own middle", "Frame middle"}, 1);
    m_tracks.addItem("Off", 1);
    for (int i = 2; i <= 16; ++i)
        m_tracks.addItem(juce::String(i) + " tracks", i);
    m_cols.addItem("Auto cols", 1);
    m_rowsBox.addItem("Auto rows", 1);
    for (int i = 1; i <= 16; ++i) {
        m_cols.addItem(juce::String(i) + (i == 1 ? " col" : " cols"), i + 1);
        m_rowsBox.addItem(juce::String(i) + (i == 1 ? " row" : " rows"), i + 1);
    }
    m_size.addItemList({"Source size", "1920 x 1080", "1280 x 720", "1080 x 1920 (vertical)", "1080 x 1080 (square)"}, 1);
    m_fps.addItemList({"Source fps", "24 fps", "25 fps", "30 fps", "50 fps", "60 fps"}, 1);
    m_audio.addItemList({"Sampler output", "Audio file...", "None"}, 1);
    showAudioName();

    m_reverse.onClick = [this] {
        tobo::Stage::get().reverse();
        refresh();
    };
    m_up.onClick = [this] {
        if (ToboProcessor *p = picked())
            tobo::Stage::get().move(p->member(), 1);
        refresh();
    };
    m_down.onClick = [this] {
        if (ToboProcessor *p = picked())
            tobo::Stage::get().move(p->member(), -1);
        refresh();
    };
    m_resetPlace.onClick = [this] {
        m_posX.setValue(0);
        m_posY.setValue(0);
        m_scale.setValue(100);
        layoutEdited(true);
    };
    m_turn.onChange = [this] {
        if (ToboProcessor *p = picked())
            p->setVideoTurn(m_turn.getSelectedId() - 1);
        refresh();
    };
    m_tracks.onChange = [this] {
        if (ToboProcessor *p = picked())
            p->setVideoTracks(m_tracks.getSelectedId());
        refresh();
    };
    for (juce::ComboBox *c : {&m_pivot, &m_cols, &m_rowsBox})
        c->onChange = [this] { layoutEdited(true); };
    m_blend.onChange = [this] { lookChanged(); };
    m_silent.onChange = [this] { lookChanged(); };
    const auto frameChanged = [this] {
        tobo::Frame f;
        f.size = m_size.getSelectedId() - 1;
        f.fps = m_fps.getSelectedId() - 1;
        tobo::Stage::get().setFrame(f, true);
        refresh();
    };
    m_size.onChange = frameChanged;
    m_fps.onChange = frameChanged;
    m_audio.onChange = [this] { audioChoiceChanged(); };
    m_capture.onClick = [this] { captureClicked(); };
    m_export.onClick = [this] { exportClicked(); };
    m_show.onClick = [this] {
        if (m_lastOut.existsAsFile())
            m_lastOut.revealToUser();
    };

    m_wasExporting = held().exporter.running();
    refresh();
    startTimerHz(10);
}

StageView::~StageView()
{
    stopTimer();
    m_chooser.reset();
    setLookAndFeel(nullptr);
}

const StageRow *StageView::row(uint64_t uid) const
{
    for (const StageRow &r : m_rows)
        if (r.uid == uid)
            return &r;
    return nullptr;
}

uint64_t StageView::selected() const
{
    const uint64_t uid = held().selected;
    return row(uid) ? uid : 0;
}

void StageView::select(uint64_t uid)
{
    if (held().selected == uid)
        return;
    held().selected = uid;
    refresh();
    m_picture.repaint();
    m_list.repaint();
}

ToboProcessor *StageView::picked()
{
    const uint64_t uid = selected();
    return uid ? ToboProcessor::ofMember(uid) : nullptr;
}

void StageView::refreshRows()
{
    std::vector<tobo::LiveLayer> live;
    tobo::Stage::get().live(live, nullptr);
    const juce::Rectangle<float> area = m_picture.frameArea();
    const double fw = area.isEmpty() ? 16.0 : area.getWidth(), fh = area.isEmpty() ? 9.0 : area.getHeight();

    std::vector<StageRow> rows;
    for (const tobo::LiveLayer &l : live) {
        StageRow r;
        r.uid = l.uid;
        r.name = l.path.empty() ? juce::String("No sample") : juce::File(juce::String::fromUTF8(l.path.c_str())).getFileName();
        r.video = l.video;
        r.opacity = l.opacity;
        r.master = l.master;
        r.layout = l.layout;
        const int n = std::min(16, std::max(1, l.scene.n));
        if (l.video && l.opacity > 0) {
            const tobo::Scene s = l.shown();
            for (int k = 0; k < n; ++k)
                r.showing = r.showing || (s.slot[k].head >= 0 && (n == 1 || !s.layers || s.slot[k].weight > 0));
        }
        // Where its pictures are. One picture (or the grain video's, all in one place) keeps its shape inside the area
        // it is given; on its side it fills that area; a grid is the area.
        const tobo::Layout lay = l.layout.limited();
        const bool one = n == 1 || l.scene.layers;
        const int turn = l.scene.slot[0].turn;
        int vw = 0, vh = 0;
        const bool sized = m_monitor.sizeOf(l.uid, vw, vh);
        if (one && turn % 2 == 0 && sized) {
            const double k = std::min(fw / vw, fh / vh);
            r.w1 = (float)(vw * k / fw);
            r.h1 = (float)(vh * k / fh);
        }
        r.mirrored = one && turn >= 4 && lay.pivot == 1;
        const float w = r.w1 * (float)lay.scale, h = r.h1 * (float)lay.scale;
        r.box = {(float)(0.5 + (r.mirrored ? -lay.x : lay.x)) - w * 0.5f, (float)(0.5 + lay.y) - h * 0.5f, w, h};
        // What it paints of that now. A grid paints the pictures in its cells: each fits inside its cell (on its side
        // it fills the cell), and a cell without a picture is nothing.
        if (r.showing && one) {
            r.painted.push_back(r.box);
        } else if (r.showing) {
            const tobo::Scene s = l.shown();
            int cols = 1, rws = 1;
            lay.grid(n, cols, rws);
            const double cw = lay.scale / cols, ch = lay.scale / rws;
            for (int k = 0; k < n; ++k) {
                const tobo::SlotView &v = s.slot[k];
                if (!(v.head >= 0))
                    continue;
                double cx = 0.5 + lay.x - lay.scale * 0.5 + (k % cols) * cw;
                const double cy = 0.5 + lay.y - lay.scale * 0.5 + (k / cols) * ch;
                if (lay.pivot == 1 && v.turn >= 4)
                    cx = 1.0 - (cx + cw);
                double pw = cw, ph = ch;
                if (sized) {
                    const bool side = v.turn % 2 == 1;
                    const double rw = side ? vh : vw, rh = side ? vw : vh;
                    const double q = side ? std::max(cw * fw / rw, ch * fh / rh) : std::min(cw * fw / rw, ch * fh / rh);
                    pw = std::min(cw, rw * q / fw);
                    ph = std::min(ch, rh * q / fh);
                }
                r.painted.push_back({(float)(cx + (cw - pw) * 0.5), (float)(cy + (ch - ph) * 0.5), (float)pw, (float)ph});
            }
        }
        rows.push_back(std::move(r));
    }

    // (the picked one has gone, or there was none: the front one with pictures)
    uint64_t &picked = held().selected;
    bool there = false;
    for (const StageRow &r : rows)
        there = there || r.uid == picked;
    if (!there) {
        picked = rows.empty() ? 0 : rows.back().uid;
        for (const StageRow &r : rows)
            if (r.video)
                picked = r.uid;
    }

    if (rows == m_rows)
        return;
    m_rows = std::move(rows);
    m_list.setSize(std::max(1, m_listPort.getMaximumVisibleWidth()), std::max(m_listPort.getMaximumVisibleHeight(), (int)m_rows.size() * StageList::kRowH));
    m_list.repaint();
    m_picture.repaint();
}

void StageView::resized()
{
    const int x = getWidth() - kSide, h = getHeight();
    m_picture.setBounds(0, 0, std::max(0, x), h);
    m_expY = h - kExpH;
    m_capY = m_expY - kCapH;
    m_frameY = m_capY - kFrameH;
    m_layerY = m_frameY - kLayerH;

    m_reverse.setBounds(x + kSide - kPad - 66, 10, 66, 22);
    m_listPort.setBounds(x + kPad, kListY, kInner, std::max(0, m_layerY - 10 - kListY));
    m_list.setSize(std::max(1, m_listPort.getMaximumVisibleWidth()), std::max(m_listPort.getMaximumVisibleHeight(), (int)m_rows.size() * StageList::kRowH));

    int y = m_layerY;
    m_up.setBounds(x + kSide - kPad - 56, y, 26, 22);
    m_down.setBounds(x + kSide - kPad - 26, y, 26, 22);
    m_opacity.setBounds(x + kPad + kLabel, y + 27, kInner - kLabel - 40, 22);
    m_blend.setBounds(x + kPad + kLabel, y + 54, 104, 24);
    m_silent.setBounds(x + kPad + 222, y + 54, kInner - 222, 24);
    m_posX.setBounds(x + kPad + kLabel, y + 82, 56, 22);
    m_posY.setBounds(x + kPad + kLabel + 62, y + 82, 56, 22);
    m_scale.setBounds(x + kPad + kLabel + 124, y + 82, 74, 22);
    m_resetPlace.setBounds(x + kPad + kLabel + 204, y + 82, kInner - kLabel - 204, 22);
    m_turn.setBounds(x + kPad + kLabel, y + 108, 104, 24);
    m_pivot.setBounds(x + kPad + 222, y + 108, kInner - 222, 24);
    m_tracks.setBounds(x + kPad + kLabel, y + 135, 86, 24);
    m_cols.setBounds(x + kPad + kLabel + 92, y + 135, 90, 24);
    m_rowsBox.setBounds(x + kPad + kLabel + 188, y + 135, kInner - kLabel - 188, 24);

    y = m_frameY;
    m_size.setBounds(x + kPad + 84, y, 150, 24);
    m_fps.setBounds(x + kPad + 240, y, kInner - 240, 24);
    m_master.setBounds(x + kPad + kLabel, y + 28, kInner - kLabel - 40, 22);

    y = m_capY;
    m_capture.setBounds(x + kPad, y + 26, 132, 26);

    y = m_expY;
    m_audio.setBounds(x + kPad + 84, y, kInner - 84, 24);
    m_export.setBounds(x + kPad, y + 29, kInner, 28);
    m_show.setBounds(x + kPad, y + 61, 124, 22);
    m_chip.setBounds(x + kPad + 132, y + 61, kInner - 132, 22);
    m_picture.refreshClient();
}

void StageView::paint(juce::Graphics &g)
{
    const int x = getWidth() - kSide;
    g.setColour(theme::panel);
    g.fillRect(x, 0, kSide, getHeight());
    g.setColour(theme::line);
    g.fillRect(x, 0, 1, getHeight());
    const auto rule = [&](int y) {
        g.setColour(theme::line);
        g.fillRect(x + kPad, y - 6, kInner, 1);
    };
    const auto label = [&](const char *text, int lx, int y, int h) {
        g.setColour(theme::dim);
        g.setFont(theme::font(11.5f, true));
        g.drawText(text, x + kPad + lx, y, lx == 0 ? kLabel - 2 : 48, h, juce::Justification::centredLeft, false);
    };

    // ---- the samplers
    theme::tag(g, juce::Rectangle<float>((float)(x + kPad), 10.0f, 74.0f, 22.0f), "LAYERS", theme::cyan);
    g.setColour(theme::dim);
    g.setFont(theme::font(12.0f));
    g.drawText(m_rows.empty() ? juce::String("no sampler") : "front to back: drag to reorder", x + kPad + 84, 10, kInner - 84 - 72, 22, juce::Justification::centredLeft, true);
    g.setColour(theme::well);
    g.fillRect(m_listPort.getBounds());

    // ---- the picked one
    int y = m_layerY;
    rule(y);
    theme::tag(g, juce::Rectangle<float>((float)(x + kPad), (float)y, 66.0f, 22.0f), "LAYER", theme::lilac);
    g.setColour(theme::text);
    g.setFont(theme::font(13.0f, true));
    g.drawText(m_name, x + kPad + 76, y, kInner - 76 - 62 - 70, 22, juce::Justification::centredLeft, true);
    g.setColour(theme::dim);
    g.setFont(theme::font(11.5f, true));
    g.drawText(m_place, x + kSide - kPad - 62 - 68, y, 64, 22, juce::Justification::centredRight, false);
    label("OPACITY", 0, y + 27, 22);
    label("BLEND", 0, y + 54, 24);
    label("SILENT", 172, y + 54, 24);
    label("PLACE", 0, y + 82, 22);
    label("TURN", 0, y + 108, 24);
    label("ABOUT", 172, y + 108, 24);
    label("GRID", 0, y + 135, 24);
    g.setFont(theme::font(12.0f));
    g.setColour(m_opacity.isEnabled() ? theme::text : theme::dim);
    g.drawText(juce::String((int)std::lround(m_opacity.getValue())) + "%", x + kSide - kPad - 36, y + 27, 36, 22, juce::Justification::centredRight, false);

    // ---- the frame, and the opacity of all of it
    y = m_frameY;
    rule(y);
    theme::tag(g, juce::Rectangle<float>((float)(x + kPad), (float)y + 1.0f, 74.0f, 22.0f), "FRAME", theme::cyan);
    label("MASTER", 0, y + 28, 22);
    g.setFont(theme::font(12.0f));
    g.setColour(theme::text);
    g.drawText(juce::String((int)std::lround(m_master.getValue())) + "%", x + kSide - kPad - 36, y + 28, 36, 22, juce::Justification::centredRight, false);

    // ---- capture
    y = m_capY;
    rule(y);
    theme::tag(g, juce::Rectangle<float>((float)(x + kPad), (float)y, 84.0f, 22.0f), "CAPTURE", theme::peach);
    {
        const juce::Rectangle<int> r(x + kPad + 94, y, kInner - 94, 22);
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
    g.drawFittedText(m_capHint, x + kPad + 140, y + 26, kInner - 140, 26, juce::Justification::centredLeft, 2, 0.8f);

    // ---- export
    y = m_expY;
    rule(y);
    theme::tag(g, juce::Rectangle<float>((float)(x + kPad), (float)y + 1.0f, 76.0f, 22.0f), "EXPORT", theme::pink);
    tobo::Exporter &ex = held().exporter;
    const juce::Rectangle<int> bar(x + kPad, y + 64, kInner, 16);
    if (ex.running()) {
        g.setColour(theme::well);
        g.fillRoundedRectangle(bar.toFloat(), 3.0f);
        g.setColour(theme::pink);
        g.fillRoundedRectangle(bar.toFloat().withWidth(std::max(4.0f, (float)bar.getWidth() * ex.progress())), 3.0f);
        g.setColour(theme::text);
        g.setFont(theme::font(11.0f, true));
        g.drawText(juce::String((int)std::floor(ex.progress() * 100.0f)) + "%", bar, juce::Justification::centred, false);
    } else if (!m_chip.isVisible()) {
        g.setColour(m_expError ? theme::red : theme::dim);
        g.setFont(theme::font(12.0f));
        g.drawText(m_expStatus, bar, juce::Justification::centredLeft, true);
    }
}

void StageView::timerCallback()
{
    ++m_blink;
    refresh();
}

void StageView::refresh()
{
    using S = tobo::Capture::State;
    tobo::Stage &stage = tobo::Stage::get();
    refreshRows();

    // ---- the picked sampler
    ToboProcessor *p = picked();
    for (juce::Component *c : {(juce::Component *)&m_opacity, (juce::Component *)&m_blend, (juce::Component *)&m_silent, (juce::Component *)&m_posX,
                               (juce::Component *)&m_posY, (juce::Component *)&m_scale})
        c->setEnabled(p != nullptr);
    m_reverse.setEnabled(m_rows.size() > 1);
    if (!p) {
        m_name = "No sampler";
        m_place.clear();
        for (juce::Component *c : {(juce::Component *)&m_up, (juce::Component *)&m_down, (juce::Component *)&m_resetPlace, (juce::Component *)&m_turn,
                                   (juce::Component *)&m_pivot, (juce::Component *)&m_tracks, (juce::Component *)&m_cols, (juce::Component *)&m_rowsBox})
            c->setEnabled(false);
    } else {
        int index = 0, count = 1;
        bool keeps = true;
        stage.place(p->member(), index, count, keeps);
        const tobo::LayerSettings ls = stage.settings(p->member());
        m_name = row(p->member().uid)->name;
        m_place = count < 2 ? juce::String() : juce::String(index == count - 1 ? "FRONT  " : index == 0 ? "BACK  " : "") + juce::String(index + 1) + " OF " + juce::String(count);
        m_up.setEnabled(index < count - 1);
        m_down.setEnabled(index > 0);
        // (the host may be moving it: the slider follows)
        if (!m_opacity.isMouseButtonDown())
            m_opacity.setValue(ls.opacity * 100.0, juce::dontSendNotification);
        if (!m_blend.isPopupActive())
            m_blend.setSelectedId(ls.blend + 1, juce::dontSendNotification);
        // Left to itself, the lowest sampler with pictures keeps its picture between notes and the ones above it do not.
        const juce::String autoName = keeps ? "Auto (keep)" : "Auto (hide)";
        if (m_silent.getItemText(0) != autoName)
            m_silent.changeItemText(1, autoName);
        if (!m_silent.isPopupActive())
            m_silent.setSelectedId(ls.silent + 1, juce::dontSendNotification);

        if (!m_posX.held() && !m_posY.held() && !m_scale.held()) {
            m_posX.setValue(ls.layout.x * 100.0);
            m_posY.setValue(ls.layout.y * 100.0);
            m_scale.setValue(ls.layout.scale * 100.0);
        }
        m_resetPlace.setEnabled(ls.layout.x != 0 || ls.layout.y != 0 || ls.layout.scale != 1);
        const int turn = p->videoTurn();
        m_turn.setEnabled(turn >= 0);
        if (!m_turn.isPopupActive())
            m_turn.setSelectedId(std::max(0, turn) + 1, juce::dontSendNotification);
        m_pivot.setEnabled(turn == 1);                  // (only a mirrored picture can change sides)
        if (!m_pivot.isPopupActive())
            m_pivot.setSelectedId(ls.layout.pivot + 1, juce::dontSendNotification);
        const int tracks = p->videoTracks();
        const bool grid = p->videoGrid();
        m_tracks.setEnabled(tracks >= 1);
        if (!m_tracks.isPopupActive())
            m_tracks.setSelectedId(std::max(1, tracks), juce::dontSendNotification);
        m_cols.setEnabled(grid);
        m_rowsBox.setEnabled(grid);
        if (!m_cols.isPopupActive())
            m_cols.setSelectedId(ls.layout.cols + 1, juce::dontSendNotification);
        if (!m_rowsBox.isPopupActive())
            m_rowsBox.setSelectedId(ls.layout.rows + 1, juce::dontSendNotification);
    }

    // ---- what all samplers share
    const tobo::Frame frame = stage.frame();
    if (!m_size.isPopupActive())
        m_size.setSelectedId(frame.size + 1, juce::dontSendNotification);
    if (!m_fps.isPopupActive())
        m_fps.setSelectedId(frame.fps + 1, juce::dontSendNotification);
    double master = 1;
    for (const StageRow &r : m_rows)
        master *= r.master;
    m_master.setEnabled(!m_rows.empty());
    if (!m_master.isMouseButtonDown())
        m_master.setValue(master * 100.0, juce::dontSendNotification);

    // ---- capture: every sampler at once
    const tobo::Stage::Summary sum = stage.summary();
    const bool multi = sum.samplers > 1;
    const bool anyTake = sum.takes > 0, canArm = sum.withVideo > 0;
    tobo::Exporter &ex = held().exporter;
    const bool running = ex.running();
    m_canExport = sum.videoTakes > 0 && sum.state == S::Idle;
    m_capLive = false;
    m_capHint = multi ? "Arm, then play in Live: every sampler is captured." : "Arm, then play in Live. Stopping Live ends the take.";
    switch (sum.state) {
    case S::Idle:
        m_capture.setButtonText(anyTake ? "NEW CAPTURE" : multi ? "ARM ALL" : "ARM CAPTURE");
        m_capture.setEnabled(canArm && !running);
        m_capStatus = anyTake ? juce::String(sum.takes) + (sum.takes == 1 ? " TAKE  " : " TAKES  ") + clock(sum.takeSeconds) : juce::String();
        if (sum.message.isNotEmpty())
            m_capHint = sum.message;
        else if (!canArm)
            m_capHint = "Capturing needs a video file loaded in a sampler.";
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
        m_capStatus = "REC  " + clock(sum.seconds);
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
    const bool ready = !running && sum.videoTakes > 0;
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

    repaint(getWidth() - kSide, 0, kSide, getHeight());
}

void StageView::lookChanged()
{
    ToboProcessor *p = picked();
    if (!p)
        return;
    tobo::Stage &stage = tobo::Stage::get();
    stage.setLook(p->member(), stage.settings(p->member()).opacity, m_blend.getSelectedId() - 1, m_silent.getSelectedId() - 1);
    p->stateChanged();
    refresh();
}

void StageView::layoutEdited(bool done)
{
    ToboProcessor *p = picked();
    if (!p)
        return;
    tobo::Layout l;
    l.x = m_posX.value() / 100.0;
    l.y = m_posY.value() / 100.0;
    l.scale = m_scale.value() / 100.0;
    l.pivot = std::max(0, m_pivot.getSelectedId() - 1);
    l.cols = std::max(0, m_cols.getSelectedId() - 1);
    l.rows = std::max(0, m_rowsBox.getSelectedId() - 1);
    tobo::Stage::get().setLayout(p->member(), l);
    if (done)
        p->stateChanged();
    refreshRows();
    repaint(getWidth() - kSide, 0, kSide, getHeight());
}

// The opacity of the whole picture is every sampler's say in it, multiplied. Set here, the bottom sampler says all of
// it and the others stand at 100%.
void StageView::masterEdited()
{
    const float to = (float)(m_master.getValue() / 100.0);
    bool first = true;
    for (const StageRow &r : m_rows) {
        ToboProcessor *p = ToboProcessor::ofMember(r.uid);
        if (!p)
            continue;
        const bool inGesture = std::find(m_masterHeld.begin(), m_masterHeld.end(), r.uid) != m_masterHeld.end();
        setParam(p->masterParam(), first ? to : 1.0f, inGesture);
        p->stateChanged();
        first = false;
    }
    refreshRows();
    repaint(getWidth() - kSide, 0, kSide, getHeight());
}

void StageView::captureClicked()
{
    tobo::Stage &stage = tobo::Stage::get();
    if (stage.summary().state == tobo::Capture::State::Idle) {
        m_expStatus.clear();
        m_expError = false;
        stage.armAll();
    } else {
        stage.stopAll();
    }
    refresh();
}

// The combo box names the sound file once one is picked.
void StageView::showAudioName()
{
    const Held &h = held();
    const juce::String name = juce::File(h.audioFile).getFileName();
    m_audio.changeItemText(2, h.audio == 1 && name.isNotEmpty() ? "File: " + name : juce::String("Audio file..."));
    m_audio.setSelectedId(h.audio + 1, juce::dontSendNotification);
}

void StageView::audioChoiceChanged()
{
    const int choice = m_audio.getSelectedId() - 1;
    if (choice != 1) {
        held().audio = choice;
        showAudioName();
        return;
    }
    juce::File start(held().audioFile);
    if (!start.existsAsFile())
        start = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    m_chooser.reset(new juce::FileChooser("The sound for the video (it starts where the capture started)", start,
                                          "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg;*.opus;*.wma;*.mp4;*.mov", true, false, this));
    juce::Component::SafePointer<StageView> safe(this);
    m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser &fc) {
        if (safe == nullptr)
            return;
        const juce::File f = fc.getResult();
        Held &h = held();
        if (f.existsAsFile()) {
            h.audioFile = f.getFullPathName();
            h.audio = 1;
        } else {
            h.audio = juce::File(h.audioFile).existsAsFile() ? 1 : 0;
        }
        safe->showAudioName();
    });
}

void StageView::exportClicked()
{
    tobo::Exporter &ex = held().exporter;
    if (ex.running()) {
        ex.cancel();
        return;
    }
    std::vector<tobo::ExportLayer> layers;
    tobo::Stage::get().exportLayers(layers);
    juce::File video;
    for (const tobo::ExportLayer &l : layers) {
        if (tobo::isVideoFile(l.take->videoPath)) {
            video = juce::File(juce::String::fromUTF8(l.take->videoPath.c_str()));
            break;
        }
    }
    if (video == juce::File())
        return;

    juce::File folder(held().folder);
    if (!folder.isDirectory())
        folder = video.getParentDirectory();
    if (!folder.isDirectory())
        folder = juce::File::getSpecialLocation(juce::File::userMoviesDirectory);
    const juce::File suggestion = folder.getNonexistentChildFile(video.getFileNameWithoutExtension() + " - Bebo", ".mp4", true);

    m_chooser.reset(new juce::FileChooser("Export the video", suggestion, "*.mp4", true, false, this));
    juce::Component::SafePointer<StageView> safe(this);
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

void StageView::startExport(const juce::File &out)
{
    std::vector<tobo::ExportLayer> layers;
    tobo::Stage::get().exportLayers(layers);
    if (layers.empty())
        return;
    Held &h = held();
    h.folder = out.getParentDirectory().getFullPathName();

    tobo::ExportSettings s;
    const tobo::Frame frame = tobo::Stage::get().frame();
    frame.pixels(s.width, s.height);
    s.fpsNum = frame.rate();
    s.fpsDen = 1;
    s.audio = h.audio;
    s.audioPath = h.audioFile.toStdString();
    s.outPath = out.getFullPathName().toStdString();

    m_lastOut = out;
    m_chip.setVisible(false);
    m_show.setVisible(false);
    m_expError = false;
    m_expStatus.clear();
    if (!h.exporter.start(std::move(layers), s)) {
        m_expStatus = "The export did not start";
        m_expError = true;
    }
    m_wasExporting = true;
    refresh();
}

// ---------------------------------------------------------------- the window

namespace {

class Window : public juce::DocumentWindow {
public:
    Window()
        : juce::DocumentWindow("Bebo Sampler - Compositor", theme::desk,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new StageView(), false);
        setResizable(true, false);
        setResizeLimits(820, 540, 8192, 8192);
        if (held().bounds.isEmpty())
            centreWithSize(1180, 640);
        else
            setBounds(held().bounds);
        // (above the host's own windows: it is there to be looked at while the host plays)
        setAlwaysOnTop(true);
        setVisible(true);
    }
    ~Window() override { held().bounds = getBounds(); }
    void closeButtonPressed() override
    {
        juce::MessageManager::callAsync([] { StageWindow::close(); });
    }
};

std::unique_ptr<Window> s_window;

} // namespace

void StageWindow::show(uint64_t uid, const UiSettings &from)
{
    Held &h = held();
    if (!h.seeded) {
        h.seeded = true;
        h.audio = from.exportAudio;
        h.audioFile = from.exportAudioFile;
        h.folder = from.exportFolder;
    }
    if (!s_window) {
        h.selected = uid;
        s_window.reset(new Window());
        return;
    }
    if (auto *view = dynamic_cast<StageView *>(s_window->getContentComponent()))
        view->select(uid);
    if (s_window->isMinimised())
        s_window->setMinimised(false);
    s_window->toFront(false);
}

bool StageWindow::shown()
{
    return s_window != nullptr;
}

void StageWindow::close()
{
    s_window.reset();
}

void StageWindow::shutDown()
{
    const auto drop = [] {
        s_window.reset();
        s_held.reset();
    };
    // (windows belong to the message thread)
    if (juce::MessageManager::existsAndIsCurrentThread())
        drop();
    else
        juce::MessageManager::callAsync(drop);
}
