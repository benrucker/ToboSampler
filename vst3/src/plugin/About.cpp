#include "About.h"
#include "Theme.h"
#include "engine/MediaDecode.h"

#include <cmath>

#ifndef TOBO_VERSION
#define TOBO_VERSION ""
#endif

namespace {

// Who made what: a block for each, as the sections of the dock have.
struct Part {
    const char *tag;
    juce::Colour colour;
    const char *title;
    const char *body;
    const char *link;       // as shown; "https://" before it is where it goes
};

const Part kParts[] = {
    {"THE ORIGINAL", theme::cyan, "TOBO SAMPLER by Tobokegao",
     "The sampler itself, made for REAPER. Its sound and its controls are here as the original has them.",
     "github.com/tobokegao/ToboSampler"},
    {"BEFORE IT", theme::peach, "OtoSampler by tempma1n", "What TOBO SAMPLER started from.", "github.com/tempma1n/OtoSampler"},
    {"THIS PORT", theme::pink, "Bebo Sampler, a VST3 for Ableton Live",
     "The plug-in around the sampler, its dark look and the VIDEO dock. Tobokegao and tempma1n did not make it, so "
     "please do not send them questions about it.",
     "github.com/benrucker/ToboSampler"},
};
const int kNumParts = (int)(sizeof(kParts) / sizeof(kParts[0]));

const char *const kFoot = "Free software under the GNU Affero General Public License v3.0, with no warranty. The filter models come "
                          "from Saike's JSFX. Built with ysfx, JUCE, FFmpeg and the VST3 SDK.";

const int kPad = 20;            // the card's edge to its content
const int kTagW = 104;          // the column of the blocks
const int kTextX = kPad + kTagW + 16;

juce::TextLayout wrapped(const juce::String &s, float size, bool bold, juce::Colour c, float width)
{
    juce::AttributedString a;
    a.setJustification(juce::Justification::topLeft);
    a.setWordWrap(juce::AttributedString::byWord);
    a.setLineSpacing(1.5f);
    a.append(s, theme::font(size, bold), c);
    juce::TextLayout t;
    t.createLayout(a, width);
    return t;
}

} // namespace

// ---------------------------------------------------------------- a line of text that goes somewhere (or the cross)

class AboutCard::Link : public juce::Component {
public:
    Link(const juce::String &text, juce::Colour c, std::function<void()> act) : m_text(text), m_colour(c), m_act(std::move(act))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus(false);
    }
    static juce::Font font() { return theme::font(12.5f); }
    int textWidth() const { return m_text.isEmpty() ? 20 : (int)std::ceil(juce::GlyphArrangement::getStringWidth(font(), m_text)) + 2; }

    void paint(juce::Graphics &g) override
    {
        const juce::Colour c = m_over ? m_colour.brighter(0.5f) : m_colour;
        g.setColour(c);
        if (m_text.isEmpty()) {
            // the cross
            const auto r = getLocalBounds().toFloat().withSizeKeepingCentre(9.0f, 9.0f);
            g.drawLine(r.getX(), r.getY(), r.getRight(), r.getBottom(), 1.6f);
            g.drawLine(r.getX(), r.getBottom(), r.getRight(), r.getY(), 1.6f);
            return;
        }
        g.setFont(font());
        g.drawText(m_text, getLocalBounds(), juce::Justification::centredLeft, false);
        if (m_over)
            g.fillRect(0.0f, (float)getHeight() - 2.0f, (float)getWidth() - 2.0f, 1.0f);
    }
    void mouseEnter(const juce::MouseEvent &) override { m_over = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { m_over = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mouseWasClicked() && contains(e.getPosition()) && m_act)
            m_act();
    }

private:
    juce::String m_text;
    juce::Colour m_colour;
    std::function<void()> m_act;
    bool m_over = false;
};

// ---------------------------------------------------------------- the card

AboutCard::AboutCard()
{
    setWantsKeyboardFocus(true);
    for (const Part &p : kParts) {
        const juce::String url = juce::String("https://") + p.link;
        m_links.add(new Link(p.link, p.colour, [url] { juce::URL(url).launchInDefaultBrowser(); }));
    }
    // (the licences came with the plugin: its own, and the list of what it is built with)
    m_links.add(new Link("Show the licences", theme::lilac, [] {
        juce::File(juce::String::fromUTF8(tobo::moduleDirectory().c_str())).getParentDirectory().getChildFile("Resources").getChildFile("LICENSE.txt").revealToUser();
    }));
    m_links.add(new Link({}, theme::dim, [this] { close(); }));
    for (Link *l : m_links)
        addAndMakeVisible(l);
}

