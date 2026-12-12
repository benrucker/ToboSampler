"""The panel as BEBO SAMPLER shows it: dark, with four block colours.

    make_theme.py <ToboSampler.jsfx> <gfx folder> <output folder>

Writes <output>/ToboSampler.jsfx and <output>/gfx/*.png. Only what the panel looks like is changed: the colours and a
few texts in the JSFX's drawing code (everything after its "// <<panel>>" marker) and its still pictures. The sound
code is copied as it is; the script stops if a line it expects to change is not there (the JSFX moved on: look at the
change, then at this).

The look: a dark desk and dark panels, light ink, the title tags as coloured blocks (an editing timeline's clips).
The screen keeps its own scheme (light on dark), so the code that draws on it gets its own names for "light" and
"dark" (C_VLT, C_VDK, ...) where the original used the panel's white and navy for both jobs.

The waveform is a track of that timeline: the sample lies on it as clips, cut where the S, L and R markers stand
(grey before Start, cyan from there, peach inside a loop that is on), each a dark block of its colour with a strip of
the full colour along its top and the waveform filled in. A ruler with a tick every 2 % runs above it, and a playing
voice is a line with a head on the ruler. The original drew all of this as a dot matrix; what is where, and what a
click does there, is the same.

Needs Pillow, numpy and scipy (the pictures).
"""
import re
import sys
from pathlib import Path

# ---- the colours ----
CYAN = 0xA3EFF7
PEACH = 0xFFD294
PINK = 0xFCAECF
LILAC = 0xBDA6FF

DESK = 0x17181B      # behind the panels
PANEL = 0x232428     # a panel's face
LINE = 0x3C3E45      # a panel's outline, a well's edge
WELL = 0x17181B      # graph wells, the name display
SCREEN = 0x0D0E10    # the waveform screen
INK = 0xDFE1E6
DARK = 0x121316      # the ink on a coloured block

# the tags: a block colour each, in turn along the panel
TAGS = {
    "RANGE": LILAC, "TUNE": PEACH, "LEVEL": PINK, "PLAY": LILAC, "UNISON": CYAN,
    "VELOCITY": LILAC, "NOTE": PEACH, "OPTIONS": PINK,
}
TAG_DEFAULT = CYAN           # (the engine tag: VOICE / TAPE / ...)
TAG_DEFAULT_DOWN = 0x7FCDD6

CONSTS = {
    # the panel
    "C_INK": INK, "C_FRAME": 0x555862, "C_PLATE": PANEL, "C_DESK": DESK, "C_PALE": 0x3D4049, "C_YEL": PEACH,
    "C_ONC": LILAC, "C_ONINK": DARK, "C_ORANGE": PINK, "C_TINT": WELL, "C_DIS": 0x5D616B,
    "C_DISFACE": 0x1F2024, "C_DISTX": 0x747882, "C_AZ": CYAN,
    "C_TAGBG": TAG_DEFAULT, "C_TAGINK": DARK, "C_INVBG": CYAN, "C_INVINK": DARK,
    "C_KEYW": 0xCDD0D6, "C_KEYB": 0x141518, "C_WELL": LINE,
    "C_FAINT": 0x33363D, "C_EDGE": LINE, "C_LAMPOFF": 0x4A4D55,
    # the screen
    "C_SCR": SCREEN, "C_SCRDOT": 0x3A3D45, "C_SCRINK": 0xC9CCD3, "C_SFLAG": 0xE6E8EC, "C_FLAGINK": DARK,
    "C_SCRAZ": CYAN, "C_SCRDIS": 0x6B6F79,
    "C_DKTRK": 0x34373E, "C_DKVAL": 0xC9CCD3, "C_DKAX": 0x7D818C,
    "C_TBPL": 0x060708, "C_TBDIM": 0x5B5F6A, "C_TBUSED": 0x2B4F56,
}
# names the original did not need (one colour did two jobs there)
NEW = {
    "C_VLT": 0xE2E4E9,       # on the screen: the light of a pill, a curve, a text
    "C_VDK": DARK,           # on the screen: the ink on a light pill
    "C_VPALE": CYAN,         # on the screen: a picked button, a note block
    "C_VTINT": 0xC3C7D0,     # on the screen: a light pill under the pointer
    "C_VFACE": 0x16171A,     # on the screen: a knob's face
    "C_VHOT": 0x3F7882,      # on the screen: a used cell under the pointer
    "C_LOOPF": 0xB8BCC4,     # the L / R flags with the loop off
    "C_TRK": 0x131417,       # the waveform's track (what shows where no clip lies)
    "C_RUL": 0x9A9EA8,       # the ruler's line from Start on (the clips carry the colour)
    "C_KNOB": 0x2E3037,      # a knob's face
    "C_SWOFF": 0x17181B,     # a switch that is off
    "C_HOV": 0x353841,       # a list's row under the pointer
    "C_SEL": LILAC, "C_SELINK": DARK,   # a list's picked row
    "C_POP": 0x2B2D33,       # a list, the options
    "C_OPEN": CYAN, "C_OPENDN": 0x7FCDD6, "C_OPENINK": DARK,   # Open Sample
    "C_TGDN": TAG_DEFAULT_DOWN,
}

