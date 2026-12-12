// The plugin without a host: the processor and its window made here, played like a host would, with pictures of the
// window written out, a capture pass and an export.
//   tobo_plugintest <media file> <output folder> [fast | hold [seconds]] [second=<media file of a second sampler>]
#include "plugin/Editor.h"
#include "plugin/Processor.h"
#include "video/VideoSource.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <cstdio>
#include <functional>

#if defined(_WIN32)
#include <windows.h>
#endif

static void say(const juce::String &s)
{
    printf("%s\n", s.toRawUTF8());
    fflush(stdout);
}

// Runs a piece on the message thread and waits for it.
static void onMsg(std::function<void()> f)
{
    juce::WaitableEvent done;
    juce::MessageManager::callAsync([&] {
        f();
        done.signal();
    });
    done.wait(-1);
}

struct Head : juce::AudioPlayHead {
    std::atomic<bool> playing{false};
    std::atomic<double> t{0};
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying(playing.load());
        p.setIsRecording(false);
        p.setTimeInSeconds(t.load());
        p.setTimeInSamples((juce::int64)(t.load() * 48000.0));
        p.setBpm(120.0);
        p.setPpqPosition(t.load() * 2.0);
        p.setTimeSignature(juce::AudioPlayHead::TimeSignature{4, 4});
        return p;
    }
};

struct Ev {
    double at;
    int status, d1, d2;
};

struct Rig {
    ToboProcessor &proc;
    Head head;
    double rate = 48000;
    int block = 512;
    double peak = 0;

    explicit Rig(ToboProcessor &p) : proc(p)
    {
        proc.setPlayHead(&head);
        proc.setRateAndBufferSizeDetails(rate, block);
        proc.prepareToPlay(rate, block);
    }

    // `seconds` of blocks; the song moves when `playing`. Events are in song time (playing) or from the start of the call.
    void run(double seconds, bool playing, const std::vector<Ev> &events = {}, bool realtime = true)
    {
        juce::AudioBuffer<float> buf(2, block);
        juce::MidiBuffer midi;
        head.playing = playing;
        const double t0 = playing ? head.t.load() : 0.0;
        double local = t0;
        const juce::int64 n = (juce::int64)(seconds * rate / block);
        const double wall0 = juce::Time::getMillisecondCounterHiRes();
        for (juce::int64 b = 0; b < n; ++b) {
            const double bs = local, be = local + block / rate;
            midi.clear();
            for (const Ev &e : events)
                if (e.at >= bs && e.at < be)
                    midi.addEvent(juce::MidiMessage(e.status, e.d1, e.d2), (int)((e.at - bs) * rate));
            buf.clear();
            proc.processBlock(buf, midi);
            peak = std::max(peak, (double)buf.getMagnitude(0, block));
            local = be;
            if (playing)
                head.t = local;
            if (realtime) {
                const double due = wall0 + (double)(b + 1) * block / rate * 1000.0;
                const double now = juce::Time::getMillisecondCounterHiRes();
                if (due > now)
                    juce::Thread::sleep((int)(due - now));
            }
        }
        head.playing = false;
    }
};

// Two samplers in one host: the same song goes by for both.
static void runBoth(Rig &a, Rig &b, double seconds, bool playing, const std::vector<Ev> &ea = {}, const std::vector<Ev> &eb = {}, bool realtime = true)
{
    juce::AudioBuffer<float> buf(2, a.block);
    juce::MidiBuffer midi;
    a.head.playing = playing;
    b.head.playing = playing;
    b.head.t = a.head.t.load();
    double local = playing ? a.head.t.load() : 0.0;
    const juce::int64 n = (juce::int64)(seconds * a.rate / a.block);
    const double wall0 = juce::Time::getMillisecondCounterHiRes();
    for (juce::int64 k = 0; k < n; ++k) {
        const double bs = local, be = local + a.block / a.rate;
        for (Rig *r : {&a, &b}) {
            midi.clear();
            for (const Ev &e : (r == &a ? ea : eb))
                if (e.at >= bs && e.at < be)
                    midi.addEvent(juce::MidiMessage(e.status, e.d1, e.d2), (int)((e.at - bs) * a.rate));
            buf.clear();
            r->proc.processBlock(buf, midi);
            r->peak = std::max(r->peak, (double)buf.getMagnitude(0, a.block));
        }
        local = be;
        if (playing) {
            a.head.t = local;
            b.head.t = local;
        }
        if (realtime) {
            const double due = wall0 + (double)(k + 1) * a.block / a.rate * 1000.0;
            const double now = juce::Time::getMillisecondCounterHiRes();
            if (due > now)
                juce::Thread::sleep((int)(due - now));
        }
    }
    a.head.playing = false;
    b.head.playing = false;
}

