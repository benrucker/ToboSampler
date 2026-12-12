// The colours of the window around the panel: a dark editing-timeline look, flat blocks in four colours on near-black.
// (tools/make_theme.py holds the same palette for the panel itself.)
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace theme {

const juce::Colour desk{0xff17181b};       // behind everything
const juce::Colour panel{0xff212226};      // a raised area
const juce::Colour well{0xff111214};       // a sunk area (the monitor, a track lane)
const juce::Colour line{0xff34363c};
const juce::Colour text{0xffd9dbe0};
const juce::Colour dim{0xff8b8f99};
const juce::Colour red{0xffe5484d};        // recording

// the four block colours
const juce::Colour cyan{0xffa3eff7};
const juce::Colour peach{0xffffd294};
const juce::Colour pink{0xfffcaecf};
const juce::Colour lilac{0xffbda6ff};
const juce::Colour accent = lilac;         // what is picked, what has the focus
const juce::Colour onBlock{0xff121316};    // the ink on a block

inline juce::Font font(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions("Segoe UI", size, bold ? juce::Font::bold : juce::Font::plain));
}

// A clip-like block with a name on it: what marks a section.
inline void tag(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &name, juce::Colour c)
{
    g.setColour(c);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(c.brighter(0.35f));
    g.fillRoundedRectangle(r.withHeight(3.0f), 1.5f);
    g.setColour(onBlock);
    g.setFont(font(11.5f, true));
    g.drawText(name, r.reduced(8.0f, 0.0f).translated(0.0f, 1.0f), juce::Justification::centredLeft, false);
}

class Look : public juce::LookAndFeel_V4 {
public:
    Look()
    {
        setColour(juce::ComboBox::backgroundColourId, well);
        setColour(juce::ComboBox::outlineColourId, line);
        setColour(juce::ComboBox::textColourId, text);
        setColour(juce::ComboBox::arrowColourId, dim);
        setColour(juce::ComboBox::focusedOutlineColourId, accent);
        setColour(juce::PopupMenu::backgroundColourId, panel);
        setColour(juce::PopupMenu::textColourId, text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour(juce::PopupMenu::highlightedTextColourId, onBlock);
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2c2e34));
        setColour(juce::TextButton::buttonOnColourId, accent);
        setColour(juce::TextButton::textColourOffId, text);
        setColour(juce::TextButton::textColourOnId, onBlock);
    }
    int getSliderThumbRadius(juce::Slider &) override { return 5; }
    void drawLinearSlider(juce::Graphics &g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider &s) override
    {
        const float a = s.isEnabled() ? 1.0f : 0.4f;
        const float cy = (float)y + (float)h * 0.5f;
        const juce::Rectangle<float> track((float)x - 4.0f, cy - 3.0f, (float)w + 8.0f, 6.0f);
        g.setColour(well);
        g.fillRoundedRectangle(track, 3.0f);
        g.setColour(line);
        g.drawRoundedRectangle(track, 3.0f, 1.0f);
        g.setColour(accent.withAlpha(a));
        g.fillRoundedRectangle(track.withRight(pos), 3.0f);
        g.setColour(text.withAlpha(a));
        g.fillRoundedRectangle(pos - 4.0f, cy - 8.0f, 8.0f, 16.0f, 2.0f);
    }
    juce::Font getComboBoxFont(juce::ComboBox &) override { return font(13.0f); }
    juce::Font getPopupMenuFont() override { return font(13.0f); }
    juce::Font getTextButtonFont(juce::TextButton &, int) override { return font(12.0f, true); }

    void drawButtonBackground(juce::Graphics &g, juce::Button &b, const juce::Colour &base, bool over, bool down) override
    {
        juce::Colour c = base;
        if (!b.isEnabled())
            c = c.withMultipliedAlpha(0.45f);
        else if (down)
            c = c.darker(0.15f);
        else if (over)
            c = c.brighter(0.12f);
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(c);
        g.fillRoundedRectangle(r, 3.0f);
    }
    void drawComboBox(juce::Graphics &g, int w, int h, bool, int, int, int, int, juce::ComboBox &box) override
    {
        const auto r = juce::Rectangle<float>(0.0f, 0.0f, (float)w, (float)h).reduced(0.5f);
        g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(box.findColour(box.hasKeyboardFocus(true) ? juce::ComboBox::focusedOutlineColourId : juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        juce::Path p;
        const float cx = (float)w - 13.0f, cy = (float)h * 0.5f;
        p.addTriangle(cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour(box.findColour(juce::ComboBox::arrowColourId).withAlpha(box.isEnabled() ? 1.0f : 0.4f));
        g.fillPath(p);
    }
};

} // namespace theme