# the code that draws on the screen: there the panel's white and navy mean light and dark
SCREEN_FUNCS = ["g_draw_ovtags", "g_draw_ovgraph", "g_draw_tblview", "g_draw_grview", "g_draw_arpview",
                "g_draw_patview", "g_draw_tblbtn"]
SCREEN_MAP = {"C_PLATE": "C_VLT", "C_INK": "C_VDK", "C_PALE": "C_VPALE", "C_TINT": "C_VTINT"}

SYNC = "ToboSampler_video_sync.lua"

# ---- the waveform: clips on a track, where the original has a dot matrix ----
CLIP_Y, CLIP_H = 43, 182     # a clip's top and height on the screen (its middle is the waveform's middle line, 134)
CLIP_TINT = 0.17             # how much of its colour a clip's body has (the rest is the screen's)
CLIP_TINT_OFF = 0.09         # ... the part before Start
WAVE_FULL = 76               # the waveform's height for a full-scale peak, each way
WAVE_MIX = 0.66              # how much of its colour the waveform has (the full colour is the strip's)
WAVE_MIX_OFF = 0.55          # ... before Start

GRID_OLD_A = "    g_colA(C_SCRDOT, 0.88); g_gd = max(1, floor(SL(2) + 0.5));"
GRID_OLD_B = ("    c = 0; loop(184, r = 0; loop(31, gfx_rect(floor(SX(G_WX + 15 + c * 6) - g_gd / 2 + 0.5), "
              "floor(SY(G_WY + 44 + r * 6) - g_gd / 2 + 0.5), g_gd, g_gd, 1); r += 1); c += 1);")
# the empty track and the ruler's line; then the ruler's ticks (every 2 %, a longer one every 10 %)
GRID_NEW_A = ("    g_col(C_TRK); g_fillrr(SX(G_WX + 11), SY(G_WY + %d), SL(1106), SL(%d), SL(4));"
              " g_col(C_SCRDOT); gfx_rect(SX(G_WX + 14), SY(G_WY + 27), SL(1100), SL(2), 1);" % (CLIP_Y, CLIP_H))
GRID_NEW_B = ("    c = 0; loop(51, gfx_rect(floor(SX(G_WX + 15 + c * 21.96) - SL(0.5) + 0.5), floor(SY(G_WY + 29) + 0.5), "
              "max(1, floor(SL(1) + 0.5)), floor(SL(c % 5 == 0 ? 6 : 3) + 0.5), 1); c += 1);")

DOTS_OLD = """    amp = 15 - 2;
    c = 0; loop(184,
      r0 = clamp(floor(15 - G_PK[c * 2 + 1] * amp + 0.5), 0, 15); r1 = clamp(floor(15 - G_PK[c * 2] * amp + 0.5), 15, 30);
      g_col(c < sc_ ? C_SCRDIS : (slider8 > 0.5 && c >= lc0 && c < lc1) ? C_YEL : C_SCRAZ);
      x = G_WX + 15 + c * 6;
      r = r0; loop(r1 - r0 + 1, gfx_circle(SX(x), SY(G_WY + 44 + r * 6), SL(1.9) - 0.5, 1, 1); r += 1);
      c += 1;
    );"""