// How far apart two video files are at a time: the mean difference of their pictures there, 0..255 (below 0: no picture).
static double pictureDifference(const juce::File &a, const juce::File &b, double t)
{
    constexpr int w = 160, h = 90;
    tobo::VideoSource va, vb;
    if (!va.open(a.getFullPathName().toStdString(), 1, 8 << 20) || !vb.open(b.getFullPathName().toStdString(), 1, 8 << 20))
        return -1;
    const uint8_t *pa = va.frameAt(t, w, h), *pb = vb.frameAt(t, w, h);
    if (!pa || !pb)
        return -1;
    double sum = 0;
    for (int i = 0; i < w * h * 4; ++i)
        if ((i & 3) != 3)
            sum += std::abs((int)pa[i] - (int)pb[i]);
    return sum / (w * h * 3);
}

static void shot(juce::Component *c, const juce::File &to)
{
    onMsg([&] {
        const juce::Image img = c->createComponentSnapshot(c->getLocalBounds(), true, 1.0f);
        to.deleteFile();
        juce::FileOutputStream out(to);
        juce::PNGImageFormat png;
        png.writeImageToStream(img, out);
    });
    say("  picture: " + to.getFullPathName());
}

#if defined(_WIN32)
// A click told to the window as Windows would (the real mouse is left alone).
static void click(juce::Component *c, int x, int y)
{
    HWND h = nullptr;
    double s = 1.0;
    onMsg([&] {
        h = (HWND)c->getWindowHandle();
        if (auto *peer = c->getPeer())
            s = peer->getPlatformScaleFactor();
    });
    if (!h)
        return;
    // (The real pointer is somewhere else, so Windows tells the window "the mouse left" after each of these, and JUCE
    // reads that as a move to where the pointer really is. Down and up go in together, ahead of that.)
    const LPARAM at = MAKELPARAM((int)(x * s), (int)(y * s));
    // (JUCE drops a mouse message when some other window lies over that spot, so the window is kept above the rest.
    // It is not made the active one; whoever is typing elsewhere keeps the keyboard.)
    SetWindowPos(GetAncestor(h, GA_ROOT), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    PostMessageW(h, WM_MOUSEMOVE, 0, at);
    juce::Thread::sleep(150);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, at);
    PostMessageW(h, WM_LBUTTONUP, 0, at);
    juce::Thread::sleep(300);
}
#endif

// Blocks go by until the capture has finished; then its take. (The capture belongs to the message thread: asked from
// here, its state can say "done" a moment before the take is there.)
static std::shared_ptr<const tobo::Take> finishedTake(Rig &rig, ToboProcessor &proc, juce::String &message)
{
    std::shared_ptr<const tobo::Take> take;
    for (int i = 0; i <= 40; ++i) {
        bool idle = false;
        onMsg([&] {
            idle = proc.capture().state() == tobo::Capture::State::Idle;
            take = proc.capture().take();
            message = proc.capture().message();
        });
        if (idle || i == 40)
            break;
        rig.run(0.1, false);
    }
    return take;
}

