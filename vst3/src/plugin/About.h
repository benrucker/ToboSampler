// The About card: whose work the sampler is. It lies over the whole window (a click beside the card closes it, and so
// does Esc) and is opened by a click on the logo.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class AboutCard : public juce::Component {
public:
    AboutCard();
    ~AboutCard() override;

    static constexpr int kCardW = 480;

    // Where the card's middle is, in this component's own measure.
    void setCardCentre(juce::Point<int> c);

    void open();
    void close();
    std::function<void()> onClose;

    void paint(juce::Graphics &g) override;
    void resized() override { layout(); }
    void mouseUp(const juce::MouseEvent &e) override;
    bool keyPressed(const juce::KeyPress &key) override;

private:
    class Link;

    // The card's content from its top left corner on: drawn (g), or only measured and its links put in place.
    // Returns the card's height.
    int walk(juce::Graphics *g, juce::Point<int> at);
    void layout();

    juce::OwnedArray<Link> m_links;      // one for each part, then the licences, then the cross that closes
    juce::Point<int> m_centre;
    juce::Rectangle<int> m_card;
};