# four clips: up to the first marker, between the markers, from the last one (a marker stands in a gap of 7).
# A clip's colour is what the dots' was there. Its waveform: a pixel column at a time, between two peaks a straight line.
CLIPS_NEW = """    g_flags();
    k = 0; loop(4,
      xa = k == 0 ? G_WX + 11 : G_WX + G_FL[(k - 1) * 3 + 1] + 3.5; xb = k == 3 ? G_WX + 1117 : G_WX + G_FL[k * 3 + 1] - 3.5;
      xb - xa >= 3 ? (
        wm = g_wnorm((xa + xb) / 2 - G_WX);
        col = wm < nS ? C_SCRDIS : (slider8 > 0.5 && wm >= nL && wm < nE) ? C_YEL : C_SCRAZ;
        g_mix(C_SCR, col, wm < nS ? @OFF@ : @TINT@); g_fillrr(SX(xa), SY(G_WY + @Y@), SL(xb - xa), SL(@H@), SL(4));
        wm < nS ? g_mix(C_SCR, col, 0.5) : g_col(col); g_fillrr(SX(xa), SY(G_WY + @Y@), SL(xb - xa), SL(10), SL(4));
        g_mix(C_SCR, col, wm < nS ? @OFF@ : @TINT@);
        gfx_rect(floor(SX(xa) + 0.5), floor(SY(G_WY + @Y@ + 3) + 0.5), floor(SX(xb) + 0.5) - floor(SX(xa) + 0.5), floor(SL(8) + 0.5), 1);
        g_mix(C_SCR, col, wm < nS ? @WOFF@ : @WMIX@);
        wpx = ceil(SX(xa + 1)); wn = floor(SX(xb - 1)) - wpx;
        loop(wn,
          wt = clamp(((wpx + 0.5 - g_ox) / g_sc - G_WX - 15) / 6, 0, 182.999); c = floor(wt); wt -= c;
          whi = G_PK[c * 2 + 1] * (1 - wt) + G_PK[c * 2 + 3] * wt; wlo = G_PK[c * 2] * (1 - wt) + G_PK[c * 2 + 2] * wt;
          wya = floor(SY(G_WY + 134 - max(0.6, min(84, whi * @FULL@))) + 0.5); wyb = floor(SY(G_WY + 134 + max(0.6, min(84, -wlo * @FULL@))) + 0.5);
          gfx_rect(wpx, wya, 1, max(1, wyb - wya), 1);
          wpx += 1);
      );
      k += 1);"""
for _k, _v in [("@OFF@", "%g" % CLIP_TINT_OFF), ("@TINT@", "%g" % CLIP_TINT), ("@Y@", str(CLIP_Y)), ("@H@", str(CLIP_H)),
               ("@FULL@", str(WAVE_FULL)), ("@WMIX@", "%g" % WAVE_MIX), ("@WOFF@", "%g" % WAVE_MIX_OFF)]:
    CLIPS_NEW = CLIPS_NEW.replace(_k, _v)

