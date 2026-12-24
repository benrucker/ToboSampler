// MPE, checked with no host and no window: the sampler is given the MIDI an MPE host sends (a note a channel, the
// note's own pitch bend, pressure and slide on that channel, the zone told by RPN 6) and the pitches that come out
// are measured.
//   tobo_mpetest <jsfx> [folder for the test's sound file] [ref=<a JSFX from before MPE>]
// It writes 20 seconds of a 440 Hz sine, loads it with the Tape engine (a key plays the sine at the key's pitch) and
// checks: with no zone every channel bends all notes, as before; RPN 6 makes the zone (in the order a VST3 host may
// send it too, and before a sample is loaded); a member channel's bend bends its own note only, from the note's first
// sample, by 48 semitones or what RPN 0 says; the master channel's bend bends all by BEND RANGE; pressure and slide
// change nothing while OPTIONS' PRESSURE and SLIDE are Off, and move their own note's level, cutoff, vibrato, pan or
// grain scan when set to; a note-off ends its own channel's note only; nothing hangs; a channel's next note does not take the
// last one's bend; MONO goes back to the key still held with that key's bend; and a note on channel 2 makes the zone
// for a host that is known to use channel 1 only otherwise (mpe_auto). With ref=, plain one-channel playing is compared
// sample for sample with the JSFX given. Exit code 0 when all of it holds.
#include "engine/Engine.h"

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

using namespace tobo;

static const double SR = 48000;
static const int BLOCK = 512;
static const double PI = 3.14159265358979323846;
static const double F0 = 440;            // the sine, and so the pitch of the root key (60)
static int NV = 64, VST = 128;           // the JSFX's voices: NV of VST fields each, from memory address 0 (read from it)
static const int F_ACT = 0, F_GATED = 1, F_NOTE = 2, F_A = 6, F_BEND = 12;

static int g_fail = 0, g_checks = 0;
static void check(bool ok, const char *fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    ++g_checks;
    if (!ok) ++g_fail;
    printf("  %s  %s\n", ok ? "ok  " : "FAIL", buf);
}

