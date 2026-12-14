#include "PanelView.h"

#include <cmath>
#include <mutex>

// The drawing code under the JSFX (fonts, picture caches) is shared by every instance: one draws at a time.
static std::mutex &gfxMutex()
{
    static std::mutex m;
    return m;
}

PanelView::PanelView(ToboProcessor &p) : juce::Thread("TOBO panel"), m_proc(p), m_engine(p.engine())
{
    setOpaque(true);
    setWantsKeyboardFocus(true);
    startThread();
}

PanelView::~PanelView()
{
    stopThread(4000);
    cancelPendingUpdate();
}

void PanelView::updateSize()
{
    const juce::ScopedLock lock(m_inLock);
    m_pxW = std::max(0, (int)std::lround(getWidth() * m_scale));
    m_pxH = std::max(0, (int)std::lround(getHeight() * m_scale));
}

void PanelView::resized()
{
    {
        const juce::ScopedLock lock(m_inLock);
        m_scale = (double)juce::Component::getApproximateScaleFactorForComponent(this);
        if (!(m_scale > 0.1))
            m_scale = 1.0;
    }
    updateSize();
}

void PanelView::paint(juce::Graphics &g)
{
    // The real number of pixels under a point is known here: the panel is drawn at exactly that.
    const double phys = (double)g.getInternalContext().getPhysicalPixelScaleFactor();
    if (phys > 0.1 && std::abs(phys - m_scale) > 0.001) {
        {
            const juce::ScopedLock lock(m_inLock);
            m_scale = phys;
        }
        updateSize();
        notify();
    }

    {
        const juce::ScopedLock lock(m_frontLock);
        if (m_frontW > 0 && m_frontH > 0 && (m_frontNew || m_image.getWidth() != m_frontW || m_image.getHeight() != m_frontH)) {
            if (m_image.getWidth() != m_frontW || m_image.getHeight() != m_frontH)
                m_image = juce::Image(juce::Image::ARGB, m_frontW, m_frontH, false, juce::SoftwareImageType());
            juce::Image::BitmapData bd(m_image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < m_frontH; ++y)
                memcpy(bd.getLinePointer(y), m_front.data() + (size_t)y * m_frontW, (size_t)m_frontW * 4);
            m_frontNew = false;
        }
    }

    if (m_image.isNull()) {
        g.fillAll(juce::Colour(0xff17181b));
        return;
    }
    const bool exact = m_image.getWidth() == (int)std::lround(getWidth() * phys) && m_image.getHeight() == (int)std::lround(getHeight() * phys);
    g.setImageResamplingQuality(exact ? juce::Graphics::lowResamplingQuality : juce::Graphics::mediumResamplingQuality);
    g.drawImage(m_image, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}

// ---------------------------------------------------------------- the mouse and the keys

static uint32_t modsOf(const juce::ModifierKeys &m)
{
    return (uint32_t)((m.isCtrlDown() || m.isCommandDown() ? ysfx_mod_ctrl : 0) | (m.isShiftDown() ? ysfx_mod_shift : 0) |
                      (m.isAltDown() ? ysfx_mod_alt : 0));
}

static uint32_t buttonsOf(const juce::ModifierKeys &m)
{
    return (uint32_t)((m.isLeftButtonDown() ? ysfx_button_left : 0) | (m.isRightButtonDown() ? ysfx_button_right : 0) |
                      (m.isMiddleButtonDown() ? ysfx_button_middle : 0));
}

void PanelView::setHidden(bool hidden)
{
    if (m_hidden.exchange(hidden) != hidden && !hidden)
        poke();
}

void PanelView::poke()
{
    ++m_inputSeq;
    notify();
}

// Only the part of the picture that changed is painted again.
void PanelView::handleAsyncUpdate()
{
    int x0, y0, x1, y1, fw, fh;
    {
        const juce::ScopedLock lock(m_frontLock);
        x0 = m_dirtyX0;
        y0 = m_dirtyY0;
        x1 = m_dirtyX1;
        y1 = m_dirtyY1;
        fw = m_frontW;
        fh = m_frontH;
        m_dirtyX0 = m_dirtyY0 = m_dirtyX1 = m_dirtyY1 = 0;
    }
    if (fw <= 0 || fh <= 0 || m_image.getWidth() != fw || m_image.getHeight() != fh || (x0 == 0 && y0 == 0 && x1 >= fw && y1 >= fh)) {
        repaint();
        return;
    }
    if (x1 <= x0 || y1 <= y0)
        return;
    const double kx = (double)getWidth() / fw, ky = (double)getHeight() / fh;
    repaint(juce::Rectangle<int>::leftTopRightBottom((int)std::floor(x0 * kx) - 2, (int)std::floor(y0 * ky) - 2,
                                                     (int)std::ceil(x1 * kx) + 2, (int)std::ceil(y1 * ky) + 2));
}

void PanelView::mouse(const juce::MouseEvent &e)
{
    {
        const juce::ScopedLock lock(m_inLock);
        m_mx = (int)std::floor(e.position.x * m_scale);
        m_my = (int)std::floor(e.position.y * m_scale);
        m_buttons = buttonsOf(e.mods);
        m_mods = modsOf(e.mods);
    }
    poke();
}

// The logo is part of the panel's still picture, and the panel has nothing to click there: a click on it opens the
// About card. (15901, 15902: what of the panel is under the pointer, and its open menu; a tip or a menu's list can
// lie over the logo.)
bool PanelView::overLogo(juce::Point<float> at) const
{
    if (getWidth() < 8)
        return false;
    const float u = (float)getWidth() / 1152.0f;
    return juce::Rectangle<float>(512.0f, 271.0f, 130.0f, 56.0f).contains(at / u) && m_engine.gmem(15901) == 0 && m_engine.gmem(15902) == 0;
}

void PanelView::mouseMove(const juce::MouseEvent &e)
{
    mouse(e);
    setMouseCursor(onLogo && overLogo(e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void PanelView::mouseDown(const juce::MouseEvent &e)
{
    if (!hasKeyboardFocus(false))
        grabKeyboardFocus();
    mouse(e);
    m_logoDown = e.mods.isLeftButtonDown() && overLogo(e.position);
    const juce::ScopedLock lock(m_inLock);
    m_pressed |= m_buttons;
}

void PanelView::mouseUp(const juce::MouseEvent &e)
{
    // The event still names the button that was just let go (that is how JUCE says which one it was). Taken as it is,
    // the panel would see the button held until the mouse next moved, and a click with a still hand would do nothing.
    mouse(e);
    {
        const juce::ScopedLock lock(m_inLock);
        m_buttons = buttonsOf(juce::ModifierKeys::getCurrentModifiers());
    }
    const bool logo = m_logoDown && overLogo(e.position);
    m_logoDown = false;
    if (logo && onLogo)
        onLogo();
}

void PanelView::mouseEnter(const juce::MouseEvent &e)
{
    m_over = true;
    mouse(e);
}

void PanelView::mouseExit(const juce::MouseEvent &e)
{
    m_over = false;
    mouse(e);
    const juce::ScopedLock lock(m_inLock);
    if (m_buttons == 0) {
        m_mx = -1000;
        m_my = -1000;
    }
}

void PanelView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
    mouse(e);
    {
        const juce::ScopedLock lock(m_inLock);
        // (a notch is 60/256 here and 120 in the JSFX: ysfx multiplies by 512.) With Shift the wheel counts as a
        // sideways one too: ysfx tells the JSFX of Shift only while a button is down, so the sample view's
        // "Shift + wheel" would never be seen. (The view moves when the sideways wheel does; a knob takes the other.)
        m_wheel += w.deltaY;
        m_hwheel += w.deltaX + (e.mods.isShiftDown() && w.deltaX == 0 ? w.deltaY : 0);
    }
    poke();
}

void PanelView::modifierKeysChanged(const juce::ModifierKeys &mods)
{
    {
        const juce::ScopedLock lock(m_inLock);
        m_mods = modsOf(mods);
    }
    poke();
}

bool PanelView::keyPressed(const juce::KeyPress &key)
{
    uint32_t code = 0;
    const int kc = key.getKeyCode();
    if (kc == juce::KeyPress::returnKey)
        code = 13;
    else if (kc == juce::KeyPress::escapeKey)
        code = 27;
    else if (kc == juce::KeyPress::backspaceKey)
        code = 8;
    else {
        const juce::juce_wchar c = key.getTextCharacter();
        if (c >= 32 && c <= 126)
            code = (uint32_t)c;
    }
    if (code == 0)
        return false;

    // The panel wants keys only while a value is being typed (and Esc to close its options): everything else is the
    // host's, the space bar above all.
    const bool typing = m_engine.gmem(69) >= 0;
    const bool options = m_engine.gmem(70) != 0;
    if (!typing && code != 27)
        return false;
    {
        const juce::ScopedLock lock(m_inLock);
        m_keys.push_back(code);
    }
    poke();
    return typing || options;
}

void PanelView::filesDropped(const juce::StringArray &files, int x, int y)
{
    const juce::ScopedLock lock(m_inLock);
    m_dropNew.clear();
    for (const juce::String &f : files)
        m_dropNew.push_back(f.toStdString());
    m_dropPending = !m_dropNew.empty();
    m_mx = (int)std::floor(x * m_scale);
    m_my = (int)std::floor(y * m_scale);
    poke();
}

const char *PanelView::dropFile(void *user, int32_t index)
{
    PanelView *self = (PanelView *)user;
    if (index < 0) {
        self->m_drop.clear();
        return nullptr;
    }
    if ((size_t)index >= self->m_drop.size())
        return nullptr;
    return self->m_drop[(size_t)index].c_str();
}

// ---------------------------------------------------------------- the drawing thread

void PanelView::run()
{
    PanelBuffer &buf = m_proc.panelBuffer();
    std::vector<uint32_t> keys;
    uint32_t seenInput = 0;
    int still = 0;                 // frames in a row that changed nothing

    while (!threadShouldExit()) {
        const juce::uint32 t0 = juce::Time::getMillisecondCounter();
        if (!m_engine.isLoaded()) {
            wait(200);
            continue;
        }
        if (m_hidden.load()) {
            wait(250);
            continue;
        }

        int W, H, mx, my;
        uint32_t buttons, mods;
        double wheel, hwheel, scale;
        keys.clear();
        {
            const juce::ScopedLock lock(m_inLock);
            W = m_pxW;
            H = m_pxH;
            mx = m_mx;
            my = m_my;
            buttons = m_buttons | m_pressed;      // (a press and release between two frames is still shown for one)
            m_pressed = 0;
            mods = m_mods;
            wheel = m_wheel;
            hwheel = m_hwheel;
            scale = m_scale;
            m_wheel = m_hwheel = 0;
            keys.swap(m_keys);
            if (m_dropPending) {
                m_drop = m_dropNew;
                m_dropPending = false;
            }
        }
        if (W < 8 || H < 8) {
            wait(50);
            continue;
        }

        bool dirty = false;
        {
            std::lock_guard<std::mutex> one(gfxMutex());
            if (buf.width != W || buf.height != H) {
                buf.pixels.assign((size_t)W * H, 0xFF000000u);
                buf.width = W;
                buf.height = H;
                dirty = true;
            }
            ysfx_t *fx = m_engine.fx();
            ysfx_gfx_config_t gc{};
            gc.user_data = this;
            gc.pixel_width = (uint32_t)W;
            gc.pixel_height = (uint32_t)H;
            gc.pixel_stride = (uint32_t)W * 4;
            gc.pixels = (uint8_t *)buf.pixels.data();
            gc.scale_factor = scale;
            gc.get_drop_file = &PanelView::dropFile;
            ysfx_gfx_setup(fx, &gc);
            for (uint32_t k : keys) {
                ysfx_gfx_add_key(fx, 0, k, true);
                ysfx_gfx_add_key(fx, 0, k, false);
            }
            ysfx_gfx_update_mouse(fx, mods, mx, my, buttons, wheel, hwheel);
            ysfx_gfx_set_window_state(fx, m_focus.load(), true, m_over.load());
            if (ysfx_gfx_run(fx))
                dirty = true;
        }

        // What differs from the picture on screen is copied, and only that part is painted again.
        bool changed = false;
        {
            const juce::ScopedLock lock(m_frontLock);
            const uint32_t *src = buf.pixels.data();
            if (m_frontW != W || m_frontH != H) {
                m_front.resize((size_t)W * H);
                uint32_t *d = m_front.data();
                for (size_t i = 0, n = (size_t)W * H; i < n; ++i)
                    d[i] = src[i] | 0xFF000000u;
                m_frontW = W;
                m_frontH = H;
                m_dirtyX0 = m_dirtyY0 = 0;
                m_dirtyX1 = W;
                m_dirtyY1 = H;
                changed = true;
            } else if (dirty) {
                int x0 = W, y0 = H, x1 = 0, y1 = 0;
                for (int y = 0; y < H; ++y) {
                    const uint32_t *s = src + (size_t)y * W;
                    uint32_t *d = m_front.data() + (size_t)y * W;
                    int a = 0;
                    while (a < W && (s[a] | 0xFF000000u) == d[a])
                        ++a;
                    if (a == W)
                        continue;
                    int b = W - 1;
                    while (b > a && (s[b] | 0xFF000000u) == d[b])
                        --b;
                    for (int x = a; x <= b; ++x)
                        d[x] = s[x] | 0xFF000000u;
                    x0 = std::min(x0, a);
                    x1 = std::max(x1, b + 1);
                    y0 = std::min(y0, y);
                    y1 = y + 1;
                }
                if (x1 > x0) {
                    if (m_dirtyX1 > m_dirtyX0 && m_dirtyY1 > m_dirtyY0) {
                        x0 = std::min(x0, m_dirtyX0);
                        y0 = std::min(y0, m_dirtyY0);
                        x1 = std::max(x1, m_dirtyX1);
                        y1 = std::max(y1, m_dirtyY1);
                    }
                    m_dirtyX0 = x0;
                    m_dirtyY0 = y0;
                    m_dirtyX1 = x1;
                    m_dirtyY1 = y1;
                    changed = true;
                }
            }
            if (changed)
                m_frontNew = true;
        }
        if (changed)
            triggerAsyncUpdate();

        // The pace: up to 60 pictures a second while something moves or the panel is being used (and never more than
        // half of the time spent drawing), about 15 when nothing has changed for a while. A touch wakes it at once.
        const uint32_t input = m_inputSeq.load();
        if (changed || input != seenInput)
            still = 0;
        else
            ++still;
        seenInput = input;
        const int spent = (int)(juce::Time::getMillisecondCounter() - t0);
        const int period = std::max(16, std::min(2 * spent, 100));
        if (period > spent)
            juce::Thread::sleep(period - spent);
        if (still > 20 && !threadShouldExit())
            wait(std::max(1, 66 - period));
    }
}