# (function, old, new, how many times): one line's change each
EDITS = [
    # a knob on the screen
    ("g_draw_knob", "(off ? C_DKAX : C_PLATE)", "(off ? C_DKAX : C_VLT)", 1),
    ("g_draw_knob", "g_col(dk ? C_INK : off ? C_DISFACE : C_PLATE)", "g_col(dk ? C_VFACE : off ? C_DISFACE : C_KNOB)", 1),
    # a switch (on the screen: a light switch, a dark thumb)
    ("g_draw_switch", "g_col(off ? C_DKAX : dk ? C_PLATE : C_FRAME)", "g_col(off ? C_DKAX : dk ? C_VLT : C_FRAME)", 1),
    ("g_draw_switch", "dk ? g_col(off ? C_DKAX : C_PLATE) : g_mix(C_PLATE, C_ONC, t)",
     "dk ? g_col(off ? C_DKAX : C_VLT) : g_mix(C_SWOFF, C_ONC, t)", 1),
    ("g_draw_switch", "dk ? g_col(off ? C_DKTRK : C_INK) : g_mix(C_INK, C_ONINK, t)",
     "dk ? g_col(off ? C_DKTRK : C_VDK) : g_mix(C_INK, C_ONINK, t)", 1),
    ("g_draw_switch", "g_col(off ? C_DKAX : dk ? C_PLATE : C_INK)", "g_col(off ? C_DKAX : dk ? C_VLT : C_INK)", 1),
    ("g_draw_popover", "g_mix(C_PLATE, C_ONC, t)", "g_mix(C_SWOFF, C_ONC, t)", 1),
    ("g_draw_popover", "g_col(t ? C_ONC : C_PLATE)", "g_col(t ? C_ONC : C_SWOFF)", 1),
    # a menu's box (on the screen: light, dark ink)
    ("g_draw_menus", "off ? C_DKAX : dk ? C_PLATE : C_FRAME", "off ? C_DKAX : dk ? C_VLT : C_FRAME", 1),
    ("g_draw_menus", "dk ? (hot ? C_PALE : C_PLATE) : (hot ? C_TINT : C_PLATE)",
     "dk ? (hot ? C_VPALE : C_VLT) : (hot ? C_HOV : C_PLATE)", 1),
    ("g_draw_menus", "g_col(off ? C_DKTRK : C_INK)", "g_col(off ? C_DKTRK : dk ? C_VDK : C_INK)", 2),
    # the lists and the options
    ("g_draw_emenu", "C_PLATE, C_FRAME);", "C_POP, C_FRAME);", 1),
    ("g_draw_emenu", "g_col(C_INK); g_fillrr", "g_col(C_SEL); g_fillrr", 1),
    ("g_draw_emenu", "g_col(C_TINT); g_fillrr", "g_col(C_HOV); g_fillrr", 1),
    ("g_draw_emenu", "C_INVINK", "C_SELINK", 1),
    ("g_draw_mlist", "C_PLATE, C_FRAME);", "C_POP, C_FRAME);", 1),
    ("g_draw_mlist", "g_col(C_INK); g_fillrr", "g_col(C_SEL); g_fillrr", 1),
    ("g_draw_mlist", "g_col(C_TINT); g_fillrr", "g_col(C_HOV); g_fillrr", 1),
    ("g_draw_mlist", "C_INVINK", "C_SELINK", 1),
    ("g_draw_popover", "G_POPH - 1.5, C_PLATE, C_FRAME);", "G_POPH - 1.5, C_POP, C_FRAME);", 1),
    # Open Sample: the one filled button
    ("g_draw_buttons", "g_press == 300 ? C_SCRDOT : C_INVBG, g_press == 300 ? C_SCRDOT : C_INVBG",
     "g_press == 300 ? C_OPENDN : C_OPEN, g_press == 300 ? C_OPENDN : C_OPEN", 1),
    ("g_draw_buttons", 'g_col(C_INVINK); g_font(11.5, 0); g_text("Open Sample"',
     'g_col(C_OPENINK); g_font(11.5, 0); g_text("Open Sample"', 1),
    # (AUTO ROOT's "no" flash: its face is the well's colour, the dark ink would not show)
    ("g_draw_buttons", "g_col(flash ? C_ONINK : C_INK)", "g_col(flash && g_flash_ok ? C_ONINK : C_INK)", 1),
    # the tags: blocks, a colour each
    ("g_tag", "g_col(C_TAGBG); g_fillrr(SX(x), SY(y), SL(w), SL(20), SL(8));",
     "g_col(g_tagc(str)); g_fillrr(SX(x), SY(y), SL(w), SL(20), SL(4));", 1),
    ("g_ttag", "g_col(C_TAGBG); g_fillrr(SX(x), SY(y), SL(w), SL(20), SL(8));",
     "g_col(g_tagc(str)); g_fillrr(SX(x), SY(y), SL(w), SL(20), SL(4));", 1),
    ("g_draw_etag", "g_col(g_press == 619 ? C_SCRDOT : C_TAGBG); g_fillrr(SX(G_ETX), SY(G_ETY), SL(w), SL(20), SL(8));",
     "g_col(g_press == 619 ? C_TGDN : C_TAGBG); g_fillrr(SX(G_ETX), SY(G_ETY), SL(w), SL(20), SL(4));", 1),
    # a tag that is a switch: dark ink on its colour
    ("g_ptag", "g_col(on ? C_INK : C_DIS)", "g_col(on ? C_ONINK : C_DIS)", 1),
    ("g_ptag", "g_col(C_INK); g_font(12, 0); g_text(str, x + 12", "g_col(on ? C_ONINK : C_INK); g_font(12, 0); g_text(str, x + 12", 1),
    ("g_ptag", "SL(20), SL(8), SL(1.5), C_FRAME", "SL(20), SL(4), SL(1.5), C_FRAME", 1),
    # the waveform's L / R flags, the table's cells under the pointer
    ("g_wave_still", "0xb4c1cc", "C_LOOPF", 1),
    # the waveform: a track with a ruler, the sample as clips on it (see CLIPS_NEW)
    ("g_wave_still", "function g_wave_still() local(dest0, ",
     "function g_wave_still() local(xa, xb, wm, wt, whi, wlo, wpx, wya, wyb, wn, dest0, ", 1),
    ("g_wave_still", GRID_OLD_A, GRID_NEW_A, 1),
    ("g_wave_still", GRID_OLD_B, GRID_NEW_B, 1),
    ("g_wave_still", DOTS_OLD, CLIPS_NEW, 1),
    ("g_wave_still", "g_col(C_SCRAZ); x1 > xS ? gfx_rect(SX(xS), SY(by - 1), SL(x1 - xS), SL(2), 1);",
     "g_col(C_RUL); x1 > xS ? gfx_rect(SX(xS), SY(by - 1), SL(x1 - xS), SL(2), 1);", 1),
    # (the gap a marker stands in is between two clips now: nothing to clear)
    ("g_wave_still", "    g_col(C_SCR); i = 0; loop(3, f = G_WX + G_FL[i * 3 + 1]; gfx_rect(SX(f - 3.5), SY(by + 7), SL(7), "
     "SL(lineB - by - 7), 1); i += 1);\n", "", 1),
    # a playing voice: a line with a head on the ruler (the original: a dot on the middle line)
    ("g_draw_playheads", "        gfx_circle(SX(x), SY(cy), SL(4.5), 1, 1);",
     "        g_fillrr(SX(x - 4.5), SY(by - 3), SL(9), SL(7), SL(2));"
     " gfx_triangle(SX(x - 4.5), SY(by + 3.5), SX(x + 4.5), SY(by + 3.5), SX(x), SY(by + 9));", 1),
    ("g_draw_playheads", "        g_col(C_SCR); g_ring(SX(x), SY(cy), SL(4.5), SL(1.5));\n", "", 1),
    ("g_draw_tblview", "0x3f7aa8", "C_VHOT", 6),
    # REAPER's helper script is not there: the plug-in opens the file itself
    ("g_wave_texts", 'g_ohint ? "Open Sample needs the action %s running; or drop a file here"' % SYNC,
     'g_ohint ? "Drop a file here"', 1),
    ("g_wave_texts", 'g_ohint ? "Open Sample needs the action %s running.  Or drop a file here."' % SYNC,
     'g_ohint ? "Drop an audio or video file here"', 1),
    ("g_tip_text", "\\nNeeds the action %s running; or drop a file onto the plug-in" % SYNC,
     "\\nOr drop a file onto the plug-in", 1),
    ("g_tip_text", "get a video track of their own\\nNeeds the action %s running" % SYNC,
     "get a picture of their own in the VIDEO dock", 1),
    ("g_tip_text", "cropped to fill)\\nNeeds the action %s running" % SYNC, "cropped to fill)", 1),
]

