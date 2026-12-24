// How long the panel's picture and the sound take, with no host and no window.
//   tobo_bench <jsfx> <sample file> [scale=1.0] [dock=0|1]
// Prints the time of a frame of @gfx (at rest, with the pointer moving, with a knob turning, with notes sounding, with
// a flag of the waveform dragged, with the sample view zoomed and moved by a drag and by the wheel) and the time of a
// block of sound for 1, 8 and 32 voices.
#include "engine/Engine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace tobo;
using Clock = std::chrono::steady_clock;

static double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

static const char *noDrop(void *, int32_t) { return nullptr; }

static Engine *g_e = nullptr;
static void profReset()
{
    for (int i = 0; i < 10; ++i) { char n[16]; snprintf(n, sizeof(n), "pf_%d", i); if (double *v = g_e->var(n)) *v = 0; }
    if (double *v = g_e->var("pf_cnt")) *v = 0;
}
static void profPrint()
{
    double *c = g_e->var("pf_cnt");
    if (!c || *c < 1) return;
    printf("      parts (ms):");
    for (int i = 1; i < 10; ++i) { char n[16]; snprintf(n, sizeof(n), "pf_%d", i); if (double *v = g_e->var(n)) printf(" %d:%.2f", i, *v * 1000 / *c); }
    printf("\n");
}

