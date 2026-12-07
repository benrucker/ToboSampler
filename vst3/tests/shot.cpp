// The panel with no window: runs the JSFX's @gfx into a picture. The arguments are steps, done in order:
//   tobo_shot <jsfx> size=1152x636 load=<file> frames=30 g:50=1 mouse=400,300,1 key=13 note=60,100 wait=500 shot=<out.png>
//     size=WxH      the window          load=<file>   a sample (waits until it is in)
//     frames=N      runs @gfx N times   wait=ms       sleeps (the sound goes on)
//     g:A=V         gmem[A] = V         s:N=V         slider N (1-based) = V
//     mouse=x,y,b   the pointer, b = buttons (1 left, 2 right) + keys (4 ctrl, 8 shift, 16 alt), then one @gfx
//     wheel=d       the wheel           key=code      a key press
//     note=n,vel    a MIDI note (vel 0 = off)
//     drop=<file>   a file dropped on the window
//     var=name      prints a variable   shot=<png>    writes the picture
#include "engine/Engine.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace tobo;

static std::string g_drop;
static const char *dropFile(void *, int32_t index)
{
    if (index == -1) { g_drop.clear(); return nullptr; }
    return index == 0 && !g_drop.empty() ? g_drop.c_str() : nullptr;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) {
        printf("usage: tobo_shot <jsfx> step...\n");
        return 2;
    }
    Engine e;
    if (!e.load(argv[1])) {
        printf("load failed:\n%s\n", e.lastError().c_str());
        return 1;
    }
    const double SR = 48000;
    const int BLOCK = 512;
    e.prepare(SR, BLOCK);

    // the sound: a thread at the pace of a sound card
    std::atomic<bool> quit{false};
    std::mutex midiLock;
    std::vector<std::vector<uint8_t>> midi;
    std::thread audio([&] {
        std::vector<float> l(BLOCK), r(BLOCK);
        double t = 0;
        auto next = std::chrono::steady_clock::now();
        while (!quit) {
            {
                std::lock_guard<std::mutex> lk(midiLock);
                for (auto &m : midi) e.sendMidi(0, m.data(), (int)m.size());
                midi.clear();
            }
            TimeInfo ti; ti.playing = false; ti.timeSeconds = t;
            float *outs[2] = {l.data(), r.data()};
            e.process(ti, outs, 2, BLOCK);
            t += BLOCK / SR;
            next += std::chrono::microseconds((int)(1e6 * BLOCK / SR));
            std::this_thread::sleep_until(next);
        }
    });

    int W = 1152, H = 636;
    std::vector<uint32_t> px;
    int mx = -100, my = -100, mb = 0;
    double wheel = 0;
    auto gfx = [&](int n) {
        for (int i = 0; i < n; ++i) {
            if ((int)px.size() != W * H) px.assign((size_t)W * H, 0);
            ysfx_gfx_config_t gc{};
            gc.pixel_width = (uint32_t)W; gc.pixel_height = (uint32_t)H; gc.pixel_stride = (uint32_t)W * 4;
            gc.pixels = (uint8_t *)px.data();
            gc.scale_factor = 1;
            gc.get_drop_file = &dropFile;
            ysfx_gfx_setup(e.fx(), &gc);
            ysfx_gfx_update_mouse(e.fx(), (uint32_t)(((mb & 4) ? ysfx_mod_ctrl : 0) | ((mb & 8) ? ysfx_mod_shift : 0) | ((mb & 16) ? ysfx_mod_alt : 0)),
                                  mx, my, (uint32_t)(((mb & 1) ? ysfx_button_left : 0) | ((mb & 2) ? ysfx_button_right : 0)), wheel, 0);
            wheel = 0;
            ysfx_gfx_set_window_state(e.fx(), true, true, true);
            ysfx_gfx_run(e.fx());
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }
    };

    int rc = 0;
    for (int a = 2; a < argc; ++a) {
        std::string s = argv[a];
        size_t eq = s.find('=');
        std::string k = s.substr(0, eq), v = eq == std::string::npos ? "" : s.substr(eq + 1);
        if (k == "size") { sscanf(v.c_str(), "%dx%d", &W, &H); }
        else if (k == "load") {
            e.requestLoad(v);
            bool ok = false;
            for (int i = 0; i < 3000 && !ok; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                ok = i > 5 && e.readVar("smp_ok") > 0 && e.readVar("ld_stage") == 0 && e.readVar("ld_served") >= e.readVar("ld_req_n");
            }
            printf("load %s: %s\n", v.c_str(), ok ? "ok" : "FAILED");
            if (!ok) rc = 1;
        }
        else if (k == "frames") gfx(atoi(v.c_str()));
        else if (k == "wait") std::this_thread::sleep_for(std::chrono::milliseconds(atoi(v.c_str())));
        else if (k.rfind("g:", 0) == 0) e.setGmem((uint32_t)atoi(k.c_str() + 2), atof(v.c_str()));
        else if (k.rfind("s:", 0) == 0) e.setSliderValue(atoi(k.c_str() + 2) - 1, atof(v.c_str()));
        else if (k == "mouse") { mb = 0; sscanf(v.c_str(), "%d,%d,%d", &mx, &my, &mb); gfx(1); }
        else if (k == "wheel") { wheel = atof(v.c_str()); gfx(1); }
        else if (k == "key") { uint32_t c = (uint32_t)atoi(v.c_str()); ysfx_gfx_add_key(e.fx(), 0, c, true); gfx(1); ysfx_gfx_add_key(e.fx(), 0, c, false); }
        else if (k == "note") {
            int n = 60, vel = 100; sscanf(v.c_str(), "%d,%d", &n, &vel);
            std::lock_guard<std::mutex> lk(midiLock);
            midi.push_back({(uint8_t)(vel > 0 ? 0x90 : 0x80), (uint8_t)n, (uint8_t)vel});
        }
        else if (k == "drop") { g_drop = v; gfx(2); }
        else if (k == "var") printf("%s = %.10g\n", v.c_str(), e.readVar(v.c_str()));
        else if (k == "gm") printf("gmem[%s] = %.10g\n", v.c_str(), e.gmem((uint32_t)atoi(v.c_str())));
        else if (k == "shot") {
            std::vector<uint8_t> rgba((size_t)W * H * 4);
            for (size_t i = 0; i < (size_t)W * H; ++i) {
                uint32_t p = px.size() > i ? px[i] : 0;
                rgba[i * 4] = (uint8_t)(p >> 16); rgba[i * 4 + 1] = (uint8_t)(p >> 8); rgba[i * 4 + 2] = (uint8_t)p; rgba[i * 4 + 3] = 255;
            }
            int ok = stbi_write_png(v.c_str(), W, H, 4, rgba.data(), W * 4);
            printf("shot %s: %s\n", v.c_str(), ok ? "ok" : "FAILED");
        }
        else { printf("unknown step: %s\n", s.c_str()); rc = 2; }
    }
    quit = true;
    audio.join();
    return rc;
}