# outside any function (the window's own fill while the pictures are missing)
PLAIN_EDITS = [
    ("gfx_set(0.894, 0.914, 0.937, 1)", "gfx_set(%.3f, %.3f, %.3f, 1)" % ((DESK >> 16) / 255, ((DESK >> 8) & 255) / 255, (DESK & 255) / 255), 1),
    ("gfx_set(0.05, 0.13, 0.2, 1)", "gfx_set(0.87, 0.88, 0.9, 1)", 1),
    ('gfx_drawstr("TOBO SAMPLER: the pictures are missing.");', 'gfx_drawstr("BEBO SAMPLER: the pictures are missing.");', 1),
    ('gfx_drawstr("Put the \\"gfx\\" folder next to ToboSampler.jsfx (install the whole ToboSampler folder).");',
     'gfx_drawstr("Install the plug-in again (its Resources/gfx folder is not there).");', 1),
]


def fail(msg):
    sys.exit("make_theme.py: " + msg)


def func_span(lines, name):
    """The lines of function <name>: from its line to the line before the next function's."""
    start = None
    for i, l in enumerate(lines):
        if l.startswith("function " + name + "("):
            start = i
            break
    if start is None:
        fail("function %s is not in the JSFX" % name)
    end = start + 1
    while end < len(lines) and not lines[end].startswith("function ") and not lines[end].startswith("@"):
        end += 1
    return start, end


