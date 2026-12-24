// The sample view, checked with no host and no window: the pointer is moved as a hand would move it, and what the
// view and the markers do is compared with what they should do.
//   tobo_viewtest <jsfx> [folder for the test's sound files]
// It writes a minute of a beat (a kick on every second, a snare half a second after it) and a short mono file, loads
// them, and checks: a drag down / up zooms about the place under the pointer, a drag sideways moves along the sample,
// a click alone changes nothing, a double click sets START, the flags and the lines of S / L / R are dragged, a flag
// whose marker is off the screen brings it in, the view follows a marker held at the screen's end, the strip under
// the track moves the view, the wheel zooms and moves, START can be put on the snare's first frame (and the note
// then begins with it), the loop keeps 64 frames, a new sample shows whole again, and a frame of a drag costs about
// what a frame at rest does. Then the slices (the SLICE tab left of the view): the two tabs, a double click puts a
// marker, a flag or a line moves it (never past its neighbours), a double click on a flag removes it, the keys from
// C4 up play the slices in their order and stop at the next marker, the other keys play nothing, PITCH (not the key,
// not ROOT KEY) sets the pitch, also of a slice that sounds; the state keeps the markers and a new file clears them.
// Exit code 0 when all of it holds.
#include "engine/Engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

using namespace tobo;
using Clock = std::chrono::steady_clock;

static const double SR = 48000;
static const int BLOCK = 512;
static const int W = 1152, H = 636;      // the panel at 100 %: a unit of the panel is a pixel
// the view on the panel (as in the JSFX: G_WX + G_VX, G_VW; the flags' row, the track, the strip under it)
static const double VX = 48, VW = 1077;
static const int FLAG_Y = 28, TRACK_Y = 150, STRIP_Y = 236;
// the two tabs left of the view (G_WX + G_STABX + half of G_STABW; the middle of RANGE, of SLICE)
static const int TAB_X = 27, TAB_RANGE_Y = 70, TAB_SLICE_Y = 178;

static int g_fail = 0, g_checks = 0;
static void check(bool ok, const char *fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    ++g_checks;
    if (!ok) ++g_fail;
    printf("  %s  %s\n", ok ? "ok  " : "FAIL", buf);
}

