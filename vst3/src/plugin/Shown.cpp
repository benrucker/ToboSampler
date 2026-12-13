#include "Shown.h"

#if JUCE_WINDOWS
#   ifndef NOMINMAX
#       define NOMINMAX
#   endif
#   ifndef WIN32_LEAN_AND_MEAN
#       define WIN32_LEAN_AND_MEAN
#   endif
#   include <windows.h>
#endif

static bool g_pretend = false;

void pretendOnScreen(bool on)
{
    g_pretend = on;
}

bool onScreen(juce::Component &c)
{
    if (g_pretend)
        return true;
    if (!c.isShowing())
        return false;
#if JUCE_WINDOWS
    if (juce::ComponentPeer *peer = c.getPeer()) {
        // (false as well when a window this one is inside of is hidden)
        if (HWND h = (HWND)peer->getNativeHandle())
            return IsWindowVisible(h) != 0 && !IsIconic(GetAncestor(h, GA_ROOT));
    }
#endif
    return true;
}