def theme_jsfx(text):
    marker = text.find("// <<panel>>")
    if marker < 0:
        fail("the // <<panel>> marker is not in the JSFX")
    head, panel = text[:marker], text[marker:]
    lines = panel.split("\n")

    # the screen's code first (before the constants' line gets its new names)
    for fn in SCREEN_FUNCS:
        a, b = func_span(lines, fn)
        for i in range(a, b):
            lines[i] = re.sub(r"\bC_(PLATE|INK|PALE|TINT)\b", lambda m: SCREEN_MAP["C_" + m.group(1)], lines[i])

    for fn, old, new, count in EDITS:
        a, b = func_span(lines, fn)
        body = "\n".join(lines[a:b])
        if body.count(old) != count:
            fail("%s: expected %d of [%s], found %d" % (fn, count, old, body.count(old)))
        lines[a:b] = body.replace(old, new).split("\n")

    panel = "\n".join(lines)
    for old, new, count in PLAIN_EDITS:
        if panel.count(old) != count:
            fail("expected %d of [%s], found %d" % (count, old, panel.count(old)))
        panel = panel.replace(old, new)

    for name, val in CONSTS.items():
        pat = re.compile(r"\b" + name + r" = 0x[0-9a-fA-F]{6};")
        if len(pat.findall(panel)) != 1:
            fail("expected one definition of %s, found %d" % (name, len(pat.findall(panel))))
        panel = pat.sub("%s = 0x%06x;" % (name, val), panel)

    # the new names and the tags' colours: beside the original's colours
    anchor = "G_FS = 1.09;"
    if panel.count(anchor) != 1:
        fail("the colours' block (G_FS = 1.09;) is not where it was")
    extra = " ".join("%s = 0x%06x;" % kv for kv in NEW.items())
    chain = "".join('!strcmp(str, "%s") ? 0x%06x : ' % kv for kv in TAGS.items())
    extra += "\nfunction g_tagc(str) ( " + chain + "C_TAGBG; );"
    panel = panel.replace(anchor, extra + "\n" + anchor)

    left = re.findall(r"0x(?:3f7aa8|b4c1cc)|" + re.escape(SYNC), panel)
    if left:
        fail("left as it was: %s" % left)
    return head + panel


# ---- the pictures ----
def rgb(h):
    return ((h >> 16) & 255, (h >> 8) & 255, h & 255)


def font(px, names):
    from PIL import ImageFont
    for n in names:
        for folder in ("C:/Windows/Fonts/", "/Library/Fonts/", "/System/Library/Fonts/Supplemental/", "/usr/share/fonts/truetype/dejavu/", ""):
            try:
                return ImageFont.truetype(folder + n, int(round(px)))
            except OSError:
                pass
    return ImageFont.load_default(int(round(px)))


LOGO_ZOOM = 1.2     # the drawing below is laid out in a 150 x 44 box; this fits it to the room above the name


def corner_box(d, box, radii, fill):
    """A rectangle with its own radius at each corner (top left, top right, bottom right, bottom left)."""
    import math
    x0, y0, x1, y1 = box
    pts = []
    for (cx, cy, a0), r in zip([(x0, y0, 180), (x1, y0, 270), (x1, y1, 0), (x0, y1, 90)], radii):
        if r <= 0:
            pts.append((cx, cy))
            continue
        ox = cx + r if cx == x0 else cx - r
        oy = cy + r if cy == y0 else cy - r
        for i in range(25):
            a = math.radians(a0 + 90.0 * i / 24)
            pts.append((ox + r * math.cos(a), oy + r * math.sin(a)))
    d.polygon(pts, fill=fill)