static void writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, bool stereo)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return;
    const uint16_t ch = stereo ? 2 : 1;
    uint32_t n = (uint32_t)l.size(), bytes = n * 2 * ch, u32;
    uint16_t u16;
    fwrite("RIFF", 1, 4, f); u32 = 36 + bytes; fwrite(&u32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    u32 = 16; fwrite(&u32, 4, 1, f); u16 = 1; fwrite(&u16, 2, 1, f); fwrite(&ch, 2, 1, f);
    u32 = (uint32_t)SR; fwrite(&u32, 4, 1, f); u32 = (uint32_t)SR * 2 * ch; fwrite(&u32, 4, 1, f);
    u16 = (uint16_t)(2 * ch); fwrite(&u16, 2, 1, f); u16 = 16; fwrite(&u16, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    std::vector<int16_t> s((size_t)n * ch);
    for (uint32_t i = 0; i < n; ++i) {
        s[(size_t)i * ch] = (int16_t)std::lrint(std::fmax(-1.f, std::fmin(1.f, l[i])) * 32767);
        if (stereo) s[(size_t)i * 2 + 1] = (int16_t)std::lrint(std::fmax(-1.f, std::fmin(1.f, r[i])) * 32767);
    }
    fwrite(s.data(), 2, s.size(), f);
    fclose(f);
}

static const char *noDrop(void *, int32_t) { return nullptr; }

struct Rig {
    Engine &e;
    std::vector<float> l, r;
    std::vector<uint32_t> px;
    double t = 0;
    int mx = -100, my = -100, mb = 0;
    uint32_t mods = 0;
    double wheel = 0, hwheel = 0;      // (a notch of the wheel is 60 / 256 here)

    explicit Rig(Engine &eng) : e(eng), l(BLOCK), r(BLOCK), px((size_t)W * H, 0) {}

    double block()
    {
        TimeInfo ti; ti.playing = false; ti.timeSeconds = t;
        float *outs[2] = {l.data(), r.data()};
        e.process(ti, outs, 2, BLOCK);
        t += BLOCK / SR;
        double s = 0;
        for (int i = 0; i < BLOCK; ++i) s += (double)l[i] * l[i] + (double)r[i] * r[i];
        return s;
    }
    double frame()
    {
        ysfx_gfx_config_t gc{};
        gc.pixel_width = (uint32_t)W; gc.pixel_height = (uint32_t)H; gc.pixel_stride = (uint32_t)W * 4;
        gc.pixels = (uint8_t *)px.data();
        gc.scale_factor = 1.0;
        gc.get_drop_file = &noDrop;
        auto a = Clock::now();
        ysfx_gfx_setup(e.fx(), &gc);
        ysfx_gfx_update_mouse(e.fx(), mods, mx, my, (uint32_t)((mb & 1) ? ysfx_button_left : 0), wheel, hwheel);
        wheel = hwheel = 0;
        ysfx_gfx_set_window_state(e.fx(), true, true, true);
        ysfx_gfx_run(e.fx());
        return std::chrono::duration<double, std::milli>(Clock::now() - a).count();
    }
    void step() { block(); frame(); }
    void frames(int n) { for (int i = 0; i < n; ++i) step(); }
    void moveTo(int x, int y) { mx = x; my = y; step(); }
    void hover(int x, int y) { mb = 0; mx = x; my = y; step(); step(); }
    void press(int x, int y) { hover(x, y); mb = 1; step(); }
    void release() { mb = 0; step(); step(); }
    // the pointer goes to (x, y) in steps of at most `by`, a frame for each
    void dragTo(int x, int y, int by = 4)
    {
        while (mx != x || my != y) {
            mx += std::clamp(x - mx, -by, by);
            my += std::clamp(y - my, -by, by);
            step();
        }
    }
    void notch(double n) { wheel = n * 60.0 / 256; step(); }

    double v(const char *name) { return e.readVar(name); }
    double vz() { return v("g_vz"); }
    double v0() { return v("g_v0"); }
    double srcN() { return v("src_n"); }
    // the place of the sample (0..1) under the panel's x, and the x of a place
    double at(double x) { return v0() + (x - VX) / (VW * vz()); }
    double xof(double n) { return VX + (n - v0()) * vz() * VW; }
    // a piece of the JSFX's own code; what it leaves in vt_r
    double eval(const std::string &code)
    {
        int h = e.compile(code.c_str());
        if (h < 0) { printf("  (the test's code did not compile: %s)\n%s\n", code.c_str(), e.lastError().c_str()); ++g_fail; return 0; }
        e.run(h);
        return v("vt_r");
    }
    double flagX(int mk) { return 12 + eval("vt_r = g_flagcx(" + std::to_string(mk) + ");"); }
    int hit(double x, double y)
    {
        char c[96]; snprintf(c, sizeof(c), "vt_r = g_whit(%.3f - G_WX, %.3f - G_WY);", x, y);
        return (int)eval(c);
    }

    bool load(const std::string &path)
    {
        const double ver = v("smp_ver");
        e.requestLoad(path);
        bool ok = false;
        for (int i = 0; i < 60000 && !ok; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            step();
            ok = i > 5 && v("smp_ok") > 0 && v("ld_stage") == 0 && v("ld_served") >= v("ld_req_n") && v("smp_ver") != ver;
        }
        for (int i = 0; i < 400 && ok && v("g_pk_ok") < 1; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); step(); }
        frames(10);
        return ok;
    }
    // all of the sample on the screen again
    void wholeView() { hover(600, TRACK_Y); notch(-400); frames(2); }
    // zooms in with the wheel on the place n, all the way (the pointer stays on it)
    void zoomOn(double n, int notches)
    {
        for (int i = 0; i < notches; ++i) {
            mb = 0; mx = (int)std::lround(std::clamp(xof(n), VX + 2, VX + VW - 2)); my = TRACK_Y; step();
            notch(1);
        }
        frames(2);
    }
    // the first row (from y0 down to y1) of column x whose colour is not that of the row `ref` in the same column
    int firstInk(int x, int ref, int y0, int y1)
    {
        const uint32_t bg = px[(size_t)ref * W + x];
        for (int y = y0; y <= y1; ++y)
            if (px[(size_t)y * W + x] != bg) return y;
        return -1;
    }
    // ---- the slices
    void note(int k, int vel) { uint8_t m[3] = {(uint8_t)(vel > 0 ? 0x90 : 0x80), (uint8_t)k, (uint8_t)vel}; e.sendMidi(0, m, 3); }
    // blocks until 8 in a row are silent
    bool quiet() { int z = 0; for (int i = 0; i < 6000 && z < 8; ++i) z = block() == 0 ? z + 1 : 0; return z >= 8; }
    int slices() { return (int)eval("vt_r = slice_count();"); }
    double marker(int k) { return eval("vt_r = (SLM + sl_cur * 72)[" + std::to_string(k) + "];"); }
    // on the panel: the x of a marker's line, of its flag
    double lineX(int k) { return 12 + eval("g_sl_flags(); vt_r = G_SLF[" + std::to_string(k * 2) + "];"); }
    double sflagX(int k) { return 12 + eval("g_sl_flags(); vt_r = G_SLF[" + std::to_string(k * 2 + 1) + "];"); }
    // a key held for `blocks` blocks: each block's energy, the head (s) after block h0 and after block h1, the left
    // channel; then the key up and silence
    struct Heard {
        std::vector<double> en; std::vector<float> pcm; double head0 = 0, head1 = 0;
        double sum(int a, int b) const { double s = 0; for (int i = a; i < b && i < (int)en.size(); ++i) s += en[(size_t)i]; return s; }
        // the pitch of blocks a .. b - 1, by the crossings of zero
        double hz(int a, int b) const
        {
            int c = 0;
            for (size_t i = (size_t)a * BLOCK + 1; i < (size_t)b * BLOCK && i < pcm.size(); ++i) c += (pcm[i - 1] < 0) != (pcm[i] < 0);
            return c * 0.5 * SR / ((double)(b - a) * BLOCK);
        }
    };
    template <class F> Heard play(int key, int blocks, int h0, int h1, F during)
    {
        Heard h;
        note(key, 110);
        for (int i = 0; i < blocks; ++i) {
            during(i);
            h.en.push_back(block()); h.pcm.insert(h.pcm.end(), l.begin(), l.end());
            if (i == h0) h.head0 = e.gmem(1);
            if (i == h1) h.head1 = e.gmem(1);
        }
        note(key, 0);
        quiet();
        return h;
    }
    Heard play(int key, int blocks, int h0 = 10, int h1 = 20) { return play(key, blocks, h0, h1, [](int) {}); }
    uint64_t hashView()
    {
        uint64_t h = 1469598103934665603ull;
        for (int y = 55; y < 232; ++y)
            for (int x = (int)VX; x < (int)(VX + VW); ++x) { h ^= px[(size_t)y * W + x]; h *= 1099511628211ull; }
        return h;
    }
};

