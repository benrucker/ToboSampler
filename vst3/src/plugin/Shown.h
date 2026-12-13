// Whether a component can be seen at this moment. A host may hide a plugin's window without closing it (Live does when
// another track is chosen), and JUCE goes on believing it is on the screen: what draws all the time asks here, and
// rests while nobody can see it.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

bool onScreen(juce::Component &c);
// (for the tests, which have no window: everything counts as seen)
void pretendOnScreen(bool on);