def draw_logo(s):
    """BEBO as four clips on a timeline, one in each block colour, over SAMPLER.

    Each letter is a solid block. What makes it a letter is cut out of it: two cuts run across the word at
    the same two heights, through B, E and B, and the O holds one upright cut that spans from the first to
    the second (the playhead). Returns an RGBA picture at s pixels a unit (LOGO_ZOOM x 150 x 44 units)."""
    from PIL import Image, ImageDraw
    k = 4                       # drawn four times as large, then made small
    u = s * k * LOGO_ZOOM
    W, H = int(round(150 * u)), int(round(44 * u))
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    hgt, cut, gap = 26.0, 3.0, 3.0          # a letter's height, a cut's thickness, between two letters
    bar = 6.0                               # the block above the first cut and below the second
    stem = 6.6                              # the block left of the cuts
    wB, wE, wO = 23.0, 19.0, 24.0
    total = wB * 2 + wE + wO + gap * 3
    left, top = (150 - total) / 2.0, 2.0

    def box(d, x0, y0, x1, y1, radii=(0, 0, 0, 0), fill=255):
        corner_box(d, (x0 * u, y0 * u, x1 * u, y1 * u), [r * u for r in radii], fill)

    def cuts(d, x0, x1a, x1b):
        box(d, x0, top + bar, x1a, top + bar + cut, fill=0)
        box(d, x0, top + hgt - bar - cut, x1b, top + hgt - bar, fill=0)

    def B(d, x):
        half = hgt / 2.0
        box(d, x, top, x + wB - 2.0, top + half + 0.01, (1.6, 6.5, 2.6, 0))    # the upper bowl, the narrower
        box(d, x, top + half, x + wB, top + hgt, (0, 2.6, 6.5, 1.6))
        cuts(d, x + stem, x + wB - 2.0 - 6.4, x + wB - 6.4)

    def E(d, x):
        box(d, x, top, x + wE, top + hgt, (1.6, 1.6, 1.6, 1.6))
        cuts(d, x + stem, x + wE + 1, x + wE + 1)
        box(d, x + wE - 3.0, top + bar, x + wE + 1, top + hgt - bar, fill=0)    # the middle arm, the shorter

    def O(d, x):
        box(d, x, top, x + wO, top + hgt, (10.0, 10.0, 10.0, 10.0))
        box(d, x + wO / 2 - cut / 2, top + bar, x + wO / 2 + cut / 2, top + hgt - bar, fill=0)

    x = left
    for col, w, letter in [(CYAN, wB, B), (PEACH, wE, E), (PINK, wB, B), (LILAC, wO, O)]:
        m = Image.new("L", (W, H), 0)
        letter(ImageDraw.Draw(m), x)
        im.paste(Image.new("RGBA", (W, H), rgb(col) + (255,)), (0, 0), m)
        x += w + gap

    # SAMPLER: in the middle of a track line
    d = ImageDraw.Draw(im)
    f2 = font(8.6 * u, ["bahnschrift.ttf", "seguisb.ttf", "arialbd.ttf", "Arial Bold.ttf", "DejaVuSans-Bold.ttf"])
    try:
        f2.set_variation_by_axes([600, 100])        # Bahnschrift: semibold, full width
    except (OSError, AttributeError, ValueError):
        pass
    sub = "SAMPLER"
    sw = [d.textlength(c, font=f2) for c in sub]
    sb = d.textbbox((0, 0), sub, font=f2)
    track = 3.4 * u
    tw = sum(sw) + track * (len(sub) - 1)
    tx = (W - tw) / 2.0
    ty = (top + hgt + 5.6) * u - sb[1]
    cy = ty + (sb[1] + sb[3]) / 2.0
    th, rg = 0.9 * u, 4.2 * u
    d.rectangle([left * u, cy - th / 2, tx - rg, cy + th / 2], fill=rgb(0x4A4D56) + (255,))
    d.rectangle([tx + tw + rg, cy - th / 2, (left + total) * u, cy + th / 2], fill=rgb(0x4A4D56) + (255,))
    for c, cw in zip(sub, sw):
        d.text((tx, ty), c, font=f2, fill=rgb(0x9FA3AE) + (255,))
        tx += cw + track
    return im.resize((int(round(W / k)), int(round(H / k))), Image.LANCZOS)


