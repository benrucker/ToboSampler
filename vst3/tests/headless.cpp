// The sampler with no host: loads the JSFX, gives it a file, plays notes, writes what came out, and checks that the
// saved state comes back.   tobo_headless <ToboSampler.jsfx> <sample file> <out.wav> [more sample files...]
#include "engine/Engine.h"
#include "engine/MediaDecode.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

using namespace tobo;

static const double SR = 48000;
static const int BLOCK = 512;

static void writeWav(const char *path, const std::vector<float> &l, const std::vector<float> &r)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    uint32_t n = (uint32_t)l.size(), bytes = n * 4, u32;
    uint16_t u16;
    fwrite("RIFF", 1, 4, f); u32 = 36 + bytes; fwrite(&u32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    u32 = 16; fwrite(&u32, 4, 1, f); u16 = 1; fwrite(&u16, 2, 1, f); u16 = 2; fwrite(&u16, 2, 1, f);
    u32 = (uint32_t)SR; fwrite(&u32, 4, 1, f); u32 = (uint32_t)SR * 4; fwrite(&u32, 4, 1, f);
    u16 = 4; fwrite(&u16, 2, 1, f); u16 = 16; fwrite(&u16, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) {
        int16_t s[2] = {(int16_t)std::lrint(std::fmax(-1.f, std::fmin(1.f, l[i])) * 32767),
                        (int16_t)std::lrint(std::fmax(-1.f, std::fmin(1.f, r[i])) * 32767)};
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}

struct Runner {
    Engine &e;
    std::vector<float> l, r, bl, br;
    double t = 0;
    bool realtime = false;
    explicit Runner(Engine &eng) : e(eng), bl(BLOCK), br(BLOCK) {}
    double block(bool keep = true)
    {
        TimeInfo ti; ti.playing = true; ti.timeSeconds = t; ti.beatPosition = t * 2;
        float *outs[2] = {bl.data(), br.data()};
        e.process(ti, outs, 2, BLOCK);
        double s = 0;
        for (int i = 0; i < BLOCK; ++i) s += (double)bl[i] * bl[i] + (double)br[i] * br[i];
        if (keep) { l.insert(l.end(), bl.begin(), bl.end()); r.insert(r.end(), br.begin(), br.end()); }
        t += BLOCK / SR;
        if (realtime)
            std::this_thread::sleep_for(std::chrono::microseconds((int)(1e6 * BLOCK / SR)));
        return std::sqrt(s / (2.0 * BLOCK));
    }
    // blocks until the sample is in (the loader works by the clock: sleep between blocks)
    bool waitLoaded(double seconds)
    {
        auto t0 = std::chrono::steady_clock::now();
        while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < seconds) {
            block(false);
            if (e.readVar("smp_ok") > 0 && e.readVar("ld_stage") == 0 && e.readVar("ld_served") >= e.readVar("ld_req_n"))
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    }
    void note(int n, int vel)
    {
        uint8_t m[3] = {(uint8_t)(vel > 0 ? 0x90 : 0x80), (uint8_t)n, (uint8_t)vel};
        e.sendMidi(0, m, 3);
    }
};

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 4) {
        printf("usage: tobo_headless <jsfx> <sample> <out.wav> [more samples]\n");
        return 2;
    }
    int fails = 0;
    auto check = [&fails](bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; };

    printf("ffmpeg: %s\n", ffmpegAvailable() ? "yes" : "NO");
    Engine e;
    auto c0 = std::chrono::steady_clock::now();
    if (!e.load(argv[1])) {
        printf("load failed:\n%s\n", e.lastError().c_str());
        return 1;
    }
    printf("compiled in %.0f ms, %d sliders, gmem %s\n",
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count(), (int)e.sliders().size(), e.gmemName().c_str());
    e.prepare(SR, BLOCK);
    for (size_t i = 0; i < e.sliders().size() && i < 6; ++i) {
        const SliderInfo &s = e.sliders()[i];
        printf("  slider%d '%s' %g..%g def %g inc %g%s\n", s.index + 1, s.name.c_str(), s.min, s.max, s.def, s.inc, s.isEnum ? " enum" : "");
    }

    Runner run(e);
    for (int i = 0; i < 20; ++i) run.block(false);
    check(e.readVar("oto_inited") == 20261123, "@init ran");

    e.requestLoad(argv[2]);
    auto t0 = std::chrono::steady_clock::now();
    bool loaded = run.waitLoaded(60);
    printf("load: %.0f ms, src_n %.0f, src_sr %.0f, src_ch %.0f, ld_err %.0f, ld_fail %.0f\n",
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
           e.readVar("src_n"), e.readVar("src_sr"), e.readVar("src_ch"), e.readVar("ld_err"), e.readVar("ld_fail"));
    check(loaded, "sample loaded");
    check(e.loadedPath() == argv[2], "path published for the video side");
    printf("  published path: %s\n", e.loadedPath().c_str());

    // a chord, then single notes
    double peak = 0;
    run.note(60, 100); run.note(64, 100); run.note(67, 100);
    for (int i = 0; i < 90; ++i) peak = std::fmax(peak, run.block());
    run.note(60, 0); run.note(64, 0); run.note(67, 0);
    for (int i = 0; i < 40; ++i) run.block();
    for (int n = 48; n <= 72; n += 12) {
        run.note(n, 110);
        for (int i = 0; i < 40; ++i) peak = std::fmax(peak, run.block());
        run.note(n, 0);
        for (int i = 0; i < 20; ++i) run.block();
    }
    printf("peak block rms %.4f, head %.3f s of %.3f s, longest block gap %.1f ms\n", peak, e.gmem(1), e.gmem(14), e.gmem(64));
    check(peak > 0.001, "notes sound");
    check(e.gmem(14) > 0, "file length published");
    writeWav(argv[3], run.l, run.r);

    // the state: change a slider, save, load into a new instance
    e.setSliderValue(1, 7);
    std::vector<uint8_t> st = e.saveState();
    printf("state: %d bytes\n", (int)st.size());
    check(st.size() > 100, "state saved");
    {
        Engine e2;
        check(e2.load(argv[1]), "second instance");
        e2.prepare(SR, BLOCK);
        Runner run2(e2);
        for (int i = 0; i < 10; ++i) run2.block(false);
        check(e2.loadState(st.data(), st.size()), "state loaded");
        check(e2.sliderValue(1) == 7, "slider came back");
        bool l2 = run2.waitLoaded(60);
        check(l2, "sample came back with the state");
        check(e2.loadedPath() == argv[2], "same file");
        check(e2.gmemName() != e.gmemName() && e2.gmem(98) >= 1 && e2.gmem(100) == 0, "instances keep their own shared memory");
        run2.note(60, 100);
        double p2 = 0;
        for (int i = 0; i < 40; ++i) p2 = std::fmax(p2, run2.block());
        check(p2 > 0.001, "second instance sounds");
    }

    // other files (video containers, compressed audio): load and report
    for (int a = 4; a < argc; ++a) {
        e.requestLoad(argv[a]);
        auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 4; ++i) { run.block(false); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        bool ok = run.waitLoaded(120);
        printf("%s: %s in %.0f ms, src_n %.0f, sr %.0f, ch %.0f, published '%s'\n", argv[a], ok ? "loaded" : "NOT loaded",
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count(),
               e.readVar("src_n"), e.readVar("src_sr"), e.readVar("src_ch"), e.loadedPath().c_str());
        check(ok && e.loadedPath() == argv[a], "file loaded");
    }

    printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails);
    return fails ? 1 : 0;
}