static double median(std::vector<double> v)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        printf("usage: tobo_viewtest <jsfx> [folder for the test's sound files]\n");
        return 2;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = argc > 2 ? fs::path(argv[2]) : fs::temp_directory_path(ec) / "tobo_viewtest";
    fs::create_directories(dir, ec);
    const std::string beat = (dir / "viewtest_beat60.wav").string(), mono = (dir / "viewtest_mono2.wav").string();

    // a minute: a kick on every second, a snare (noise, full at once) exactly half a second after it, nothing between
    const int N = (int)(60 * SR);
    {
        std::vector<float> a(N, 0.f), b(N, 0.f);
        uint32_t seed = 12345;
        for (int k = 0; k < 60; ++k) {
            for (int i = 0; i < (int)(0.25 * SR); ++i) {
                const double ts = i / SR;
                const float s = (float)(0.8 * std::sin(2 * 3.14159265358979 * 55 * ts) * std::exp(-ts * 22) * std::min(1.0, (0.25 - ts) * 40));
                a[(size_t)(k * SR) + i] = s; b[(size_t)(k * SR) + i] = s;
            }
            for (int i = 0; i < (int)(0.12 * SR); ++i) {
                const double ts = i / SR;
                seed = seed * 1664525u + 1013904223u; const float n1 = (float)((seed >> 8) & 0xffff) / 32768.f - 1.f;
                seed = seed * 1664525u + 1013904223u; const float n2 = (float)((seed >> 8) & 0xffff) / 32768.f - 1.f;
                const float env = (float)(0.8 * std::exp(-ts * 18) * std::min(1.0, (0.12 - ts) * 60));
                a[(size_t)((k + 0.5) * SR) + i] = n1 * env; b[(size_t)((k + 0.5) * SR) + i] = n2 * env;
            }
        }
        writeWav(beat, a, b, true);
        std::vector<float> m((size_t)(2 * SR));
        for (size_t i = 0; i < m.size(); ++i) m[i] = (float)(0.6 * std::sin(2 * 3.14159265358979 * 220 * i / SR));
        writeWav(mono, m, m, false);
    }

    Engine e;
    if (!e.load(argv[1])) {
        printf("load failed:\n%s\n", e.lastError().c_str());
        return 1;
    }
    e.prepare(SR, BLOCK);
    Rig g(e);
    g.frames(5);

    printf("the sample in:\n");
    if (!g.load(beat)) { printf("  FAIL  the test's file did not load (%s)\n", beat.c_str()); return 1; }
    const double n = g.srcN();
    check(n == N, "a minute of sound: %.0f frames", n);
    check(g.vz() == 1 && g.v0() == 0, "all of it on the screen (zoom %.3f, from %.4f)", g.vz(), g.v0());
    check(g.v("g_pk_ok") >= 1, "its peaks are ready (%d levels)", (int)g.v("g_pk_nl"));
    const double start0 = e.sliderValue(5), l0 = e.sliderValue(8), r0 = e.sliderValue(9);
    // (the view's tables once stood on the last of the panel's menus: a menu of the options showed under ROOT KEY)
    check(g.eval("vt_r = 0; vt_j = 0; loop(G_NMN, g_mshown(vt_j) ? vt_r += 1; vt_j += 1);") == 1 && g.eval("vt_r = G_MN[(G_NMN - 1) * 6 + 4];") == -2,
          "the panel's menus are as they were: the filter's alone on the first page");
    const uint64_t whole = g.hashView();

    printf("the view, by a drag:\n");
    {
        // a click alone
        g.press(600, TRACK_Y); check(g.v("g_press") == 410, "a press on the waveform takes hold of the view");
        g.release();
        check(g.vz() == 1 && g.v0() == 0 && e.sliderValue(5) == start0, "a click alone changes nothing (START %.4f)", e.sliderValue(5));
        g.frames(30);      // (so that the next press is no double click)
        std::this_thread::sleep_for(std::chrono::milliseconds(450));

        // down: in. The place under the pointer stays under it
        g.press(600, 100);
        const double a0 = g.at(600);
        g.dragTo(600, 182, 2);
        check(g.vz() > 12 && g.vz() < 17.5, "80 down: zoomed in %.2f times (20 a doubling)", g.vz());
        check(std::fabs(g.at(600) - a0) * n < 2, "the place under the pointer stayed (%.1f frames off)", (g.at(600) - a0) * n);
        const double z1 = g.vz();
        // sideways: along the sample, the zoom as it was
        g.dragTo(400, 182, 5);
        check(std::fabs(g.vz() - z1) < 1e-9, "sideways: the zoom stays (%.2f)", g.vz());
        check(std::fabs(g.at(400) - a0) * n < 2, "200 to the left: the sample came along (%.1f frames off)", (g.at(400) - a0) * n);
        // both at once
        g.dragTo(520, 222, 3);
        check(g.vz() > z1 * 3 && std::fabs(g.at(520) - a0) * n < 2, "down and sideways at once: zoom %.1f, the place still under the pointer", g.vz());
        // up: out, to the whole sample and no further
        g.dragTo(520, 20, 6);
        check(g.vz() < z1, "up: zoomed out (%.3f)", g.vz());
        g.dragTo(520, -400, 12);
        check(g.vz() == 1 && g.v0() == 0, "far up: the whole sample, and no further (zoom %.3f)", g.vz());
        g.release();
        check(g.v("g_press") == 0 && e.sliderValue(5) == start0 && e.sliderValue(8) == l0 && e.sliderValue(9) == r0, "no marker moved by any of it");
        g.hover(600, TRACK_Y);
        check(g.hashView() == whole, "the picture is the one from before");
    }

    printf("the view, by the wheel:\n");
    {
        g.hover(700, TRACK_Y);
        const double a0 = g.at(700);
        for (int i = 0; i < 10; ++i) g.notch(1);
        check(std::fabs(g.vz() - std::exp(3.0)) < 0.01, "10 notches: zoomed in %.2f times", g.vz());
        check(std::fabs(g.at(700) - a0) * n < 2, "about the pointer (%.1f frames off)", (g.at(700) - a0) * n);
        check(g.hashView() != whole, "the picture shows it");
        const double v0 = g.v0();
        // sideways (the plug-in's window sends Shift + wheel as this too: ysfx tells of Shift only with a button down)
        const double z = g.vz();
        g.hwheel = -60.0 / 256; g.step();
        check(g.vz() == z && std::fabs((g.v0() - v0) - 0.12 / z) < 1e-9, "a notch sideways: along the sample by 0.12 of the screen (%.5f)", g.v0() - v0);
        g.hwheel = 60.0 / 256; g.step();
        check(std::fabs(g.v0() - v0) < 1e-12, "and back");
        for (int i = 0; i < 200; ++i) g.notch(1);
        check(std::fabs(g.vz() - n / 140) < 1e-6, "all the way in: 140 frames on the screen (zoom %.0f)", g.vz());
        g.wholeView();
        check(g.vz() == 1 && g.v0() == 0, "all the way out: the whole sample");
    }

    // the snare of second 30 (30.5 s): its first frame
    const double snare = 30.5 * SR;
    printf("START, put on a snare:\n");
    {
        // a double click near it, with the whole minute on the screen: START goes there (to the pixel: 2,600 frames)
        const int cx = (int)std::lround(g.xof(snare / n));
        g.press(cx, TRACK_Y); g.release();
        check(e.sliderValue(5) == start0, "the first click of two does nothing yet");
        g.mb = 1; g.step();
        check(g.v("g_press") == 401, "the second takes START");
        check(std::fabs(e.sliderValue(5) - g.at(cx)) * n < 2, "START is where the double click was (%.3f s)", e.sliderValue(5) * n / SR);
        g.dragTo(cx + 30, TRACK_Y, 3);
        check(std::fabs(e.sliderValue(5) - g.at(cx + 30)) * n < 2, "held, it is dragged on (%.3f s)", e.sliderValue(5) * n / SR);
        g.release();
        g.frames(20);
        const double coarse = std::fabs(e.sliderValue(5) * n - snare);
        printf("        (with the whole minute on the screen a pixel is %.0f frames: START is %.0f frames from the snare)\n", n / VW, coarse);

        // zoomed in on the snare all the way
        g.wholeView();
        g.zoomOn(snare / n, 40);
        check(std::fabs(g.vz() - n / 140) < 1e-6, "zoomed in on the snare all the way (a frame is %.2f wide)", VW * g.vz() / n);
        const double sx = g.xof(snare / n);
        check(sx > VX + 100 && sx < VX + VW - 100, "the snare is on the screen (x %.1f)", sx);
        // the picture: nothing before the snare, the noise from its first frame on
        g.hover(600, 300);
        {
            int lo0 = 9999, hi0 = -1, lo1 = 9999, hi1 = -1;
            for (int x = (int)sx - 250; x <= (int)sx - 12; ++x) { int y = g.firstInk(x, 62, 64, 142); lo0 = std::min(lo0, y); hi0 = std::max(hi0, y); }
            for (int x = (int)sx + 12; x <= (int)sx + 250; ++x) { int y = g.firstInk(x, 62, 64, 142); lo1 = std::min(lo1, y); hi1 = std::max(hi1, y); }
            check(lo0 > 0 && hi0 - lo0 <= 5, "the picture: a flat line before the snare (rows %d..%d)", lo0, hi0);
            check(lo1 > 0 && hi1 - lo1 >= 20, "the picture: the noise after it (rows %d..%d)", lo1, hi1);
        }
        // START is far off the screen now: its flag waits at the screen's end, and a drag of it brings START in
        const double fx = g.flagX(1);
        check(g.hit(fx, FLAG_Y) == 1, "the S flag waits at the screen's end (x %.1f)", fx);
        const int px0 = (int)std::lround(fx);
        g.press(px0, FLAG_Y);
        check(g.v("g_press") == 401, "a press on it takes START");
        const double before = e.sliderValue(5);
        g.frames(3);
        check(e.sliderValue(5) == before, "a press alone does not move START");
        const int tx = (int)std::lround(sx + (px0 - fx));
        g.dragTo(tx, FLAG_Y, 7);
        g.release();
        double off = e.sliderValue(5) * n - snare;
        check(std::fabs(off) < 1.0, "the flag dragged to the snare: START is %.2f frames from its first frame", off);

        // its line on the track is dragged as well
        const int lx = (int)std::lround(g.xof(e.sliderValue(5)));
        check(g.hit(lx, TRACK_Y) == 1, "the line of START on the track is a handle too");
        g.press(lx, TRACK_Y);
        check(g.v("g_press") == 401, "a press on the line takes START");
        const double s0 = e.sliderValue(5);
        g.dragTo(lx - 80, TRACK_Y, 4);
        check(std::fabs((e.sliderValue(5) - s0) * n - (-80.0 * n / (VW * g.vz()))) < 0.01, "80 to the left: %.2f frames back", (e.sliderValue(5) - s0) * n);
        g.dragTo(lx, TRACK_Y, 4);
        g.release();
        off = e.sliderValue(5) * n - snare;
        check(std::fabs(off) < 1.0, "and back: START is %.2f frames from the snare", off);

        // the note begins with the snare; a hundredth of a second earlier it would begin with nothing
        auto heard = [&](double startN) {
            e.setSliderValue(5, startN);
            g.frames(4);
            uint8_t on[3] = {0x90, 60, 110}, offm[3] = {0x80, 60, 0};
            e.sendMidi(0, on, 3);
            double s = 0;
            for (int i = 0; i < 2; ++i) s += g.block();      // 21 ms
            e.sendMidi(0, offm, 3);
            for (int i = 0; i < 200; ++i) g.block();
            return s;
        };
        const double placed = e.sliderValue(5);
        const double on = heard(placed), early = heard(placed - 0.025 * SR / n);
        check(on > 1.0 && on > early * 50, "a note begins with the snare (energy of its first 21 ms: %.2f; from 25 ms earlier: %.4f)", on, early);
        e.setSliderValue(5, placed);
        g.frames(4);
    }

    printf("a marker held at the screen's end:\n");
    {
        // (still zoomed in all the way, START on the snare) held past the right end the view goes along
        const int lx = (int)std::lround(g.xof(e.sliderValue(5)));
        g.press(lx, TRACK_Y);
        const double v0 = g.v0(), s0 = e.sliderValue(5);
        g.dragTo((int)(VX + VW + 20), TRACK_Y, 12);
        for (int i = 0; i < 40; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); g.step(); }
        check(g.v0() > v0, "the view follows (%.1f frames along)", (g.v0() - v0) * n);
        check(e.sliderValue(5) > s0 && std::fabs(e.sliderValue(5) - (g.v0() + 1 / g.vz())) * n < 1.0, "START stays at the screen's end (%.1f frames on)", (e.sliderValue(5) - s0) * n);
        g.release();
        e.setSliderValue(5, snare / n);
        g.frames(4);
    }

    printf("the strip under the track:\n");
    {
        g.wholeView();
        check(g.hit(600, STRIP_Y) == 0, "with the whole sample on the screen there is none");
        g.hover(600, TRACK_Y);
        for (int i = 0; i < 8; ++i) g.notch(1);
        const double z = g.vz();
        const int th = (int)std::lround(VX + (g.v0() + 0.5 / z) * VW);      // the thumb's middle
        check(g.hit(th, STRIP_Y) == 4, "zoomed in, it shows the part on the screen");
        g.press(th, STRIP_Y);
        check(g.v("g_press") == 404, "a press on the thumb takes it");
        const double v0 = g.v0();
        g.dragTo(th + 150, STRIP_Y, 5);
        check(std::fabs((g.v0() - v0) - 150 / VW) < 1e-9 && g.vz() == z, "150 to the right: the view goes 150 / %.0f of the sample", VW);
        g.release();
        g.press(200, STRIP_Y);
        check(std::fabs((g.v0() + 0.5 / z) - (200 - VX) / VW) < 1e-9, "a press beside the thumb brings the view there");
        g.release();
    }

    printf("the loop's flags:\n");
    {
        g.wholeView();
        e.setSliderValue(7, 1);
        e.setSliderValue(5, 0);
        g.frames(6);
        const double lf = g.flagX(2), rf = g.flagX(3);
        check(g.hit(lf, FLAG_Y) == 2 && g.hit(rf, FLAG_Y) == 3, "L and R stand on the ruler (x %.0f, %.0f)", lf, rf);
        // L dragged far past R: it stops 64 frames before it
        g.press((int)std::lround(lf), FLAG_Y);
        check(g.v("g_press") == 402, "a press on L takes it");
        g.dragTo((int)std::lround(rf) + 200, FLAG_Y, 16);
        g.release();
        double lo = std::min(e.sliderValue(8), e.sliderValue(9)), hi = std::max(e.sliderValue(8), e.sliderValue(9));
        check(lo > l0 + 0.1 && (hi - lo) * n >= 63.999, "L dragged past R stops before it (%.0f frames are left)", (hi - lo) * n);
        check((hi - lo) * n < 0.002 * n, "nearer than it could come before (%.0f frames then)", 0.002 * n);
        // the line of R on the track, zoomed in: to the frame
        g.zoomOn(hi, 20);
        const int rx = (int)std::lround(g.xof(std::max(e.sliderValue(8), e.sliderValue(9))));
        check(g.hit(rx, TRACK_Y) == 3 || g.hit(rx, TRACK_Y) == 2, "zoomed in, the lines of the loop are handles (%d)", g.hit(rx, TRACK_Y));
        const double f3 = g.flagX(3);
        g.press((int)std::lround(f3), FLAG_Y);
        check(g.v("g_press") == 403, "a press on R takes it");
        g.dragTo((int)std::lround(f3) + 300, FLAG_Y, 6);
        g.release();
        const double hi2 = std::max(e.sliderValue(8), e.sliderValue(9));
        check(hi2 > hi && std::fabs((hi2 - hi) * n - 300.0 * n / (VW * g.vz())) < 0.02 * 300.0 * n / (VW * g.vz()) + 70,
              "R dragged 300 to the right: %.0f frames on (300 are %.0f)", (hi2 - hi) * n, 300.0 * n / (VW * g.vz()));
        // START cannot pass the loop's start
        g.wholeView();
        const double sf = g.flagX(1);
        g.press((int)std::lround(sf), FLAG_Y);
        g.dragTo(1000, FLAG_Y, 16);
        g.release();
        lo = std::min(e.sliderValue(8), e.sliderValue(9));
        check(e.sliderValue(5) > 0.3 && e.sliderValue(5) <= lo + 1e-9, "START dragged past L stops at it (%.4f, L %.4f)", e.sliderValue(5), lo);
        e.setSliderValue(7, 0);
        g.frames(4);
    }

    const double BS = BLOCK / SR;      // a block, in seconds
    printf("the slices:\n");
    {
        g.wholeView();
        e.setSliderValue(5, 0);
        g.frames(4);
        g.quiet();
        const double sfx = g.flagX(1);
        check(g.hit(TAB_X, TAB_RANGE_Y) == 5 && g.hit(TAB_X, TAB_SLICE_Y) == 6, "two tabs stand left of the view");
        check(g.hit(sfx, FLAG_Y) == 1, "RANGE: the S flag is there to take");
        g.press(TAB_X, TAB_SLICE_Y); g.release();
        check(g.v("sl_on") == 1 && e.gmem(21000) == 1, "a press on SLICE turns the slices on");
        check(g.hit(sfx, FLAG_Y) == 0, "SLICE: the flags of S / L / R are away");
        check(g.slices() == 0 && g.play(60, 20).sum(0, 20) == 0, "with no slice yet a key plays nothing");
        std::this_thread::sleep_for(std::chrono::milliseconds(450));

        // a double click puts a marker; held, it plays and is dragged on; a double click on its flag removes it
        const int cx = (int)std::lround(g.xof(10 * SR / n));
        g.press(cx, TRACK_Y); g.release();
        check(g.slices() == 0, "the first click of two puts nothing yet");
        g.mb = 1; g.step();
        check(g.v("g_press") == 407 && g.slices() == 1, "the second puts a marker");
        check(std::fabs(g.marker(0) - g.at(cx) * n) < 2, "it is where the double click was (%.3f s)", g.marker(0) / SR);
        double s = 0;
        for (int i = 0; i < 12; ++i) s += g.block();
        check(s > 1.0, "and its slice plays while the button is down (energy %.1f)", s);
        g.dragTo(cx + 30, TRACK_Y, 3);
        check(std::fabs(g.marker(0) - g.at(cx + 30) * n) < 2, "held, it is dragged on (%.3f s)", g.marker(0) / SR);
        g.release();
        check(g.quiet(), "let go, it is silent again");
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        const int fx = (int)std::lround(g.sflagX(0));
        check(g.hit(fx, FLAG_Y) == 7, "its flag stands on the ruler (x %d)", fx);
        g.press(fx, FLAG_Y); g.release();
        check(g.slices() == 1, "a click on the flag leaves it");
        g.mb = 1; g.step();
        check(g.slices() == 0 && g.v("g_press") == 408, "a double click on the flag removes it");
        g.release();
        g.quiet();

        // three markers, to the frame: on the kick of second 10, on its snare, on the kick of second 21
        const double m0 = 10 * SR, m1 = 10.5 * SR, m2 = 21 * SR;
        char c[160]; snprintf(c, sizeof(c), "g_sl_add(%.0f); g_sl_add(%.0f); g_sl_add(%.0f); vt_r = slice_count();", m2, m0, m1);
        check(g.eval(c) == 3 && g.marker(0) == m0 && g.marker(1) == m1 && g.marker(2) == m2, "three markers stand in the order of their time");
        g.frames(3);
        check(e.gmem(21001) == 3 && e.gmem(21002) == m0 && e.gmem(21004) == m2, "the sound's side has them");

        // the keys: C4 the first slice, C#4 the second, D4 the third; a slice ends at the next marker
        Rig::Heard h = g.play(60, 59);
        const double lag = h.head0 - (m0 / SR + 10 * BS);      // (the head's readout is a block or so behind)
        check(h.sum(0, 3) > 1.0 && std::fabs(lag) < 0.03, "C4 plays the first slice (the head at %.3f s, energy %.1f)", h.head0, h.sum(0, 3));
        check(std::fabs((h.head1 - h.head0) - 10 * BS) < 1e-6, "at the sample's own speed");
        check(h.sum(47, 59) < 1e-9, "held past its end it stops at the next marker: the snare there is not heard (%.2g)", h.sum(47, 59));
        check(h.sum(38, 47) < 1e-9, "and nothing of it before the marker (%.2g)", h.sum(38, 47));
        h = g.play(61, 20);
        check(h.sum(0, 2) > 1.0 && std::fabs(h.head0 - (m1 / SR + 10 * BS) - lag) < 1e-6, "C#4 plays the second: it begins with the snare (the head at %.3f s)", h.head0);
        h = g.play(62, 59);
        check(h.sum(0, 3) > 1.0 && std::fabs(h.head0 - (m2 / SR + 10 * BS) - lag) < 1e-6, "D4 plays the third (the head at %.3f s)", h.head0);
        check(h.sum(47, 59) > 1.0, "the last slice goes on to the sample's end (its snare is heard)");
        check(g.play(63, 20).sum(0, 20) == 0 && g.play(84, 20).sum(0, 20) == 0, "a key above the last slice plays nothing");
        check(g.play(59, 20).sum(0, 20) == 0 && g.play(36, 20).sum(0, 20) == 0, "a key below C4 plays nothing");

        // the pitch: PITCH, not the key and not ROOT KEY (Tape: the pitch is the speed)
        e.setSliderValue(124, 0);
        g.frames(2);
        h = g.play(61, 22);
        check(std::fabs((h.head1 - h.head0) - 10 * BS) < 1e-6, "Tape: C#4 is no faster than C4");
        e.setSliderValue(3, 48);
        g.frames(2);
        h = g.play(60, 22);
        check(std::fabs((h.head1 - h.head0) - 10 * BS) < 1e-6, "Tape: ROOT KEY an octave down changes nothing");
        e.setSliderValue(3, 60); e.setSliderValue(1, 12);
        g.frames(2);
        h = g.play(60, 22);
        check(std::fabs((h.head1 - h.head0) - 20 * BS) < 1e-4, "Tape: PITCH +12 plays it twice as fast (%.4f s in %.4f s)", h.head1 - h.head0, 10 * BS);
        check(g.play(60, 40).sum(24, 40) < 1e-9, "and it still stops at the next marker (a quarter of a second on)");
        e.setSliderValue(1, 0); e.setSliderValue(124, 1);
        g.frames(2);

        // a marker by the pointer: a press plays it, a drag moves it, never past its neighbours
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        const int f1 = (int)std::lround(g.sflagX(1)), f2 = (int)std::lround(g.sflagX(2));
        check(g.hit(f2, FLAG_Y) == 7 && g.hit(g.lineX(2), TRACK_Y) == 7, "a marker is taken by its flag or by its line");
        g.press(f2, FLAG_Y);
        s = 0;
        for (int i = 0; i < 6; ++i) s += g.block();
        check(g.v("g_press") == 407 && s > 1.0, "a press on a flag plays its slice (energy %.1f)", s);
        g.release();
        check(g.marker(2) == m2, "a click alone moves nothing");
        g.quiet();
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        g.press(f1, FLAG_Y);
        g.dragTo(f1 - 200, FLAG_Y, 5);
        check(g.marker(1) == m0 + 64 && g.marker(0) == m0, "dragged to the left past the first it stops 64 frames after it");
        g.dragTo(f1 + 500, FLAG_Y, 5);
        check(g.marker(1) == m2 - 64 && g.marker(2) == m2, "and to the right 64 frames before the third");
        g.release();
        check(g.slices() == 3, "they are three still, in their order");
        snprintf(c, sizeof(c), "g_sl_move(1, %.0f); vt_r = 1;", m1);
        g.eval(c);
        g.quiet();
        std::this_thread::sleep_for(std::chrono::milliseconds(450));

        // zoomed in all the way a marker goes frame by frame; the wheel zooms with the pointer on it
        g.zoomOn(m1 / n, 40);
        const int lx = (int)std::lround(g.lineX(1));
        check(g.hit(lx, TRACK_Y) == 7, "zoomed in all the way its line is a handle (x %d)", lx);
        g.press(lx, TRACK_Y);
        g.dragTo(lx + 80, TRACK_Y, 4);
        // (it leaves its place when the pointer has gone more than 2 from the press: here after the first step of 4)
        check(std::fabs((g.marker(1) - m1) - 76.0 * n / (VW * g.vz())) < 0.51, "80 to the right: %.0f frames on", g.marker(1) - m1);
        g.dragTo(lx + 4, TRACK_Y, 4);
        g.release();
        check(g.marker(1) == m1, "and back: on the snare's first frame again");
        g.quiet();
        g.hover((int)std::lround(g.lineX(1)), TRACK_Y);
        const double zin = g.vz();
        g.notch(-3); g.frames(2);
        check(g.vz() < zin, "the wheel zooms with the pointer on a marker");
        g.wholeView();
        std::this_thread::sleep_for(std::chrono::milliseconds(450));

        // a double click on a flag removes its slice; the others keep their keys
        g.press(f2, FLAG_Y); g.release();
        g.mb = 1; g.step();
        check(g.slices() == 2 && g.marker(0) == m0 && g.marker(1) == m1, "a double click on the third flag removes it; the two before it stay");
        g.release();
        g.quiet();

        // RANGE again: the keys play from START as before, the markers wait
        g.press(TAB_X, TAB_RANGE_Y); g.release();
        check(g.v("sl_on") == 0 && g.hit(sfx, FLAG_Y) == 1, "a press on RANGE: S / L / R are back");
        h = g.play(63, 20);
        check(h.sum(0, 3) > 1.0 && h.head0 < 0.3, "the keys play from START again, D#4 too (the head at %.3f s)", h.head0);
        g.press(TAB_X, TAB_SLICE_Y); g.release();
        check(g.v("sl_on") == 1 && g.slices() == 2, "SLICE again: the two markers waited");

        // the state: the tab and the markers come back, with the sample
        std::vector<uint8_t> st = e.saveState();
        {
            Engine e2;
            if (!e2.load(argv[1])) { printf("  FAIL  no second instance\n"); return 1; }
            e2.prepare(SR, BLOCK);
            Rig g2(e2);
            g2.frames(5);
            check(e2.loadState(st.data(), st.size()), "the state goes into a second instance");
            bool ok = false;
            for (int i = 0; i < 60000 && !ok; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                g2.step();
                ok = i > 5 && g2.v("smp_ok") > 0 && g2.v("ld_stage") == 0 && g2.v("ld_served") >= g2.v("ld_req_n");
            }
            g2.frames(10);
            check(ok && g2.v("sl_on") == 1 && g2.slices() == 2 && g2.marker(0) == m0 && g2.marker(1) == m1, "the tab and the two markers are there, the sample too");
            Rig::Heard h2 = g2.play(61, 20);
            check(h2.sum(0, 2) > 1.0 && std::fabs(h2.head0 - (m1 / SR + 10 * BS) - lag) < 1e-6, "C#4 begins with the snare there too");
        }
        // the next slice stays out of a slice, in every engine: a slice of silence before the snare (10.3 s .. 10.5 s)
        // plays nothing [until the engines read no further than the slice's end, Grain at PITCH +12 played the snare
        // at full level there (its grains read on at twice the speed) and Spectral a sixth of it]
        g.eval("g_sl_add(494400); vt_r = 1;");
        for (int i = 0; i < 600; ++i) g.block();      // (the notes before are over, their release too)
        check(g.slices() == 3 && g.marker(1) == 494400, "(a marker in the silence between the kick and the snare)");
        double worst = 0;
        for (int eng = 0; eng <= 4; ++eng)
            for (int pt = -12; pt <= 12; pt += 12) {
                e.setSliderValue(124, eng); e.setSliderValue(1, pt);
                g.frames(2);
                worst = std::max(worst, g.play(61, 120).sum(0, 120));
            }
        e.setSliderValue(1, 0);
        g.frames(2);
        const double snareE = g.play(62, 30).sum(0, 30);
        check(worst < 1e-6 && snareE > 10, "the slice of silence before the snare is silent in all 5 engines at PITCH -12, 0, +12 (the most: %.2g; the snare's slice: %.0f)", worst, snareE);
        e.setSliderValue(124, 1);
        g.eval("g_sl_del(1); vt_r = 1;");
        g.frames(3);
        check(g.slices() == 2 && g.marker(1) == m1, "(the marker away again)");
        g.press(TAB_X, TAB_RANGE_Y); g.release();
        g.frames(30);
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
    }

    printf("a frame's cost (ms, the median of 60):\n");
    {
        g.wholeView();
        e.setSliderValue(5, 0);
        g.hover(600, 400);
        std::vector<double> rest, zoom, pan, flag, whl;
        for (int i = 0; i < 60; ++i) { g.block(); rest.push_back(g.frame()); }
        g.press(600, 100);
        for (int i = 0; i < 60; ++i) { g.my = 100 + i * 3; g.block(); zoom.push_back(g.frame()); }
        g.release();
        g.press(600, 140);
        for (int i = 0; i < 60; ++i) { g.mx = 600 + (i < 30 ? -i : i - 60) * 9; g.block(); pan.push_back(g.frame()); }
        g.release();
        g.press((int)std::lround(g.flagX(1)), FLAG_Y);
        for (int i = 0; i < 60; ++i) { g.mx += 6; g.block(); flag.push_back(g.frame()); }
        g.release();
        g.hover(600, 140);
        for (int i = 0; i < 60; ++i) { g.wheel = (i < 30 ? -1 : 1) * 60.0 / 256; g.block(); whl.push_back(g.frame()); }
        const double mr = median(rest), lim = mr * 1.75 + 1.5;
        printf("        at rest %.2f\n", mr);
        check(median(zoom) < lim, "zoomed by a drag: %.2f", median(zoom));
        check(median(pan) < lim, "moved by a drag: %.2f", median(pan));
        check(median(flag) < lim, "the S flag dragged: %.2f", median(flag));
        check(median(whl) < lim, "zoomed by the wheel: %.2f", median(whl));
        // the slices: 64 markers on the screen, at rest and one of them dragged
        g.wholeView();
        g.press(TAB_X, TAB_SLICE_Y); g.release();
        g.eval("vt_j = 0; loop(64, g_sl_add((vt_j + 0.5) / 64 * src_n); vt_j += 1); vt_r = 1;");
        g.frames(4);
        check(g.slices() == 64, "(64 slices, the most there can be)");
        std::vector<double> srest, sdrag;
        g.hover(600, 400);
        for (int i = 0; i < 60; ++i) { g.block(); srest.push_back(g.frame()); }
        g.press((int)std::lround(g.lineX(20)), TRACK_Y);
        for (int i = 0; i < 60; ++i) { g.mx += (i < 30 ? 1 : -1) * 3; g.block(); sdrag.push_back(g.frame()); }
        g.release();
        g.quiet();
        check(median(srest) < lim, "64 slices at rest: %.2f", median(srest));
        check(median(sdrag) < lim, "one of them dragged: %.2f", median(sdrag));
    }

    printf("another sample:\n");
    {
        g.hover(600, TRACK_Y);
        for (int i = 0; i < 12; ++i) g.notch(1);
        check(g.vz() > 30, "(zoomed in %.0f times on the old one)", g.vz());
        if (!g.load(mono)) { printf("  FAIL  the mono file did not load\n"); return 1; }
        check(g.v("sl_on") == 1 && g.slices() == 0, "another file comes with no slices (the SLICE tab stays)");
        g.press(TAB_X, TAB_RANGE_Y); g.release();
        check(g.srcN() == 2 * SR, "two seconds, mono: %.0f frames", g.srcN());
        check(g.vz() == 1 && g.v0() == 0, "all of it on the screen");
        g.hover(600, TRACK_Y);
        for (int i = 0; i < 200; ++i) g.notch(1);
        check(std::fabs(g.vz() - g.srcN() / 140) < 1e-6, "all the way in is 140 frames here too (zoom %.0f)", g.vz());
        // one lane: the sine's line passes the middle of the track
        g.hover(600, 300);
        int lo = 9999, hi = -1;
        for (int x = 100; x < 1050; ++x) { int y = g.firstInk(x, 62, 64, 228); if (y > 0) { lo = std::min(lo, y); hi = std::max(hi, y); } }
        check(hi - lo >= 40, "the sine is drawn in one lane (rows %d..%d)", lo, hi);

        // the slices' pitch, heard: the file is a sine of 220 Hz
        g.wholeView();
        g.press(TAB_X, TAB_SLICE_Y); g.release();
        check(g.eval("g_sl_add(12000); g_sl_add(48000); vt_r = slice_count();") == 2, "(two slices on the sine)");
        g.frames(3);
        g.quiet();
        for (int eng = 1; eng >= 0; --eng) {
            const char *en = eng ? "Voice" : "Tape";
            e.setSliderValue(124, eng); e.setSliderValue(1, 0);
            g.frames(2);
            const double a = g.play(60, 28).hz(6, 26), b = g.play(61, 28).hz(6, 26);
            check(std::fabs(a - 220) < 5 && std::fabs(b - 220) < 5, "%s: both slices sound at the sample's own pitch (%.1f Hz, %.1f Hz)", en, a, b);
            e.setSliderValue(1, 12);
            g.frames(2);
            const double up = g.play(60, 28).hz(6, 26);
            e.setSliderValue(1, -12);
            g.frames(2);
            const double dn = g.play(60, 28).hz(6, 26);
            check(std::fabs(up - 440) < 10 && std::fabs(dn - 110) < 5, "%s: PITCH +12 / -12 gives the octave above / below (%.1f Hz, %.1f Hz)", en, up, dn);
            e.setSliderValue(1, 0);
            g.frames(2);
            // PITCH moved while the slice sounds (as automation does)
            Rig::Heard h = g.play(60, 44, 10, 20, [&](int i) { if (i == 20) e.setSliderValue(1, 7); });
            check(std::fabs(h.hz(6, 19) - 220) < 5 && std::fabs(h.hz(26, 42) - 220 * std::pow(2.0, 7 / 12.0)) < 8,
                  "%s: PITCH turned to +7 while the slice sounds: %.1f Hz, then %.1f Hz", en, h.hz(6, 19), h.hz(26, 42));
            e.setSliderValue(1, 0);
            g.frames(2);
        }
        e.setSliderValue(124, 1);
        g.press(TAB_X, TAB_RANGE_Y); g.release();
    }

    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