def draw_mark(size):
    """The mark on the VOICE plate (where the original shows its own): four blocks on two tracks."""
    from PIL import Image, ImageDraw
    w, h = size
    k = 4
    im = Image.new("RGBA", (w * k, h * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    u = w * k / 126.0
    r = 3 * u
    for x0, y0, bw, col in [(8, 16, 58, LILAC), (70, 16, 34, CYAN), (22, 40, 30, PEACH), (56, 40, 62, PINK)]:
        d.rounded_rectangle([x0 * u, y0 * u, (x0 + bw) * u - 1, (y0 + 20) * u - 1], r, fill=rgb(col) + (235,))
    return im.resize((w, h), Image.LANCZOS)


def theme_plate(path, out):
    import numpy as np
    from PIL import Image
    from scipy import ndimage as ndi

    im = Image.open(path)
    if im.mode != "RGB":      # (the original's mark: ours in its place, the same size)
        draw_mark(im.size).save(out, optimize=True)
        return
    a = np.asarray(im).astype(np.float32)
    h, w = a.shape[:2]
    s = w / 1152.0            # pixels a unit

    W = np.array([255, 255, 255], np.float32)
    N = np.array(rgb(0x0D2233), np.float32)
    D = np.array(rgb(0xE4E9EF), np.float32)
    T = np.array(rgb(0xE3F0F8), np.float32)
    E = np.array(rgb(0x8DB0C7), np.float32)

    def near(c, tol):
        return np.abs(a - c).max(axis=2) <= tol

    navy = near(N, 40)
    lab, n = ndi.label(navy)
    sizes = ndi.sum(navy, lab, range(1, n + 1))
    boxes = ndi.find_objects(lab)
    screen = np.zeros((h, w), bool)
    erase = np.zeros((h, w), bool)
    for i in range(n):
        ys, xs = boxes[i]
        bh, bw = (ys.stop - ys.start) / s, (xs.stop - xs.start) / s
        if sizes[i] > 0.15 * h * w:
            screen |= lab == i + 1
        elif 17 <= bh <= 23 and 30 <= bw <= 120 and sizes[i] > 0.55 * (ys.stop - ys.start) * (xs.stop - xs.start):
            # a title tag: the panel draws its own over it
            p = int(np.ceil(2 * s))
            erase[max(0, ys.start - p):ys.stop + p, max(0, xs.start - p):xs.stop + p] = True
    def grown(mask, px):
        return ndi.maximum_filter(mask.view(np.uint8), size=2 * px + 1).astype(bool)

    screen_zone = grown(screen, int(np.ceil(1.5 * s)) + 1)

    # the original's logo: off the plate (ours goes where it was)
    yel = near(np.array(rgb(0xFFCC00), np.float32), 30)
    ly, lx = np.where(yel)
    logo_at = None
    if len(ly):
        p = int(np.ceil(26 * s))
        y0, y1, x0, x1 = max(0, ly.min() - p), min(h, ly.max() + p), max(0, lx.min() - p), min(w, lx.max() + p)
        sub = ~near(W, 6)[y0:y1, x0:x1]
        sl, _ = ndi.label(sub)
        keep = np.unique(sl[yel[y0:y1, x0:x1]])
        body = ndi.binary_fill_holes(np.isin(sl, keep[keep > 0]))
        by, bx = np.where(body)
        logo_at = ((x0 + bx.min() + x0 + bx.max() + 1) / 2.0, (y0 + by.min() + y0 + by.max() + 1) / 2.0)
        erase[y0:y1, x0:x1] |= grown(body, int(np.ceil(1.5 * s)) + 1)

    # where navy is a text on a well (NO SAMPLE)
    tint = near(T, 3)
    desk = near(D, 3)
    k = int(np.ceil(2 * s))
    text_zone = grown(tint, k) & ~grown(desk, k)

    Wn = np.array(rgb(PANEL), np.float32)
    Dn = np.array(rgb(DESK), np.float32)
    Tn = np.array(rgb(WELL), np.float32)
    En = np.array(rgb(LINE), np.float32)

    ntarget = np.empty((h, w, 3), np.float32)
    ntarget[:] = np.array(rgb(LINE), np.float32)
    ntarget[text_zone] = np.array(rgb(INK), np.float32)
    ntarget[screen_zone] = np.array(rgb(SCREEN), np.float32)

    # each pixel as a mix of two of the picture's colours; the same mix of the new ones
    pairs = [(N, W, None, Wn, "nw"), (N, D, None, Dn, "nd"), (N, T, None, Tn, "nt"), (E, T, En, Tn, ""),
             (E, W, En, Wn, ""), (W, D, Wn, Dn, ""), (W, T, Wn, Tn, ""), (E, D, En, Dn, "")]
    best = np.full((h, w), 1e9, np.float32)
    res = np.zeros((h, w, 3), np.float32)
    for A, B, An, Bn, kind in pairs:
        d = B - A
        t = np.clip(((a - A) * d).sum(axis=2) / (d * d).sum(), 0, 1)
        err = np.abs(a - (A + t[..., None] * d)).sum(axis=2)
        if kind == "nd":
            err = np.where(text_zone, err + 1e6, err)
        if kind == "nt":
            err = np.where(text_zone, err, err + 1e6)
        src = ntarget if An is None else An
        col = src + t[..., None] * (Bn - src)
        m = err < best
        best[m] = err[m]
        res[m] = col[m]

    res[erase] = Wn
    outim = Image.fromarray(np.clip(res + 0.5, 0, 255).astype(np.uint8), "RGB")
    if logo_at:
        logo = draw_logo(s)
        outim.paste(logo, (int(round(logo_at[0] - logo.width / 2.0)), int(round(logo_at[1] - logo.height / 2.0))), logo)
    outim.save(out)


def main():
    if len(sys.argv) != 4:
        fail("usage: make_theme.py <ToboSampler.jsfx> <gfx folder> <output folder>")
    src_jsfx, src_gfx, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    (out / "gfx").mkdir(parents=True, exist_ok=True)
    text = src_jsfx.read_bytes().decode("utf-8")
    (out / "ToboSampler.jsfx").write_bytes(theme_jsfx(text).encode("utf-8"))
    jobs = [(str(p), str(out / "gfx" / p.name)) for p in sorted(src_gfx.glob("*.png"))]
    if not jobs:
        fail("no pictures in %s" % src_gfx)
    import os
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(max_workers=min(6, os.cpu_count() or 1)) as pool:
        for f in [pool.submit(theme_plate, a, b) for a, b in jobs]:
            f.result()


if __name__ == "__main__":
    main()