static void writeSine(const std::string &path, double seconds)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t)(seconds * SR), bytes = n * 2;
    uint32_t u32; uint16_t u16;
    fwrite("RIFF", 1, 4, f); u32 = 36 + bytes; fwrite(&u32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    u32 = 16; fwrite(&u32, 4, 1, f); u16 = 1; fwrite(&u16, 2, 1, f); fwrite(&u16, 2, 1, f);
    u32 = (uint32_t)SR; fwrite(&u32, 4, 1, f); u32 = (uint32_t)SR * 2; fwrite(&u32, 4, 1, f);
    u16 = 2; fwrite(&u16, 2, 1, f); u16 = 16; fwrite(&u16, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    std::vector<int16_t> s(n);
    for (uint32_t i = 0; i < n; ++i)
        s[i] = (int16_t)std::lrint(0.5 * std::sin(2 * PI * F0 * i / SR) * 32767);
    fwrite(s.data(), 2, s.size(), f);
    fclose(f);
}

static double keyHz(double key) { return F0 * std::pow(2.0, (key - 60) / 12.0); }

struct Rig {
    Engine &e;
    std::vector<float> l, r;
    std::vector<float> kept;           // (what plain() played, for the comparison)
    bool keep = false;
    double t = 0;

    explicit Rig(Engine &eng) : e(eng), l(BLOCK), r(BLOCK) {}

    void block(std::vector<double> *mono = nullptr)
    {
        TimeInfo ti; ti.playing = false; ti.timeSeconds = t;
        float *outs[2] = {l.data(), r.data()};
        e.process(ti, outs, 2, BLOCK);
        t += BLOCK / SR;
        if (mono)
            for (int i = 0; i < BLOCK; ++i) mono->push_back(0.5 * ((double)l[i] + r[i]));
        if (keep)
            kept.insert(kept.end(), l.begin(), l.end());
    }
    void blocks(int n) { for (int i = 0; i < n; ++i) block(); }
    bool waitLoaded(double seconds)
    {
        auto t0 = std::chrono::steady_clock::now();
        while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < seconds) {
            block();
            if (e.readVar("smp_ok") > 0 && e.readVar("ld_stage") == 0 && e.readVar("ld_served") >= e.readVar("ld_req_n"))
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    }

    // ---- MIDI (ch: 0..15)
    void send(int status, int ch, int d1, int d2 = -1)
    {
        uint8_t m[3] = {(uint8_t)(status | ch), (uint8_t)d1, (uint8_t)(d2 < 0 ? 0 : d2)};
        e.sendMidi(0, m, d2 < 0 ? 2 : 3);
    }
    void on(int ch, int key, int vel = 100) { send(0x90, ch, key, vel); }
    void off(int ch, int key) { send(0x80, ch, key, 0); }
    void cc(int ch, int num, int val) { send(0xB0, ch, num, val); }
    // a bend as a part of the whole wheel (-1..1), and as semitones of a range
    void bend(int ch, double part)
    {
        const int v = std::min(16383, std::max(0, 8192 + (int)std::lround(part * 8192)));
        send(0xE0, ch, v & 127, v >> 7);
    }
    void bendSt(int ch, double semis, double range = 48) { bend(ch, semis / range); }
    void rpn(int ch, int msb, int lsb, int value) { cc(ch, 101, msb); cc(ch, 100, lsb); cc(ch, 6, value); }
    void zone(int members) { rpn(0, 0, 6, members); block(); }

    // ---- what plays
    int voices(bool gatedOnly = false)
    {
        int n = 0;
        for (int i = 0; i < NV; ++i)
            if (e.mem((uint32_t)(i * VST + F_ACT)) > 0 && (!gatedOnly || e.mem((uint32_t)(i * VST + F_GATED)) > 0)) ++n;
        return n;
    }
    // the bend (semitones) of the voice that plays `key`; -1000 with none
    double voiceBend(int key)
    {
        for (int i = 0; i < NV; ++i)
            if (e.mem((uint32_t)(i * VST + F_ACT)) > 0 && e.mem((uint32_t)(i * VST + F_NOTE)) == key) return e.mem((uint32_t)(i * VST + F_BEND));
        return -1000;
    }
    // how loud the tones of the given pitches are in the next third of a second (the amplitude of each, by Goertzel)
    std::vector<double> listen(const std::vector<double> &hz)
    {
        std::vector<double> x;
        for (int i = 0; i < 32; ++i) block(&x);
        std::vector<double> out;
        const size_t n = x.size();
        for (double f : hz) {
            double re = 0, im = 0;
            for (size_t i = 0; i < n; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2 * PI * (double)i / (double)(n - 1));      // (Hann)
                re += x[i] * w * std::cos(2 * PI * f * (double)i / SR);
                im -= x[i] * w * std::sin(2 * PI * f * (double)i / SR);
            }
            out.push_back(4 * std::sqrt(re * re + im * im) / (double)n);
        }
        return out;
    }
    double level()
    {
        std::vector<double> x;
        for (int i = 0; i < 8; ++i) block(&x);
        double s = 0;
        for (double v : x) s += v * v;
        return std::sqrt(s / (double)x.size());
    }
    // the level of each side
    void sides(double &left, double &right)
    {
        double sl = 0, sr = 0;
        for (int b = 0; b < 8; ++b) {
            block();
            for (int i = 0; i < BLOCK; ++i) { sl += (double)l[i] * l[i]; sr += (double)r[i] * r[i]; }
        }
        left = std::sqrt(sl / (8.0 * BLOCK)); right = std::sqrt(sr / (8.0 * BLOCK));
    }
    // how far one tone's pitch moves in the next 0.4 s: its longest period over its shortest (1 for a steady tone)
    double wobble()
    {
        std::vector<double> x;
        for (int i = 0; i < 38; ++i) block(&x);
        double last = -1, lo = 1e9, hi = 0;
        for (size_t i = 1; i < x.size(); ++i) {
            if (x[i - 1] < 0 && x[i] >= 0) {
                const double at = (double)(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
                if (last >= 0) { lo = std::fmin(lo, at - last); hi = std::fmax(hi, at - last); }
                last = at;
            }
        }
        return hi > 0 ? hi / lo : 0;
    }
    // where the voice that plays `key` reads the sample (in samples of it); -1 with none
    double voiceAt(int key)
    {
        for (int i = 0; i < NV; ++i)
            if (e.mem((uint32_t)(i * VST + F_ACT)) > 0 && e.mem((uint32_t)(i * VST + F_NOTE)) == key) return e.mem((uint32_t)(i * VST + F_A));
        return -1;
    }
    // every note let go and gone, the bends in the middle
    void quiet()
    {
        cc(0, 123, 0);
        for (int c = 0; c < 16; ++c) bend(c, 0);
        cc(0, 64, 0);
        blocks(60);
    }
    void slider(const char *name, double v)
    {
        // (the JSFX's names begin with "-": hidden in REAPER's own list)
        for (const SliderInfo &s : e.sliders())
            if (s.name == name || s.name == std::string("-") + name) { e.setSliderValue(s.index, v); return; }
        printf("  (no slider named %s)\n", name);
        ++g_fail;
    }
};

// one keyboard on channel 1, as before MPE: notes, the wheel, the pedal
static void plain(Rig &rig)
{
    rig.keep = true;
    rig.on(0, 60); rig.on(0, 64, 90); rig.blocks(20);
    rig.bend(0, 0.5); rig.blocks(20);
    rig.cc(0, 64, 127); rig.off(0, 60); rig.blocks(10);
    rig.on(0, 67, 70); rig.bend(0, -1); rig.blocks(20);
    rig.cc(0, 64, 0); rig.off(0, 64); rig.off(0, 67); rig.bend(0, 0); rig.blocks(40);
    rig.keep = false;
}

static bool setUp(Engine &e, Rig &rig, const char *jsfx, const std::string &wav)
{
    if (!e.load(jsfx)) {
        printf("load failed:\n%s\n", e.lastError().c_str());
        return false;
    }
    e.prepare(SR, BLOCK);
    rig.blocks(10);
    rig.slider("Engine", 0);                  // Tape: a key plays the file at the key's pitch
    e.requestLoad(wav);
    return true;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        printf("usage: tobo_mpetest <jsfx> [folder] [ref=<jsfx>]\n");
        return 2;
    }
    std::string folder = std::filesystem::temp_directory_path().string(), ref;
    for (int a = 2; a < argc; ++a) {
        if (strncmp(argv[a], "ref=", 4) == 0) ref = argv[a] + 4;
        else folder = argv[a];
    }
    std::filesystem::create_directories(folder);
    const std::string wav = (std::filesystem::path(folder) / "mpetest_sine.wav").string();
    writeSine(wav, 20);

    Engine e;
    Rig rig(e);
    if (!e.load(argv[1])) {
        printf("load failed:\n%s\n", e.lastError().c_str());
        return 1;
    }
    e.prepare(SR, BLOCK);
    rig.blocks(10);
    rig.slider("Engine", 0);
    if (e.readVar("NV") > 0 && e.readVar("VST") > 0) { NV = (int)e.readVar("NV"); VST = (int)e.readVar("VST"); }

    printf("a zone told before a sample is in\n");
    rig.rpn(0, 0, 6, 15); rig.block();
    check(e.readVar("mpe_lo") == 15 && e.readVar("mpe_hi") == 0, "RPN 6 = 15 on channel 1 with no sample: the lower zone, 15 members (%g, %g)", e.readVar("mpe_lo"), e.readVar("mpe_hi"));
    rig.rpn(0, 0, 6, 0); rig.block();
    check(e.readVar("mpe_lo") == 0, "RPN 6 = 0: no zone");

    e.requestLoad(wav);
    check(rig.waitLoaded(60), "the sine is loaded");

    const double k60 = keyHz(60), k67 = keyHz(67), k64 = keyHz(64);

    // ---------------------------------------------------------------- no zone: as before
    printf("no zone: every channel is the one keyboard\n");
    rig.on(0, 60); rig.blocks(10);
    std::vector<double> a = rig.listen({k60});
    const double amp = a[0];
    check(amp > 0.05, "a key sounds at its pitch (amplitude %.3f at %.1f Hz)", amp, k60);
    rig.bend(1, 1); rig.blocks(10);                    // the wheel of channel 2, BEND RANGE 2
    a = rig.listen({k60, keyHz(62)});
    check(a[1] > 0.7 * amp && a[0] < 0.1 * amp, "channel 2's wheel bends channel 1's note by BEND RANGE (%.3f at +2, %.3f at 0)", a[1], a[0]);
    rig.send(0xD0, 1, 100); rig.send(0xA0, 0, 60, 100); rig.cc(1, 74, 127); rig.blocks(10);
    a = rig.listen({keyHz(62)});
    check(a[0] > 0.7 * amp && a[0] < 1.3 * amp, "pressure and CC 74 change nothing (%.3f)", a[0]);
    rig.off(3, 60); rig.blocks(40);                    // the note-off of any channel ends it
    check(rig.voices() == 0 && e.gmem(65) == 0, "a note-off on another channel ends the note (%d voices, %g keys down)", rig.voices(), e.gmem(65));
    rig.quiet();

    // ---------------------------------------------------------------- the zone
    printf("the lower zone, as Live tells it\n");
    rig.cc(0, 121, 0); rig.rpn(0, 0, 6, 15); rig.block();
    check(e.readVar("mpe_lo") == 15 && e.readVar("mpe_hi") == 0, "RPN 6 = 15 on channel 1: 15 member channels");
    rig.zone(0);
    rig.cc(0, 6, 15); rig.cc(0, 100, 6); rig.cc(0, 101, 0); rig.block();      // (as three parameters, the value first)
    check(e.readVar("mpe_lo") == 15, "the same with the value before its number, in one block");
    rig.zone(0);
    rig.cc(0, 101, 127); rig.cc(0, 100, 127); rig.block();                    // (no RPN chosen)
    rig.cc(0, 6, 15); rig.block(); rig.cc(0, 100, 6); rig.cc(0, 101, 0); rig.block();
    check(e.readVar("mpe_lo") == 0, "a value from an earlier block is not taken for a number that comes later");
    rig.zone(15);

    printf("a member channel's bend is its note's own\n");
    rig.on(1, 60); rig.on(2, 67); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(a[0] > 0.7 * amp && a[1] > 0.7 * amp, "two notes on two member channels sound (%.3f, %.3f)", a[0], a[1]);
    rig.bendSt(1, 12); rig.blocks(10);
    a = rig.listen({k60, keyHz(72), k67});
    check(a[1] > 0.7 * amp && a[0] < 0.1 * amp, "channel 2's bend of an octave moves its note (%.3f at +12, %.3f at 0)", a[1], a[0]);
    check(a[2] > 0.7 * amp, "and leaves the note of channel 3 where it is (%.3f)", a[2]);
    check(std::fabs(rig.voiceBend(60) - 12) < 0.01 && std::fabs(rig.voiceBend(67)) < 0.01, "the voices' bends: %.3f and %.3f semitones", rig.voiceBend(60), rig.voiceBend(67));
    rig.bendSt(2, -5); rig.blocks(10);
    a = rig.listen({keyHz(72), keyHz(62), k67});
    check(a[0] > 0.7 * amp && a[1] > 0.7 * amp && a[2] < 0.1 * amp, "channel 3's bend moves the other note (%.3f at 60+12, %.3f at 67-5, %.3f at 67)", a[0], a[1], a[2]);

    printf("the master channel's bend is everyone's, by BEND RANGE\n");
    rig.bend(0, 1); rig.blocks(10);
    a = rig.listen({keyHz(74), keyHz(64), keyHz(72)});
    check(a[0] > 0.7 * amp && a[1] > 0.7 * amp && a[2] < 0.1 * amp, "both notes 2 semitones up, on top of their own bends (%.3f, %.3f; %.3f where it was)", a[0], a[1], a[2]);
    rig.bend(0, 0); rig.blocks(10);

    printf("pressure and slide\n");
    const double lv0 = rig.level();
    rig.send(0xD0, 1, 127); rig.cc(1, 74, 127); rig.send(0xD0, 2, 5); rig.cc(2, 74, 0); rig.send(0xA0, 1, 60, 127); rig.blocks(10);
    const double lv1 = rig.level();
    a = rig.listen({keyHz(72), keyHz(62)});
    check(std::fabs(lv1 / lv0 - 1) < 0.1 && a[0] > 0.7 * amp && a[1] > 0.7 * amp && rig.voices() == 2,
          "channel pressure, CC 74 and poly pressure on the member channels: the notes go on as they were (level %.3f -> %.3f)", lv0, lv1);

    printf("note-offs\n");
    rig.off(1, 60); rig.blocks(60);
    a = rig.listen({keyHz(72), keyHz(62)});
    check(rig.voices() == 1 && a[0] < 0.05 * amp && a[1] > 0.7 * amp, "channel 2's note-off ends its note, the other goes on (%d voices)", rig.voices());
    rig.off(2, 67); rig.blocks(60);
    check(rig.voices() == 0 && e.gmem(65) == 0 && rig.level() < 1e-4, "both let go: silence, no voice left, no key down (%d voices, %g keys)", rig.voices(), e.gmem(65));

    printf("a channel's next note\n");
    // (a bend that comes with the note-on, before or after it at the same sample, is where the note starts)
    rig.bendSt(4, 7); rig.on(4, 60); rig.block();
    check(std::fabs(rig.voiceBend(60) - 7) < 0.01, "a bend sent before the note-on is the note's pitch from its first sample (%.3f semitones after a block)", rig.voiceBend(60));
    rig.blocks(10);
    a = rig.listen({k67, k60});
    check(a[0] > 0.7 * amp && a[1] < 0.1 * amp, "it sounds 7 semitones up (%.3f, %.3f at the key's pitch)", a[0], a[1]);
    rig.off(4, 60); rig.bendSt(4, 0); rig.block();
    check(std::fabs(rig.voiceBend(60) - 7) < 0.01, "let go, its release keeps the bend while the channel's goes back to the middle (%.3f)", rig.voiceBend(60));
    rig.on(4, 64); rig.bendSt(4, 2); rig.block();       // (the bend after the note-on, in the same block)
    check(std::fabs(rig.voiceBend(64) - 2) < 0.01 && std::fabs(rig.voiceBend(60) - 7) < 0.01, "the channel's next note takes its own bend (%.3f), the release before it stays (%.3f)", rig.voiceBend(64), rig.voiceBend(60));
    rig.off(4, 64); rig.blocks(60);
    check(rig.voices() == 0, "gone");
    rig.quiet();

    printf("the same key on two channels\n");
    rig.on(5, 60); rig.on(6, 60); rig.bendSt(6, 7); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(rig.voices() == 2 && a[0] > 0.7 * amp && a[1] > 0.7 * amp, "both sound, one of them bent (%d voices; %.3f, %.3f)", rig.voices(), a[0], a[1]);
    rig.off(5, 60); rig.blocks(60);
    a = rig.listen({k60, k67});
    check(rig.voices() == 1 && a[0] < 0.05 * amp && a[1] > 0.7 * amp && e.gmem(65) == 1, "the note-off of one channel leaves the other's note (%d voices, %g keys down)", rig.voices(), e.gmem(65));
    rig.off(6, 60); rig.blocks(60);
    check(rig.voices() == 0 && e.gmem(65) == 0, "and the other's ends it (%d voices, %g keys down)", rig.voices(), e.gmem(65));
    rig.quiet();

    printf("many notes, each on its channel, and more notes than channels\n");
    rig.slider("Poly (notes)", 32); rig.blocks(2);
    for (int c = 1; c <= 15; ++c) { rig.on(c, 40 + c * 2); rig.bendSt(c, c - 8.0); }
    rig.on(1, 90); rig.blocks(20);                      // (a 16th note: channel 2 again)
    check(rig.voices(true) == 16, "16 notes held (%d)", rig.voices(true));
    bool each = true;
    for (int c = 2; c <= 15; ++c) each = each && std::fabs(rig.voiceBend(40 + c * 2) - (c - 8.0)) < 0.01;
    check(each && std::fabs(rig.voiceBend(42) + 7) < 0.01 && std::fabs(rig.voiceBend(90) + 7) < 0.01, "each with its channel's bend; channel 2's second note starts from that channel's bend too (%.2f, %.2f)", rig.voiceBend(42), rig.voiceBend(90));
    for (int c = 1; c <= 15; ++c) rig.off(c, 40 + c * 2);
    rig.off(1, 90); rig.blocks(60);
    check(rig.voices() == 0 && e.gmem(65) == 0, "all let go: no voice left (%d), no key down (%g)", rig.voices(), e.gmem(65));
    rig.slider("Poly (notes)", 8); rig.quiet();

    printf("the range of the notes' bends\n");
    rig.rpn(3, 0, 0, 24); rig.block();
    check(e.readVar("mpe_rng") == 24, "RPN 0 = 24 on a member channel: 24 semitones (%g)", e.readVar("mpe_rng"));
    rig.on(3, 60); rig.bend(3, 0.5); rig.blocks(10);
    a = rig.listen({keyHz(72), k60});
    check(a[0] > 0.7 * amp && a[1] < 0.1 * amp, "half the wheel is an octave now (%.3f)", a[0]);
    rig.off(3, 60); rig.rpn(3, 0, 0, 48); rig.blocks(60);
    check(e.readVar("mpe_rng") == 48, "and 48 again");
    rig.quiet();

    printf("MONO\n");
    rig.slider("Mono", 1); rig.blocks(2);
    rig.on(1, 60); rig.bendSt(1, 12); rig.blocks(10);
    rig.on(2, 64); rig.blocks(10);
    a = rig.listen({k64, keyHz(72)});
    check(rig.voices(true) == 1 && a[0] > 0.7 * amp && a[1] < 0.1 * amp, "the second key sounds alone, without the first key's bend (%.3f; %.3f)", a[0], a[1]);
    rig.off(2, 64); rig.blocks(10);
    a = rig.listen({keyHz(72), k64});
    check(rig.voices(true) == 1 && a[0] > 0.7 * amp && a[1] < 0.1 * amp, "let go, the first key is back with its own bend (%.3f; %.3f)", a[0], a[1]);
    rig.off(1, 60); rig.blocks(60);
    check(rig.voices() == 0 && e.gmem(65) == 0, "and ends (%d voices)", rig.voices());
    rig.slider("Mono", 0); rig.quiet();

    printf("the upper zone, and no zone again\n");
    rig.rpn(15, 0, 6, 7); rig.block();
    check(e.readVar("mpe_hi") == 7 && e.readVar("mpe_lo") == 7, "RPN 6 = 7 on channel 16: 7 members above, the lower zone keeps 7 (%g, %g)", e.readVar("mpe_hi"), e.readVar("mpe_lo"));
    rig.on(14, 60); rig.on(8, 67); rig.bendSt(14, 12); rig.blocks(10);
    a = rig.listen({keyHz(72), k67});
    check(a[0] > 0.7 * amp && a[1] > 0.7 * amp, "channel 15 is a member of it (%.3f), channel 9 too (%.3f)", a[0], a[1]);
    rig.off(14, 60); rig.off(8, 67); rig.blocks(60);
    rig.rpn(15, 0, 6, 0); rig.rpn(0, 0, 6, 0); rig.block();
    check(e.readVar("mpe_hi") == 0 && e.readVar("mpe_lo") == 0, "both zones taken away");
    rig.on(0, 60); rig.bend(5, 1); rig.blocks(10);
    a = rig.listen({keyHz(62), k60});
    check(a[0] > 0.7 * amp && a[1] < 0.1 * amp, "any channel's wheel bends all notes by BEND RANGE again (%.3f)", a[0]);
    rig.off(0, 60); rig.quiet();

    // ---------------------------------------------------------------- OPTIONS' PRESSURE and SLIDE
    printf("PRESSURE (OPTIONS)\n");
    rig.slider("Volume (dB)", -12); rig.zone(15);
    rig.slider("Pressure", 1); rig.blocks(2);                                   // Volume
    rig.on(1, 60); rig.on(2, 67); rig.blocks(10);
    std::vector<double> b = rig.listen({k60, k67});
    rig.send(0xD0, 1, 127); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(std::fabs(a[0] / b[0] - 2) < 0.1 && std::fabs(a[1] / b[1] - 1) < 0.05, "Volume: a note pressed all the way is twice as loud (x%.3f), the other note as it was (x%.3f)", a[0] / b[0], a[1] / b[1]);
    rig.send(0xD0, 1, 64); rig.blocks(10);
    a = rig.listen({k60});
    check(std::fabs(a[0] / b[0] - (1 + 64 / 127.0)) < 0.08, "half pressed: x%.3f", a[0] / b[0]);
    rig.send(0xD0, 1, 0); rig.blocks(10);
    a = rig.listen({k60});
    check(std::fabs(a[0] / b[0] - 1) < 0.05, "let up: as it was (x%.3f)", a[0] / b[0]);
    rig.send(0xD0, 1, 127); rig.blocks(10); rig.off(1, 60); rig.blocks(60);
    rig.on(1, 60); rig.send(0xD0, 1, 0); rig.blocks(10);                        // (a controller's pressure at a note's start)
    a = rig.listen({k60});
    check(std::fabs(a[0] / b[0] - 1) < 0.05, "the channel's next note starts unpressed (x%.3f)", a[0] / b[0]);
    rig.off(1, 60); rig.off(2, 67); rig.blocks(60);

    rig.slider("Pressure", 2); rig.slider("Filter", 1); rig.slider("Cutoff (Hz)", 120); rig.blocks(2);      // Cutoff
    rig.on(1, 60); rig.on(2, 67); rig.blocks(10);
    b = rig.listen({k60, k67});
    rig.send(0xD0, 1, 127); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(a[0] > 3 * b[0] && std::fabs(a[1] / b[1] - 1) < 0.1, "Cutoff: the pressed note's filter opens (%.4f -> %.4f), the other's stays (%.4f -> %.4f)", b[0], a[0], b[1], a[1]);
    rig.off(1, 60); rig.off(2, 67); rig.send(0xD0, 1, 0); rig.blocks(60);
    rig.slider("Filter", 0); rig.slider("Cutoff (Hz)", 1000);

    rig.slider("Pressure", 3); rig.blocks(2);                                   // Vibrato
    rig.on(1, 60); rig.blocks(10);
    const double w0 = rig.wobble();
    rig.send(0xD0, 1, 127); rig.blocks(10);
    const double w1 = rig.wobble();
    rig.send(0xD0, 1, 0); rig.blocks(10);
    const double w2 = rig.wobble();
    // (50 cents up and down: 2^(1/12), 1.059, from the lowest pitch to the highest)
    check(w0 < 1.003 && w1 > 1.045 && w1 < 1.075 && w2 < 1.003, "Vibrato: a steady note (%.4f) wavers by 50 cents each way when pressed (%.4f) and is steady again let up (%.4f)", w0, w1, w2);
    rig.off(1, 60); rig.blocks(60);

    rig.zone(0); rig.slider("Pressure", 1); rig.blocks(2);                      // with no zone
    rig.on(0, 60); rig.on(0, 67); rig.blocks(10);
    b = rig.listen({k60, k67});
    rig.send(0xA0, 0, 67, 127); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(std::fabs(a[1] / b[1] - 2) < 0.1 && std::fabs(a[0] / b[0] - 1) < 0.05, "no zone: a key's own aftertouch is that key's (x%.3f; the other key x%.3f)", a[1] / b[1], a[0] / b[0]);
    rig.send(0xA0, 0, 67, 0); rig.send(0xD0, 0, 127); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(std::fabs(a[0] / b[0] - 2) < 0.1 && std::fabs(a[1] / b[1] - 2) < 0.1, "and the channel's aftertouch is every key's (x%.3f, x%.3f)", a[0] / b[0], a[1] / b[1]);
    rig.send(0xD0, 0, 0); rig.off(0, 60); rig.off(0, 67); rig.blocks(60);
    rig.slider("Pressure", 0);

    printf("SLIDE (OPTIONS)\n");
    rig.zone(15); rig.slider("Slide", 2); rig.blocks(2);                        // Pan
    double sl, sr, cl, cr;
    rig.on(1, 60); rig.blocks(10); rig.sides(cl, cr);
    check(cl > 0.01 && std::fabs(cl / cr - 1) < 0.02, "Pan: a note with no slide yet is in the middle (%.4f, %.4f)", cl, cr);
    rig.cc(1, 74, 0); rig.blocks(10); rig.sides(sl, sr);
    check(sl > cl && sr < 0.02 * cl, "slide at 0: left (%.4f, %.4f)", sl, sr);
    rig.cc(1, 74, 127); rig.blocks(10); rig.sides(sl, sr);
    check(sr > cr && sl < 0.02 * cr, "at 127: right (%.4f, %.4f)", sl, sr);
    rig.on(2, 67); rig.blocks(10);
    a = rig.listen({k60, k67});
    rig.sides(sl, sr);
    check(sl > 0.3 * cl && sr > cr, "another channel's note stays in the middle beside it (%.4f, %.4f)", sl, sr);
    rig.cc(1, 74, 64); rig.off(2, 67); rig.blocks(60); rig.sides(sl, sr);
    check(std::fabs(sl / sr - 1) < 0.05 && std::fabs(sl / cl - 1) < 0.05, "at 64: the middle again (%.4f, %.4f)", sl, sr);
    rig.off(1, 60); rig.blocks(60);

    rig.slider("Slide", 1); rig.slider("Filter", 1); rig.slider("Cutoff (Hz)", 120); rig.blocks(2);          // Cutoff
    rig.on(1, 60); rig.cc(1, 74, 0); rig.on(2, 67); rig.cc(2, 74, 0); rig.blocks(10);
    b = rig.listen({k60, k67});
    rig.cc(1, 74, 127); rig.blocks(10);
    a = rig.listen({k60, k67});
    check(a[0] > 3 * b[0] && std::fabs(a[1] / b[1] - 1) < 0.1, "Cutoff: the slid note's filter opens (%.4f -> %.4f), the other's stays (%.4f -> %.4f)", b[0], a[0], b[1], a[1]);
    rig.off(1, 60); rig.off(2, 67); rig.cc(1, 74, 0); rig.blocks(60);
    rig.slider("Filter", 0); rig.slider("Cutoff (Hz)", 1000);

    rig.slider("Slide", 3); rig.slider("Engine", 4); rig.blocks(2);             // Grain Scan
    rig.on(1, 60); rig.cc(1, 74, 0); rig.on(2, 67); rig.cc(2, 74, 0); rig.blocks(20);
    double p0 = rig.voiceAt(60), q0 = rig.voiceAt(67);
    rig.blocks(40);
    const double slow = rig.voiceAt(60) - p0, other0 = rig.voiceAt(67) - q0;
    rig.cc(1, 74, 127); rig.blocks(20);
    p0 = rig.voiceAt(60); q0 = rig.voiceAt(67);
    rig.blocks(40);
    const double fast = rig.voiceAt(60) - p0, other1 = rig.voiceAt(67) - q0;
    check(slow > 1000 && std::fabs(fast / slow - 2) < 0.05 && std::fabs(other1 / other0 - 1) < 0.02,
          "Grain Scan: the slid note goes through the sample twice as fast (x%.3f), the other as before (x%.3f)", fast / slow, other1 / other0);
    rig.off(1, 60); rig.off(2, 67); rig.cc(1, 74, 0); rig.blocks(60);
    rig.slider("Slide", 0); rig.slider("Engine", 0); rig.slider("Volume (dB)", 0);
    rig.zone(0); rig.quiet();

    printf("a host that uses channel 1 only unless MPE is on (mpe_auto)\n");
    rig.on(3, 60); rig.block();
    check(e.readVar("mpe_lo") == 0, "without it a note on channel 4 makes no zone");
    rig.off(3, 60); rig.blocks(60);
    if (double *au = e.var("mpe_auto")) *au = 1;
    rig.on(0, 62); rig.block();
    check(e.readVar("mpe_lo") == 0, "with it a note on channel 1 makes none either");
    rig.on(3, 60); rig.bendSt(3, 12); rig.blocks(10);
    a = rig.listen({keyHz(72), keyHz(62)});
    check(e.readVar("mpe_lo") == 15 && a[0] > 0.7 * amp && a[1] > 0.7 * amp, "a note on channel 4 makes the lower zone, and its bend is its own (%.3f, %.3f)", a[0], a[1]);
    rig.off(0, 62); rig.off(3, 60); rig.blocks(60);
    check(rig.voices() == 0, "gone");
    if (double *au = e.var("mpe_auto")) *au = 0;
    rig.zone(0); rig.quiet();

    // ---------------------------------------------------------------- one channel, against the JSFX from before
    if (!ref.empty()) {
        printf("one keyboard on channel 1, against %s\n", ref.c_str());
        Engine e2;
        Rig rig2(e2);
        if (!setUp(e2, rig2, ref.c_str(), wav) || !rig2.waitLoaded(60)) {
            check(false, "the JSFX to compare with is loaded");
        } else {
            // (both from rest, with the same voices free: a new sample stops every voice)
            e.requestLoad(wav); rig.blocks(4); rig.waitLoaded(60);
            rig.blocks(20); rig2.blocks(20);
            plain(rig); plain(rig2);
            size_t diff = 0; double peak = 0;
            for (size_t i = 0; i < rig.kept.size() && i < rig2.kept.size(); ++i) {
                if (rig.kept[i] != rig2.kept[i]) ++diff;
                peak = std::fmax(peak, std::fabs(rig2.kept[i]));
            }
            check(rig.kept.size() == rig2.kept.size() && diff == 0 && peak > 0.05, "notes, wheel and pedal on channel 1 sound the same, sample for sample (%d of %d differ, peak %.3f)",
                  (int)diff, (int)rig.kept.size(), peak);
        }
    }

    printf(g_fail ? "\n%d of %d FAILED\n" : "\nall %d ok\n", g_fail ? g_fail : g_checks, g_checks);
    return g_fail ? 1 : 0;
}