struct Stat {
    std::vector<double> v;
    void add(double x) { v.push_back(x); }
    void print(const char *what)
    {
        if (v.empty()) { printf("  %-34s (nothing)\n", what); return; }
        std::sort(v.begin(), v.end());
        double sum = 0;
        for (double x : v) sum += x;
        printf("  %-34s mean %7.2f ms   median %7.2f   p95 %7.2f   max %7.2f   (%d)\n", what, sum / v.size(), v[v.size() / 2],
               v[std::min(v.size() - 1, (size_t)(v.size() * 0.95))], v.back(), (int)v.size());
        profPrint();
        profReset();
    }
};

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) {
        printf("usage: tobo_bench <jsfx> <sample file> [scale=1.0]\n");
        return 2;
    }
    double scale = 1.0;
    bool keys = false;
    for (int a = 3; a < argc; ++a) {
        if (!strncmp(argv[a], "scale=", 6)) scale = atof(argv[a] + 6);
        if (!strcmp(argv[a], "keys")) keys = true;
    }

    Engine e;
    if (!e.load(argv[1])) {
        printf("load failed:\n%s\n", e.lastError().c_str());
        return 1;
    }
    const double SR = 48000;
    const int BLOCK = 512;
    e.prepare(SR, BLOCK);
    g_e = &e;

    std::vector<float> l(BLOCK), r(BLOCK);
    float *outs[2] = {l.data(), r.data()};
    double t = 0;
    auto block = [&] {
        TimeInfo ti; ti.playing = false; ti.timeSeconds = t;
        e.process(ti, outs, 2, BLOCK);
        t += BLOCK / SR;
    };
    auto note = [&](int n, int vel) {
        uint8_t m[3] = {(uint8_t)(vel > 0 ? 0x90 : 0x80), (uint8_t)n, (uint8_t)vel};
        e.sendMidi(0, m, 3);
    };

    const int W = (int)(1152 * scale + 0.5), H = (int)((keys ? 752 : 636) * scale + 0.5);
    std::vector<uint32_t> px((size_t)W * H, 0);
    int mx = -100, my = -100, mb = 0;
    double wheel = 0;      // (a notch of the wheel is 60 / 256 here)
    auto frame = [&]() -> double {
        ysfx_gfx_config_t gc{};
        gc.pixel_width = (uint32_t)W; gc.pixel_height = (uint32_t)H; gc.pixel_stride = (uint32_t)W * 4;
        gc.pixels = (uint8_t *)px.data();
        gc.scale_factor = scale;
        gc.get_drop_file = &noDrop;
        auto a = Clock::now();
        ysfx_gfx_setup(e.fx(), &gc);
        ysfx_gfx_update_mouse(e.fx(), 0, (int)(mx * scale), (int)(my * scale), (uint32_t)((mb & 1) ? ysfx_button_left : 0), wheel, 0);
        wheel = 0;
        ysfx_gfx_set_window_state(e.fx(), true, true, true);
        ysfx_gfx_run(e.fx());
        return ms(a, Clock::now());
    };

    // the sample in (the loader works on a thread of the engine's; blocks go on meanwhile)
    e.requestLoad(argv[2]);
    bool ok = false;
    for (int i = 0; i < 20000 && !ok; ++i) {      // (a minute of sound takes half a minute here)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        block();
        frame();
        ok = i > 5 && e.readVar("smp_ok") > 0 && e.readVar("ld_stage") == 0 && e.readVar("ld_served") >= e.readVar("ld_req_n");
    }
    printf("sample: %s\npanel %d x %d (scale %.2f)\n", ok ? "in" : "FAILED", W, H, scale);
    if (!ok) return 1;
    for (int i = 0; i < 20; ++i) { block(); frame(); }

    profReset();
    printf("@gfx, one frame:\n");
    { Stat s; for (int i = 0; i < 60; ++i) { block(); s.add(frame()); } s.print("at rest"); }
    { Stat s; mb = 0; for (int i = 0; i < 90; ++i) { mx = 40 + i * 12; my = 300 + (i % 7) * 40; block(); s.add(frame()); } s.print("pointer moving over the panel"); }
    { Stat s; mx = 66; my = 388; mb = 0; frame(); mb = 1; frame();
      for (int i = 0; i < 60; ++i) { my = 388 - i; block(); s.add(frame()); } mb = 0; frame(); s.print("START knob turning"); }
    { Stat s; mx = 944; my = 388; mb = 0; frame(); mb = 1; frame();
      for (int i = 0; i < 60; ++i) { my = 388 - i; block(); s.add(frame()); } mb = 0; frame(); s.print("VOLUME knob turning"); }
    { Stat s; mx = 424; my = 28; mb = 0; frame(); frame(); mb = 1; frame();
      for (int i = 0; i < 60; ++i) { mx = 424 + i; block(); s.add(frame()); } mb = 0; frame(); s.print("L flag dragged"); }
    // the sample view: a drag down zooms in (20 a doubling), sideways moves along the sample; the wheel zooms too
    {
        const double start0 = e.sliderValue(5);
        { Stat s; mx = 600; my = 100; mb = 0; frame(); frame(); mb = 1; frame();
          for (int i = 0; i < 60; ++i) { my = 100 + i * 3; block(); s.add(frame()); } mb = 0; frame(); s.print("view zoomed in by a drag"); }
        printf("      (zoom %.0f, view from %.4f of the sample)\n", e.readVar("g_vz"), e.readVar("g_v0"));
        { Stat s; mx = 600; my = 140; mb = 0; frame(); frame(); mb = 1; frame();
          for (int i = 0; i < 60; ++i) { mx = 600 + (i < 30 ? -i : i - 60) * 9; block(); s.add(frame()); } mb = 0; frame(); s.print("zoomed view moved by a drag"); }
        { Stat s; mx = 48; my = 21; mb = 0; frame(); frame(); mb = 1; frame();
          for (int i = 0; i < 60; ++i) { mx = 48 + i * 6; block(); s.add(frame()); } mb = 0; frame(); s.print("S flag dragged in the zoomed view"); }
        { Stat s; mx = 600; my = 140; mb = 0; frame(); frame();
          for (int i = 0; i < 60; ++i) { wheel = (i < 30 ? -1 : 1) * 60.0 / 256; block(); s.add(frame()); } s.print("view zoomed by the wheel"); }
        mx = 600; my = 140; wheel = -200; frame();      // all of the sample on the screen again, START where it was
        e.setSliderValue(5, start0);
        for (int i = 0; i < 5; ++i) { block(); frame(); }
    }
    { Stat s; mx = -100; my = -100; note(60, 100); note(64, 100); note(67, 100);
      for (int i = 0; i < 60; ++i) { block(); block(); block(); s.add(frame()); }
      note(60, 0); note(64, 0); note(67, 0); s.print("three notes sounding"); }
    for (int i = 0; i < 200; ++i) block();

    printf("sound, one block of %d at %.0f Hz (%.2f ms of time):\n", BLOCK, SR, 1000.0 * BLOCK / SR);
    auto sound = [&](const char *what, int voices) {
        for (int i = 0; i < voices; ++i) note(36 + i * 2, 100);
        Stat s;
        for (int i = 0; i < 150; ++i) { auto a = Clock::now(); block(); s.add(ms(a, Clock::now())); }
        for (int i = 0; i < voices; ++i) note(36 + i * 2, 0);
        for (int i = 0; i < 300; ++i) block();
        s.print(what);
    };
    sound("silence", 0);
    sound("1 note", 1);
    sound("8 notes", 8);
    sound("24 notes", 24);
    const char *engines[] = {"engine 0", "engine 1", "engine 2", "engine 3", "engine 4 (Grain)"};
    const double keep = e.sliderValue(124);
    for (int en = 0; en < 5; ++en) {
        e.setSliderValue(124, en);
        for (int i = 0; i < 50; ++i) block();
        char what[64];
        snprintf(what, sizeof(what), "%s, 8 notes", engines[en]);
        sound(what, 8);
    }
    e.setSliderValue(124, keep);
    return 0;
}