static int testBody(const juce::String &media, const juce::String &second, const juce::File &outDir, bool fast, double hold)
{
    int bad = 0;
    auto check = [&](bool ok, const juce::String &what) {
        say(juce::String(ok ? "  ok    " : "  FAIL  ") + what);
        if (!ok)
            ++bad;
    };

    std::unique_ptr<ToboProcessor> proc;
    onMsg([&] { proc.reset(new ToboProcessor()); });
    check(proc->loadError().isEmpty(), "the sampler starts " + proc->loadError());
    check(proc->getParameters().size() == 142, "142 parameters: " + juce::String(proc->getParameters().size()));
    if (!proc->engine().isLoaded())
        return 1;

    Rig rig(*proc);
    tobo::Engine &e = proc->engine();

    // ---- the window, empty
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    onMsg([&] {
        ed.reset(proc->createEditor());
        ed->addToDesktop(0);                       // (bare, as a host holds it)
        ed->setTopLeftPosition(40, 40);
        ed->setVisible(true);
    });
    rig.run(1.5, false);
    say("window " + juce::String(ed->getWidth()) + " x " + juce::String(ed->getHeight()));
    shot(ed.get(), outDir.getChildFile("w0_empty.png"));

    // ---- a file
    e.requestLoad(media.toStdString());
    for (int i = 0; i < 100 && e.gmem(13) == 0 && e.loadedPath().empty(); ++i)
        rig.run(0.1, false);
    rig.run(1.0, false);
    check(e.loadedPath() == media.toStdString(), "the file is loaded: " + juce::String::fromUTF8(e.loadedPath().c_str()));
    const auto st = proc->monitor().status();
    say("monitor: video " + juce::String((int)st.video) + " " + juce::String(st.width) + "x" + juce::String(st.height) + " fps " + juce::String(st.fps) +
        " mode " + juce::String(st.mode) + " n " + juce::String(st.n) + "  nvid " + juce::String(e.gmem(91)));

    // ---- held open: the window stays for a hand (or a script) to try, and nothing else is tested
    if (hold > 0) {
        onMsg([&] { ed->setName("Bebo Sampler held open"); });
        say("held open for " + juce::String(hold, 0) + " s");
        rig.run(hold, false);
        onMsg([&] {
            ed.reset();
            proc.reset();
        });
        return bad;
    }

    // ---- notes, not playing
    rig.peak = 0;
    rig.run(1.2, false, {{0.1, 0x90, 60, 100}, {0.9, 0x80, 60, 0}});
    check(rig.peak > 0.001, "a note sounds: peak " + juce::String(rig.peak, 4));
    rig.run(0.3, false, {{0.0, 0x90, 64, 100}});
    shot(ed.get(), outDir.getChildFile("w1_note.png"));
    rig.run(0.5, false, {{0.0, 0x80, 64, 0}});

    if (st.video && st.width > 0) {
        // ---- a capture pass
        onMsg([&] { proc->capture().arm(); });
        rig.run(0.4, false);
        check(proc->capture().state() == tobo::Capture::State::Armed, "armed");
        shot(ed.get(), outDir.getChildFile("w2_armed.png"));
        rig.head.t = 1.0;                          // (the song does not start at its beginning)
        const std::vector<Ev> song = {{1.25, 0x90, 60, 100}, {2.0, 0x80, 60, 0}, {2.0, 0x90, 67, 110}, {2.75, 0x80, 67, 0},
                                      {2.75, 0x90, 55, 90},  {3.5, 0x80, 55, 0}, {3.5, 0x90, 72, 100}, {4.5, 0x80, 72, 0}};
        rig.run(2.0, true, song, !fast);
        if (!fast) {
            check(proc->capture().state() == tobo::Capture::State::Recording, "recording");
            shot(ed.get(), outDir.getChildFile("w3_recording.png"));
        }
        rig.run(2.0, true, song, !fast);
        juce::String said;
        const auto take = finishedTake(rig, *proc, said);
        check(take != nullptr, "a take: " + said);
        if (take) {
            say("take: " + juce::String(take->seconds(), 3) + " s, start " + juce::String(take->tStart, 3) + ", points " + juce::String(take->kmin) + ".." +
                juce::String(take->kmax) + ", stride " + juce::String(take->stride) + ", slots " + juce::String(take->nslot) + ", audio frames " +
                juce::String(take->audioFrames) + " at " + juce::String(take->audioRate) + " from " + juce::String(take->audioT0, 4));
            check(std::abs(take->seconds() - 4.0) < 0.1, "the take is 4 s long");
            check(take->audioFrames > 48000 * 3, "its sound is kept");
            shot(ed.get(), outDir.getChildFile("w4_take.png"));

            struct Job {
                const char *name;
                int w, h, fps, audio;
            };
            for (const Job &j : {Job{"x_source.mp4", 0, 0, 0, 0}, Job{"x_vertical.mp4", 1080, 1920, 60, 0}, Job{"x_silent.mp4", 1280, 720, 25, 2}}) {
                tobo::ExportSettings s;
                s.width = j.w;
                s.height = j.h;
                s.fpsNum = j.fps;
                s.audio = j.audio;
                const juce::File out = outDir.getChildFile(j.name);
                out.deleteFile();
                s.outPath = out.getFullPathName().toStdString();
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                bool started = false;
                onMsg([&] { started = proc->exporter().start(take, s); });
                while (proc->exporter().running())
                    juce::Thread::sleep(50);
                check(started && proc->exporter().error().isEmpty() && out.getSize() > 10000,
                      juce::String(j.name) + ": " + juce::String(out.getSize()) + " bytes in " + juce::String((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) +
                          " s " + proc->exporter().error());
            }
        }

        // ---- three pictures at once (VIDEO TRACKS = 3): a chord, captured and exported
        e.setGmem(75, 3);
        rig.run(0.6, false);
        rig.run(0.5, false, {{0.0, 0x90, 60, 100}, {0.1, 0x90, 64, 100}, {0.2, 0x90, 67, 100}});
        const auto st3 = proc->monitor().status();
        check(st3.n == 3, "three pictures: " + juce::String(st3.n) + ", mode " + juce::String(st3.mode));
        shot(ed.get(), outDir.getChildFile("w4b_three.png"));
        rig.run(0.3, false, {{0.0, 0x80, 60, 0}, {0.0, 0x80, 64, 0}, {0.0, 0x80, 67, 0}});
        onMsg([&] { proc->capture().arm(); });
        rig.run(0.4, false);
        rig.head.t = 0.0;
        const std::vector<Ev> chord = {{0.25, 0x90, 60, 100}, {0.75, 0x90, 64, 100}, {1.25, 0x90, 67, 100},
                                       {2.5, 0x80, 60, 0},    {2.5, 0x80, 64, 0},    {2.5, 0x80, 67, 0}};
        rig.run(3.0, true, chord, !fast);
        const auto take3 = finishedTake(rig, *proc, said);
        check(take3 != nullptr && take3->nslot == 3, "a take of three pictures: " + juce::String(take3 ? take3->nslot : 0) + " " + said);
        if (take3) {
            tobo::ExportSettings s;
            const juce::File out = outDir.getChildFile("x_three.mp4");
            out.deleteFile();
            s.outPath = out.getFullPathName().toStdString();
            bool started = false;
            onMsg([&] { started = proc->exporter().start(take3, s); });
            while (proc->exporter().running())
                juce::Thread::sleep(50);
            check(started && proc->exporter().error().isEmpty() && out.getSize() > 10000, "x_three.mp4: " + juce::String(out.getSize()) + " bytes " + proc->exporter().error());
        }
        e.setGmem(75, 1);
        rig.run(0.5, false);

        // ---- a second sampler in the host: one stack of both, captured and exported together
        tobo::Stage &stage = tobo::Stage::get();
        std::unique_ptr<ToboProcessor> pb;
        onMsg([&] { pb.reset(new ToboProcessor()); });
        {
            Rig rb(*pb);
            pb->engine().requestLoad(second.toStdString());
            for (int i = 0; i < 100 && pb->engine().loadedPath().empty(); ++i)
                runBoth(rig, rb, 0.1, false);
            runBoth(rig, rb, 1.0, false);
            check(pb->engine().loadedPath() == second.toStdString(), "a second sampler loads " + second);
            int ia = -1, ib = -1, n = 0;
            bool ka = false, kb = false;
            const auto places = [&] {
                stage.place(proc->member(), ia, n, ka);
                stage.place(pb->member(), ib, n, kb);
            };
            places();
            check(n == 2 && ia == 0 && ib == 1 && ka && !kb, "the first sampler is the back of the stack, the second the front");
            onMsg([&] { stage.setLook(pb->member(), 0.6, 0, 0); });

            // a note in each: the monitor shows both, or this one alone
            runBoth(rig, rb, 0.8, false, {{0.0, 0x90, 60, 100}}, {{0.0, 0x90, 64, 100}});
            check(proc->monitor().status().samplers == 2, "the monitor shows both: " + juce::String(proc->monitor().status().samplers));
            shot(ed.get(), outDir.getChildFile("w8_stack.png"));
#if defined(_WIN32)
            const int dock = ToboEditor::kPanelW + ToboEditor::kRailW;
            click(ed.get(), dock + 12 + 178 + 38, 21);
            runBoth(rig, rb, 0.6, false);
            check(proc->ui().scope == 1 && proc->monitor().status().samplers == 1,
                  "THIS ONE shows this sampler alone: scope " + juce::String(proc->ui().scope) + ", " + juce::String(proc->monitor().status().samplers) + " shown");
            shot(ed.get(), outDir.getChildFile("w9_alone.png"));
            click(ed.get(), dock + 12 + 74 + 50, 21);
            runBoth(rig, rb, 0.6, false);
            check(proc->ui().scope == 0 && proc->monitor().status().samplers == 2, "and ALL SAMPLERS the stack again");
            click(ed.get(), dock + VideoDock::kWidth - 12 - 56 + 13, 291);
            runBoth(rig, rb, 0.4, false);
            places();
            check(ia == 1 && ib == 0, "the up button brings it to the front");
            click(ed.get(), dock + VideoDock::kWidth - 12 - 26 + 13, 291);
            runBoth(rig, rb, 0.4, false);
            places();
            check(ia == 0 && ib == 1, "and the down button to the back again");
#endif
            runBoth(rig, rb, 0.5, false, {{0.0, 0x80, 60, 0}}, {{0.0, 0x80, 64, 0}});

            // one pass for both
            onMsg([&] { stage.armAll(); });
            runBoth(rig, rb, 0.4, false);
            tobo::Stage::Summary sum;
            onMsg([&] { sum = stage.summary(); });
            check(sum.samplers == 2 && sum.withVideo == 2 && sum.state == tobo::Capture::State::Armed, "both are armed");
            rig.head.t = 0.0;
            const std::vector<Ev> songA = {{0.25, 0x90, 60, 100}, {3.5, 0x80, 60, 0}};
            const std::vector<Ev> songB = {{1.0, 0x90, 64, 100}, {2.0, 0x80, 64, 0}};
            runBoth(rig, rb, 4.0, true, songA, songB, !fast);
            for (int i = 0; i < 40; ++i) {
                onMsg([&] { sum = stage.summary(); });
                if (sum.state == tobo::Capture::State::Idle)
                    break;
                runBoth(rig, rb, 0.1, false);
            }
            shot(ed.get(), outDir.getChildFile("w10_takes.png"));
            std::vector<tobo::ExportLayer> layers;
            onMsg([&] {
                sum = stage.summary();
                stage.exportLayers(layers);
            });
            check(sum.takes == 2 && sum.videoTakes == 2 && std::abs(sum.takeSeconds - 4.0) < 0.1,
                  "two takes of one pass: " + juce::String(sum.takes) + ", " + juce::String(sum.takeSeconds, 3) + " s " + sum.message);
            check(layers.size() == 2 && !layers[0].hide && layers[1].hide && std::abs(layers[1].opacity - 0.6) < 1e-9,
                  "the export holds two layers: the back keeps its picture, the front shows while its note sounds");
            if (layers.size() == 2) {
                const auto exportTo = [&](const char *name, std::vector<tobo::ExportLayer> what) {
                    tobo::ExportSettings s;
                    const juce::File out = outDir.getChildFile(name);
                    out.deleteFile();
                    s.outPath = out.getFullPathName().toStdString();
                    bool started = false;
                    onMsg([&] { started = proc->exporter().start(std::move(what), s); });
                    while (proc->exporter().running())
                        juce::Thread::sleep(50);
                    check(started && proc->exporter().error().isEmpty() && out.getSize() > 10000,
                          juce::String(name) + ": " + juce::String(out.getSize()) + " bytes " + proc->exporter().error());
                    return out;
                };
                const juce::File both = exportTo("x_stack.mp4", layers);
                tobo::ExportLayer back;
                back.take = layers[0].take;
                const juce::File alone = exportTo("x_stack_back.mp4", {back});
                const double before = pictureDifference(both, alone, 0.6), during = pictureDifference(both, alone, 1.5), after = pictureDifference(both, alone, 3.7);
                say("  the stack against its back layer: " + juce::String(before, 2) + " before the front's note, " + juce::String(during, 2) + " during, " +
                    juce::String(after, 2) + " after");
                check(before >= 0 && before < 2.0, "the front layer is not seen before its note");
                check(during > 5.0, "it is seen while its note sounds");
                check(after >= 0 && after < 2.0, "and gone again after");
            }
        }
        onMsg([&] { pb.reset(); });
        int left = 0;
        {
            int index = 0;
            bool keeps = false;
            stage.place(proc->member(), index, left, keeps);
        }
        check(left == 1, "the second sampler leaves the stage: " + juce::String(left) + " left");
    }

    // ---- a click with a still hand
    // The window is handed what a host's window hands it for a real click: the button state is changed first, then the
    // event goes in. No move follows the release (on a real screen none does until the hand moves; a click posted as
    // Windows messages is followed by a "mouse left", which hides what this looks for).
    {
        const auto values = [&] {
            std::vector<double> v;
            for (const tobo::SliderInfo &s : e.sliders())
                v.push_back(e.sliderValue(s.index));
            return v;
        };
        const auto differ = [](const std::vector<double> &a, const std::vector<double> &b) {
            int n = 0;
            for (size_t i = 0; i < a.size() && i < b.size(); ++i)
                if (std::abs(a[i] - b[i]) > 1e-9)
                    ++n;
            return n;
        };
        const juce::Point<float> loop(144.0f, 286.0f);          // the LOOP switch
        const auto send = [&](bool down) {
            using MK = juce::ModifierKeys;
            MK::currentModifiers = MK::currentModifiers.withoutMouseButtons().withFlags(down ? MK::leftButtonModifier : 0);
            if (auto *peer = ed->getPeer())
                peer->handleMouseEvent(juce::MouseInputSource::InputSourceType::mouse, loop, MK::currentModifiers, juce::MouseInputSource::defaultPressure,
                                       juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis());
        };
        const std::vector<double> v0 = values();
        onMsg([&] { send(false); });
        rig.run(0.2, false);
        onMsg([&] { send(true); });
        rig.run(0.15, false);
        onMsg([&] { send(false); });
        rig.run(0.5, false);
        const std::vector<double> v1 = values();
        check(differ(v0, v1) == 1, "a click with a still hand flips the switch: " + juce::String(differ(v0, v1)) + " changed");
        // and a tap shorter than one frame of the panel
        onMsg([&] {
            send(true);
            send(false);
        });
        rig.run(0.5, false);
        check(differ(v0, values()) == 0, "and a tap shorter than a frame flips it back: " + juce::String(differ(v0, values())) + " changed");

        // ---- the About card: a click on the logo opens it, a click beside it closes it, and the panel under it is left alone
        auto *te = dynamic_cast<ToboEditor *>(ed.get());
        const float u = (float)ed->getHeight() / (float)ToboEditor::kPanelH;
        const auto clickAt = [&](juce::Point<float> at) {
            using MK = juce::ModifierKeys;
            const auto put = [&](bool down) {
                MK::currentModifiers = MK::currentModifiers.withoutMouseButtons().withFlags(down ? MK::leftButtonModifier : 0);
                if (auto *peer = ed->getPeer())
                    peer->handleMouseEvent(juce::MouseInputSource::InputSourceType::mouse, at * u, MK::currentModifiers, juce::MouseInputSource::defaultPressure,
                                           juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis());
            };
            onMsg([&] { put(false); });
            rig.run(0.3, false);
            onMsg([&] { put(true); });
            rig.run(0.15, false);
            onMsg([&] { put(false); });
            rig.run(0.3, false);
        };
        const auto shown = [&] {
            bool is = false;
            onMsg([&] { is = te && te->aboutShown(); });
            return is;
        };
        check(te && !shown(), "the About card is closed at first");
        const std::vector<double> a0 = values();
        clickAt({576.0f, 296.0f});
        check(shown(), "a click on the logo opens it");
        shot(ed.get(), outDir.getChildFile("w9_about.png"));
        clickAt({455.0f, 286.0f});                              // (the SPEED switch is under the card there)
        check(shown() && differ(a0, values()) == 0, "a click on the card leaves it open, and the switch under it alone");
        clickAt(loop);
        check(!shown() && differ(a0, values()) == 0, "a click beside the card closes it: " + juce::String(differ(a0, values())) + " changed");
        clickAt({648.0f, 300.0f});
        check(!shown(), "a click beside the logo does not open it");
    }

    // ---- the keyboard, the dock folded, the other page
#if defined(_WIN32)
    {
        const int w0 = ed->getWidth();
        click(ed.get(), ToboEditor::kPanelW + 11, 300);
        rig.run(0.5, false);
        check(ed->getWidth() < w0, "the rail folds the dock: " + juce::String(w0) + " -> " + juce::String(ed->getWidth()));
        shot(ed.get(), outDir.getChildFile("w5_folded.png"));
        click(ed.get(), ToboEditor::kPanelW + 11, 300);
        rig.run(0.3, false);
        check(ed->getWidth() == w0, "and out again");
    }
#endif
    e.setGmem(77, 1);
    rig.run(0.8, false);
    check(ed->getHeight() > 700, "the window grows for the keyboard: " + juce::String(ed->getHeight()));
    shot(ed.get(), outDir.getChildFile("w6_keys.png"));
    e.setGmem(77, 1);
    rig.run(0.5, false);
    e.setGmem(50, 1);
    rig.run(0.8, false);
    shot(ed.get(), outDir.getChildFile("w7_page2.png"));
    e.setGmem(50, 2);
    rig.run(0.3, false);

    // ---- the state, into a second instance
    e.setSliderValue(3, e.sliders()[3].max);
    onMsg([&] { tobo::Stage::get().setLook(proc->member(), 0.4, 2, 1); });
    proc->ui().scope = 1;
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    say("state: " + juce::String((int)state.getSize()) + " bytes");
    {
        std::unique_ptr<ToboProcessor> p2;
        onMsg([&] { p2.reset(new ToboProcessor()); });
        Rig r2(*p2);
        p2->setStateInformation(state.getData(), (int)state.getSize());
        for (int i = 0; i < 100 && p2->engine().gmem(13) == 0 && p2->engine().loadedPath().empty(); ++i)
            r2.run(0.1, false);
        r2.run(0.5, false);
        check(p2->engine().loadedPath() == media.toStdString(), "the second instance loads the same file");
        int diff = 0;
        for (const tobo::SliderInfo &s : e.sliders())
            if (std::abs(e.sliderValue(s.index) - p2->engine().sliderValue(s.index)) > 1e-9)
                ++diff;
        check(diff == 0, "and has the same sliders (" + juce::String(diff) + " differ)");
        const tobo::LayerSettings ls = tobo::Stage::get().settings(p2->member());
        check(std::abs(ls.opacity - 0.4) < 1e-9 && ls.blend == 2 && ls.silent == 1 && p2->ui().scope == 1,
              "and the same place in the stack: opacity " + juce::String(ls.opacity) + ", blend " + juce::String(ls.blend) + ", silent " + juce::String(ls.silent) +
                  ", scope " + juce::String(p2->ui().scope));
        r2.peak = 0;
        r2.run(0.6, false, {{0.05, 0x90, 60, 100}});
        check(r2.peak > 0.001, "and sounds: peak " + juce::String(r2.peak, 4));
        check(p2->engine().gmemName() != e.gmemName(), "with a shared memory of its own");
        onMsg([&] { p2.reset(); });
    }

    onMsg([&] {
        ed.reset();
        proc.reset();
    });
    return bad;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("tobo_plugintest <media file> <output folder> [fast | hold [seconds]] [second=<media file>]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    // (argv is in the system's code page on Windows: names outside it would not come through)
    const juce::StringArray args = juce::JUCEApplicationBase::getCommandLineParameterArray();
    if (args.size() < 2)
        return 2;
    const juce::String media = juce::File::getCurrentWorkingDirectory().getChildFile(args[0]).getFullPathName();
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile(args[1]);
    outDir.createDirectory();
    juce::String second = media;
    for (const juce::String &a : args)
        if (a.startsWith("second="))
            second = juce::File::getCurrentWorkingDirectory().getChildFile(a.fromFirstOccurrenceOf("=", false, false)).getFullPathName();
    const bool fast = args.size() > 2 && args[2] == "fast";
    const double hold = args.size() > 2 && args[2] == "hold" ? (args.size() > 3 ? std::max(1.0, args[3].getDoubleValue()) : 60.0) : 0.0;

    int result = 0;
    juce::Thread::launch([&] {
        result = testBody(media, second, outDir, fast, hold);
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    say(result == 0 ? "ALL OK" : juce::String(result) + " FAILED");
    return result;
}