AboutCard::~AboutCard() = default;

void AboutCard::setCardCentre(juce::Point<int> c)
{
    m_centre = c;
    layout();
}

void AboutCard::layout()
{
    const int h = walk(nullptr, {});
    m_card = juce::Rectangle<int>(kCardW, h).withCentre(m_centre);
    if (getWidth() > kCardW + 16 && getHeight() > h + 16)
        m_card = m_card.constrainedWithin(getLocalBounds().reduced(8));
    walk(nullptr, m_card.getPosition());
    repaint();
}

int AboutCard::walk(juce::Graphics *g, juce::Point<int> at)
{
    const int x0 = at.x, textW = kCardW - kTextX - kPad;
    int y = at.y + 16;

    // the head: a block as a section of the dock has, the name beside it, the cross at the right
    if (g) {
        theme::tag(*g, juce::Rectangle<float>((float)(x0 + kPad), (float)y, 62.0f, 20.0f), "ABOUT", theme::lilac);
        g->setFont(theme::font(11.5f, true));
        g->setColour(theme::text);
        const juce::String name("BEBO SAMPLER");
        const int nx = x0 + kPad + 62 + 12;
        g->drawText(name, nx, y, 200, 20, juce::Justification::centredLeft, false);
        g->setColour(theme::dim);
        g->drawText(TOBO_VERSION, nx + (int)std::ceil(juce::GlyphArrangement::getStringWidth(theme::font(11.5f, true), name)) + 8, y, 80, 20,
                    juce::Justification::centredLeft, false);
    } else {
        m_links[kNumParts + 1]->setBounds(x0 + kCardW - kPad - 20 + 4, y, 20, 20);
    }
    y += 20 + 13;
    if (g) {
        g->setColour(theme::line);
        g->fillRect(x0 + kPad, y, kCardW - 2 * kPad, 1);
    }
    y += 1 + 14;

    for (int i = 0; i < kNumParts; ++i) {
        const Part &p = kParts[i];
        if (g) {
            theme::tag(*g, juce::Rectangle<float>((float)(x0 + kPad), (float)y, (float)kTagW, 20.0f), p.tag, p.colour);
            g->setColour(theme::text);
            g->setFont(theme::font(13.5f, true));
            g->drawText(p.title, x0 + kTextX, y, textW, 20, juce::Justification::centredLeft, false);
        }
        y += 20 + 3;
        const juce::TextLayout body = wrapped(p.body, 12.5f, false, theme::dim, (float)textW);
        const int bh = (int)std::ceil(body.getHeight());
        if (g)
            body.draw(*g, juce::Rectangle<float>((float)(x0 + kTextX), (float)y, (float)textW, (float)bh));
        y += bh + 3;
        if (!g)
            m_links[i]->setBounds(x0 + kTextX, y, m_links[i]->textWidth(), 18);
        y += 18 + (i + 1 < kNumParts ? 14 : 15);
    }

    if (g) {
        g->setColour(theme::line);
        g->fillRect(x0 + kPad, y, kCardW - 2 * kPad, 1);
    }
    y += 1 + 12;
    const juce::TextLayout foot = wrapped(kFoot, 11.5f, false, theme::dim, (float)(kCardW - 2 * kPad));
    const int fh = (int)std::ceil(foot.getHeight());
    if (g)
        foot.draw(*g, juce::Rectangle<float>((float)(x0 + kPad), (float)y, (float)(kCardW - 2 * kPad), (float)fh));
    y += fh + 4;
    if (!g)
        m_links[kNumParts]->setBounds(x0 + kPad, y, m_links[kNumParts]->textWidth(), 18);
    y += 18 + 14;
    return y - at.y;
}

void AboutCard::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colour(0x9e08090b));          // the window behind it, dimmed
    const juce::Rectangle<float> r = m_card.toFloat();
    juce::DropShadow(juce::Colour(0x80000000), 24, {0, 6}).drawForRectangle(g, m_card);
    g.setColour(theme::panel);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(theme::line);
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    walk(&g, m_card.getPosition());
}

void AboutCard::open()
{
    layout();
    setVisible(true);
    toFront(false);
    grabKeyboardFocus();
}

void AboutCard::close()
{
    if (!isVisible())
        return;
    setVisible(false);
    if (onClose)
        onClose();
}

void AboutCard::mouseUp(const juce::MouseEvent &e)
{
    if (e.mouseWasClicked() && !m_card.contains(e.getPosition()))
        close();
}

bool AboutCard::keyPressed(const juce::KeyPress &key)
{
    if (key.getKeyCode() != juce::KeyPress::escapeKey)
        return false;
    close();
    return true;
}
