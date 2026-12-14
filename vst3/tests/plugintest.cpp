// The plugin without a host: the processor and its window made here, played like a host would, with pictures of the
// window written out, a capture pass and an export.
//   tobo_plugintest <media file> <output folder> [fast | hold [seconds]] [second=<media file of a second sampler>]
#include "plugin/Editor.h"
#include "plugin/Processor.h"
#include "plugin/Shown.h"
#include "plugin/StageWindow.h"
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

// How bright a part of a video file's picture is at a time: the mean of its colours, 0..255 (below 0: no picture). The
// part is given in fractions of the frame.
static double pictureLevel(const juce::File &f, double t, double x0, double y0, double x1, double y1)
{
    constexpr int w = 160, h = 90;
    tobo::VideoSource v;
    if (!v.open(f.getFullPathName().toStdString(), 1, 8 << 20))
        return -1;
    const uint8_t *p = v.frameAt(t, w, h);
    if (!p)
        return -1;
    double sum = 0;
    int n = 0;
    for (int y = (int)(y0 * h); y < (int)(y1 * h); ++y)
        for (int x = (int)(x0 * w); x < (int)(x1 * w); ++x, ++n)
            sum += p[(y * w + x) * 4] + p[(y * w + x) * 4 + 1] + p[(y * w + x) * 4 + 2];
    return n > 0 ? sum / (n * 3.0) : -1;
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

// The box of the window that offers `item`.
static juce::ComboBox *boxWith(juce::Component *root, const juce::String &item)
{
    for (juce::Component *c : root->getChildren()) {
        if (auto *b = dynamic_cast<juce::ComboBox *>(c))
            for (int i = 0; i < b->getNumItems(); ++i)
                if (b->getItemText(i) == item)
                    return b;
        if (juce::ComboBox *b = boxWith(c, item))
            return b;
    }
    return nullptr;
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
    check(proc->getParameters().size() == 144, "144 parameters (the 142 sliders and the two video opacities): " + juce::String(proc->getParameters().size()));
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
        tobo::Stage &stage = tobo::Stage::get();
        const auto exportOne = [&](const char *name, std::shared_ptr<const tobo::Take> t, const tobo::Layout &layout) {
            tobo::ExportLayer one;
            one.take = std::move(t);
            one.layout = layout;
            tobo::ExportSettings s;
            const juce::File out = outDir.getChildFile(name);
            out.deleteFile();
            s.outPath = out.getFullPathName().toStdString();
            bool started = false;
            onMsg([&] { started = proc->exporter().start(std::vector<tobo::ExportLayer>{one}, s); });
            while (proc->exporter().running())
                juce::Thread::sleep(50);
            check(started && proc->exporter().error().isEmpty() && out.getSize() > 10000, juce::String(name) + ": " + juce::String(out.getSize()) + " bytes " + proc->exporter().error());
            return out;
        };

        // ---- the grid of a chord: the columns and rows that were asked for
        {
            const auto grid = [](int n, int cols, int rows) {
                tobo::Layout l;
                l.cols = cols;
                l.rows = rows;
                int c = 0, r = 0;
                l.grid(n, c, r);
                return c * 100 + r;
            };
            check(grid(3, 0, 0) == 202 && grid(3, 3, 0) == 301 && grid(3, 0, 1) == 301 && grid(3, 1, 0) == 103 && grid(5, 0, 2) == 302,
                  "the grid's columns and rows follow what was chosen");
            check(grid(3, 2, 1) == 202 && grid(5, 4, 4) == 404 && grid(1, 0, 0) == 101, "it grows downwards rather than leave a picture out, and keeps the cells that were asked for");
            tobo::Layout wild;
            wild.x = 9;
            wild.scale = 0;
            wild.pivot = 7;
            wild.cols = 99;
            wild = wild.limited();
            check(wild.x == 1 && wild.scale == 0.1 && wild.pivot == 0 && wild.cols == 16, "a layout out of range is brought within it");
        }
        tobo::Layout row;
        row.cols = 3;
        row.rows = 1;
        onMsg([&] { stage.setLayout(proc->member(), row); });
        rig.run(0.5, false, {{0.0, 0x90, 60, 100}, {0.1, 0x90, 64, 100}, {0.2, 0x90, 67, 100}});
        shot(ed.get(), outDir.getChildFile("w4c_row.png"));
        rig.run(0.3, false, {{0.0, 0x80, 60, 0}, {0.0, 0x80, 64, 0}, {0.0, 0x80, 67, 0}});
        if (take3) {
            // (three pictures side by side are a third as high as the frame: a band across its middle)
            const juce::File out = exportOne("x_three_row.mp4", take3, row);
            const double top = pictureLevel(out, 2.0, 0.05, 0.02, 0.95, 0.25), mid = pictureLevel(out, 2.0, 0.05, 0.4, 0.95, 0.6);
            const double top4 = pictureLevel(outDir.getChildFile("x_three.mp4"), 2.0, 0.05, 0.02, 0.45, 0.25);
            say("  three in a row: " + juce::String(top, 2) + " above the row, " + juce::String(mid, 2) + " in it; " + juce::String(top4, 2) + " there in the grid of four");
            check(top >= 0 && top < 6.0 && mid > 20.0 && top4 > 20.0, "three columns and one row put the chord in one row");
        }
        onMsg([&] { stage.setLayout(proc->member(), tobo::Layout{}); });
        e.setGmem(75, 1);
        rig.run(0.5, false);

        // ---- the dock's GRID row turns the grid on by itself: it holds the video tracks, and the columns and rows
        // can be chosen once there is a grid
        {
            juce::ComboBox *tracks = nullptr, *cols = nullptr;
            bool asleep = false, awake = false;
            onMsg([&] {
                tracks = boxWith(ed.get(), "2 tracks");
                cols = boxWith(ed.get(), "Auto cols");
                asleep = tracks && cols && tracks->getSelectedId() == 1 && !cols->isEnabled();
                if (tracks)
                    tracks->setSelectedId(4, juce::sendNotificationSync);
            });
            rig.run(0.5, false, {{0.0, 0x90, 60, 100}, {0.1, 0x90, 64, 100}, {0.2, 0x90, 67, 100}});
            onMsg([&] { awake = cols && cols->isEnabled(); });
            const auto st4 = proc->monitor().status();
            check(asleep && awake && e.readVar("vid_n") == 4 && st4.n == 4 && st4.mode == 2,
                  "the dock's GRID box sets the video tracks: " + juce::String(e.readVar("vid_n")) + " tracks, " + juce::String(st4.n) + " pictures, mode " + juce::String(st4.mode));
            shot(ed.get(), outDir.getChildFile("w4d_tracks.png"));
            rig.run(0.3, false, {{0.0, 0x80, 60, 0}, {0.0, 0x80, 64, 0}, {0.0, 0x80, 67, 0}});
            onMsg([&] {
                if (tracks)
                    tracks->setSelectedId(1, juce::sendNotificationSync);
            });
            rig.run(0.5, false);
            check(e.readVar("vid_n") == 1 && proc->monitor().status().n == 1, "and Off is one picture again");
        }

        // ---- the layout: a picture half the size at the right, and NOTE TURN's flip about the frame's middle
        {
            int turnSlider = -1;
            for (const tobo::SliderInfo &s : e.sliders())
                if (juce::String::fromUTF8(s.name.c_str()).containsIgnoreCase("Video Turn"))
                    turnSlider = s.index;
            check(turnSlider >= 0, "the sampler has its NOTE TURN");
            // the hand on the monitor: a drag moves the picture, the wheel sizes it, a double click puts it back
            rig.run(0.5, false, {{0.0, 0x90, 60, 100}});
            {
                MonitorView *mv = nullptr;
                tobo::Layout dragged, wheeled, back;
                onMsg([&] {
                    std::function<void(juce::Component *)> find = [&](juce::Component *c) {
                        if (auto *m = dynamic_cast<MonitorView *>(c))
                            mv = m;
                        for (juce::Component *k : c->getChildren())
                            find(k);
                    };
                    find(ed.get());
                    if (!mv)
                        return;
                    const auto ev = [&](float x, float y, bool moved) {
                        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {x, y}, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                mv, mv, juce::Time::getCurrentTime(), {100.0f, 100.0f}, juce::Time::getCurrentTime(), 1, moved);
                    };
                    const float w = (float)mv->getWidth(), h = (float)mv->getHeight();
                    mv->mouseDown(ev(100.0f, 100.0f, false));
                    mv->mouseDrag(ev(100.0f + w * 0.25f, 100.0f - h * 0.125f, true));
                    mv->mouseUp(ev(100.0f + w * 0.25f, 100.0f - h * 0.125f, true));
                    dragged = stage.settings(proc->member()).layout;
                    juce::MouseWheelDetails wheel;
                    wheel.deltaX = 0;
                    wheel.deltaY = -0.5f;
                    wheel.isReversed = wheel.isSmooth = wheel.isInertial = false;
                    mv->mouseWheelMove(ev(100.0f, 100.0f, false), wheel);
                    wheeled = stage.settings(proc->member()).layout;
                    mv->mouseDoubleClick(ev(100.0f, 100.0f, false));
                    back = stage.settings(proc->member()).layout;
                });
                check(mv != nullptr, "the dock has its monitor");
                check(std::abs(dragged.x - 0.25) < 0.02 && std::abs(dragged.y + 0.125) < 0.02 && dragged.scale == 1,
                      "a drag on the monitor moves the picture: " + juce::String(dragged.x, 3) + ", " + juce::String(dragged.y, 3));
                check(wheeled.scale > 0.6 && wheeled.scale < 0.9 && wheeled.x == dragged.x, "the wheel makes it smaller: " + juce::String(wheeled.scale, 2));
                check(back == tobo::Layout{}, "and a double click puts it back");
            }
            rig.run(0.3, false, {{0.0, 0x80, 60, 0}});

            tobo::Layout lay;
            lay.x = 0.25;
            lay.scale = 0.5;
            if (turnSlider >= 0)
                e.setSliderValue(turnSlider, 1);
            onMsg([&] { stage.setLayout(proc->member(), lay); });
            rig.run(0.5, false, {{0.0, 0x90, 60, 100}});
            shot(ed.get(), outDir.getChildFile("w4d_layout.png"));
            rig.run(0.3, false, {{0.0, 0x80, 60, 0}});
            onMsg([&] { proc->capture().arm(); });
            rig.run(0.4, false);
            rig.head.t = 0.0;
            rig.run(3.0, true, {{0.25, 0x90, 60, 100}, {1.25, 0x80, 60, 0}, {1.75, 0x90, 62, 100}, {2.75, 0x80, 62, 0}}, !fast);
            const auto take2 = finishedTake(rig, *proc, said);
            check(take2 != nullptr, "a take of two notes: " + said);
            if (take2) {
                const auto sides = [&](const juce::File &f, double t, double &l, double &r, double &edge) {
                    l = pictureLevel(f, t, 0.05, 0.3, 0.45, 0.7);
                    r = pictureLevel(f, t, 0.55, 0.3, 0.95, 0.7);
                    edge = pictureLevel(f, t, 0.05, 0.02, 0.95, 0.2);
                };
                double l1, r1, e1, l2, r2, e2;
                const juce::File own = exportOne("x_layout_own.mp4", take2, lay);
                sides(own, 0.8, l1, r1, e1);
                sides(own, 2.3, l2, r2, e2);
                say("  half size at the right: left " + juce::String(l1, 2) + ", right " + juce::String(r1, 2) + ", above " + juce::String(e1, 2) + "; the next note: left " +
                    juce::String(l2, 2) + ", right " + juce::String(r2, 2));
                check(l1 >= 0 && l1 < 6.0 && r1 > 20.0 && e1 < 6.0, "the picture is moved and made smaller");
                check(l2 >= 0 && l2 < 6.0 && r2 > 20.0, "a flip about its own middle leaves it where it is");
                lay.pivot = 1;
                const juce::File frame = exportOne("x_layout_frame.mp4", take2, lay);
                sides(frame, 0.8, l1, r1, e1);
                sides(frame, 2.3, l2, r2, e2);
                say("  flipped about the frame's middle: left " + juce::String(l1, 2) + ", right " + juce::String(r1, 2) + "; the next note: left " + juce::String(l2, 2) +
                    ", right " + juce::String(r2, 2));
                check(std::min(l1, r1) >= 0 && std::min(l1, r1) < 6.0 && std::max(l1, r1) > 20.0 && std::min(l2, r2) < 6.0 && std::max(l2, r2) > 20.0 && (l1 > r1) != (l2 > r2),
                      "a flip about the frame's middle takes it to the other side with every note");
            }
            if (turnSlider >= 0)
                e.setSliderValue(turnSlider, 0);
            onMsg([&] { stage.setLayout(proc->member(), tobo::Layout{}); });
            rig.run(0.5, false);
        }

        // ---- the opacities as the host automates them: this sampler's and the whole picture's
        {
            juce::AudioProcessorParameter *op = proc->opacityParam(), *ma = proc->masterParam();
            check(op && ma && op->getValue() == 1.0f && ma->getValue() == 1.0f, "the two opacities are parameters, and full to begin with");
            const auto set = [&](float o, float m) {
                onMsg([&] {
                    op->setValueNotifyingHost(o);
                    ma->setValueNotifyingHost(m);
                });
            };
            set(0.5f, 0.25f);
            tobo::LayerSettings ls = stage.settings(proc->member());
            check(std::abs(ls.opacity - 0.5) < 1e-6 && std::abs(ls.master - 0.25) < 1e-6, "the stage has what the host set: " + juce::String(ls.opacity) + ", " + juce::String(ls.master));
            onMsg([&] { stage.setLook(proc->member(), 0.8, 0, 0); });
            check(std::abs(op->getValue() - 0.8f) < 1e-6f, "and the host what the stage set");
            {
                // (a take as a capture leaves it: the opacity went down a line, the master stood still)
                tobo::Take t;
                t.look = {1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f};
                t.lookK0 = 120;
                t.opacityMoves = true;
                const double hz = tobo::kRecHz;
                check(std::abs(t.lookAt(120 / hz, 0, 0.3) - 1.0) < 1e-6 && std::abs(t.lookAt(120.5 / hz, 0, 0.3) - 0.75) < 1e-6 && t.lookAt(0.0, 0, 0.3) == 1.0 &&
                          t.lookAt(99.0, 0, 0.3) == 0.0 && t.lookAt(120 / hz, 1, 0.3) == 0.3,
                      "a take tells an opacity that moved, and leaves one that stood still to the stage");
            }
            set(1.0f, 1.0f);
            rig.run(0.5, false, {{0.0, 0x90, 60, 100}});
            set(1.0f, 0.5f);
            rig.run(0.5, false);
            shot(ed.get(), outDir.getChildFile("w4e_master.png"));
#if defined(_WIN32)
            // the MASTER slider of the dock is the parameter's hand
            set(1.0f, 1.0f);
            rig.run(0.3, false);
            click(ed.get(), ToboEditor::kPanelW + ToboEditor::kRailW + 12 + 222 + 39, 314);
            rig.run(0.4, false);
            check(ma->getValue() > 0.3f && ma->getValue() < 0.7f && op->getValue() == 1.0f, "a click in the middle of MASTER halves the whole picture: " + juce::String(ma->getValue(), 2));
#endif
            set(1.0f, 1.0f);
            rig.run(0.3, false, {{0.0, 0x80, 60, 0}});

            // a pass in four parts: all of it, this sampler at half, the whole picture at half, the whole picture gone
            onMsg([&] { proc->capture().arm(); });
            rig.run(0.4, false);
            rig.head.t = 0.0;
            const std::vector<Ev> song = {{0.1, 0x90, 60, 100}, {3.9, 0x80, 60, 0}};
            rig.run(1.0, true, song, !fast);
            set(0.5f, 1.0f);
            rig.run(1.0, true, song, !fast);
            set(1.0f, 0.5f);
            rig.run(1.0, true, song, !fast);
            set(1.0f, 0.0f);
            rig.run(1.0, true, song, !fast);
            const auto moved = finishedTake(rig, *proc, said);
            set(1.0f, 1.0f);                // (what stands at the export is not what the pass had)
            check(moved != nullptr && moved->opacityMoves && moved->masterMoves, "a take of a pass with the opacities automated: " + said);
            if (moved) {
                std::vector<tobo::ExportLayer> layers;
                onMsg([&] { stage.exportLayers(layers); });
                check(layers.size() == 1 && layers[0].take == moved && layers[0].opacity == 1.0 && layers[0].master == 1.0, "the stage hands it to the export");
                tobo::ExportSettings s;
                const juce::File out = outDir.getChildFile("x_fade.mp4");
                out.deleteFile();
                s.outPath = out.getFullPathName().toStdString();
                bool started = false;
                onMsg([&] { started = proc->exporter().start(layers, s); });
                while (proc->exporter().running())
                    juce::Thread::sleep(50);
                check(started && proc->exporter().error().isEmpty() && out.getSize() > 10000, "x_fade.mp4: " + juce::String(out.getSize()) + " bytes " + proc->exporter().error());
                const double full = pictureLevel(out, 0.6, 0.05, 0.05, 0.95, 0.95), own = pictureLevel(out, 1.6, 0.05, 0.05, 0.95, 0.95),
                             all = pictureLevel(out, 2.6, 0.05, 0.05, 0.95, 0.95), gone = pictureLevel(out, 3.6, 0.05, 0.05, 0.95, 0.95);
                say("  the picture through the pass: " + juce::String(full, 2) + " full, " + juce::String(own, 2) + " with its own opacity at half, " + juce::String(all, 2) +
                    " with the master at half, " + juce::String(gone, 2) + " with the master at nothing");
                check(full > 20.0 && own > full * 0.4 && own < full * 0.6, "the export follows the sampler's opacity as the host moved it");
                check(all > full * 0.4 && all < full * 0.6 && gone >= 0 && gone < 3.0, "and the whole picture's, down to black");
            }
            if (take3) {
                // an opacity nobody moved during the pass is the one that stands at the export
                tobo::ExportLayer dim;
                dim.take = take3;
                dim.opacity = 0.5;
                dim.master = 0.5;
                tobo::ExportSettings s;
                const juce::File out = outDir.getChildFile("x_three_dim.mp4");
                out.deleteFile();
                s.outPath = out.getFullPathName().toStdString();
                bool started = false;
                onMsg([&] { started = proc->exporter().start(std::vector<tobo::ExportLayer>{dim}, s); });
                while (proc->exporter().running())
                    juce::Thread::sleep(50);
                const double lit = pictureLevel(outDir.getChildFile("x_three.mp4"), 2.0, 0.05, 0.05, 0.95, 0.95), dimmed = pictureLevel(out, 2.0, 0.05, 0.05, 0.95, 0.95);
                say("  the chord at " + juce::String(lit, 2) + ", and at half of a half " + juce::String(dimmed, 2));
                check(started && lit > 20.0 && dimmed > lit * 0.18 && dimmed < lit * 0.32, "opacities that stood still are exported as they stand");
            }
            rig.run(0.3, false);
        }

        // ---- a second sampler in the host: one stack of both, captured and exported together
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
            {
                // ---- the size of the picture is the whole stack's: chosen in one sampler's dock, it is every sampler's
                const juce::Image wide = proc->monitor().image();
                onMsg([&] {
                    if (juce::ComboBox *size = boxWith(ed.get(), "Source size"))
                        size->setSelectedId(5, juce::sendNotificationSync);
                });
                runBoth(rig, rb, 0.6, false);
                const juce::Image square = proc->monitor().image();
                juce::MemoryBlock other;
                pb->getStateInformation(other);
                const std::string saved((const char *)other.getData(), other.getSize());
                check(stage.frame().size == 4 && wide.isValid() && wide.getWidth() > wide.getHeight() && square.isValid() && square.getWidth() == square.getHeight(),
                      "SIZE in the dock is the stage's frame, and the picture takes its shape: " + juce::String(wide.getWidth()) + " x " + juce::String(wide.getHeight()) + ", then " +
                          juce::String(square.getWidth()) + " x " + juce::String(square.getHeight()));
                check(saved.find("xsize=\"4\"") != std::string::npos, "and the other sampler saves it too");
                shot(ed.get(), outDir.getChildFile("w8b_square.png"));
                onMsg([&] {
                    if (juce::ComboBox *size = boxWith(ed.get(), "Source size"))
                        size->setSelectedId(1, juce::sendNotificationSync);
                });
                runBoth(rig, rb, 0.4, false);
                check(stage.frame().size == 0 && proc->monitor().image().getWidth() > proc->monitor().image().getHeight(), "Source size is the bottom picture's shape again");
            }
#if defined(_WIN32)
            const int dock = ToboEditor::kPanelW + ToboEditor::kRailW;
            click(ed.get(), dock + 12 + 178 + 38, 21);
            runBoth(rig, rb, 0.6, false);
            check(proc->ui().scope == 1 && proc->monitor().status().samplers == 1,
                  "THIS ONE shows this sampler alone: scope " + juce::String(proc->ui().scope) + ", " + juce::String(proc->monitor().status().samplers) + " shown");
            {
                // (alone, its own opacity still counts: the front sampler's is 0.6)
                std::vector<tobo::LiveLayer> one;
                stage.live(one, &pb->member());
                check(one.size() == 1 && std::abs(one[0].opacity - 0.6) < 1e-9 && !one[0].hide && one[0].blend == 0,
                      "a sampler shown alone keeps its opacity, and nothing of the stack's blend or hiding");
            }
            shot(ed.get(), outDir.getChildFile("w9_alone.png"));
            {
                // (and its place and look in the stack can still be set from here)
                bool lit = false;
                onMsg([&] {
                    juce::ComboBox *blend = boxWith(ed.get(), "Multiply"), *silent = boxWith(ed.get(), "Keep picture");
                    lit = blend && silent && blend->isEnabled() && silent->isEnabled();
                });
                click(ed.get(), dock + VideoDock::kWidth - 12 - 56 + 13, 291);
                runBoth(rig, rb, 0.4, false);
                places();
                const bool up = ia == 1 && ib == 0;
                click(ed.get(), dock + VideoDock::kWidth - 12 - 26 + 13, 291);
                runBoth(rig, rb, 0.4, false);
                places();
                check(lit && up && ia == 0 && ib == 1 && proc->ui().scope == 1, "shown alone, the stack's controls still work: BLEND and SILENT are lit, and the buttons move the layer");
            }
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
            click(ed.get(), dock + VideoDock::kWidth - 12 - 56 - 6 - 33, 291);
            runBoth(rig, rb, 0.4, false);
            places();
            check(ia == 1 && ib == 0, "REVERSE turns the stack over");
#endif
            onMsg([&] { stage.reverse(); });
            places();
            const bool turned = ia == 0 && ib == 1;
            onMsg([&] { stage.reverse(); });
            places();
            check(turned == (ia == 1 && ib == 0) && n == 2, "the stack reversed is the stack the other way up");
            if (ia != 0)
                onMsg([&] { stage.reverse(); });
            places();
            {
                // ---- the compositor: one window for every sampler, to pick, move and size their pictures by hand
                const uint64_t ua = proc->member().uid, ub = pb->member().uid;
                std::unique_ptr<StageView> view;
                onMsg([&] {
                    view.reset(new StageView());
                    view->setSize(1180, 640);
                    view->addToDesktop(0);
                    view->setTopLeftPosition(60, 60);
                    view->setVisible(true);
                });
                runBoth(rig, rb, 1.0, false);
                std::vector<StageRow> rows;
                uint64_t sel = 0;
                juce::Rectangle<float> area;
                tobo::Layout lb;
                const auto look = [&] {
                    onMsg([&] {
                        view->refreshRows();
                        rows = view->rows();
                        sel = view->selected();
                        area = view->picture().frameArea();
                        lb = stage.settings(pb->member()).layout;
                    });
                };
                const auto mouse = [](juce::Component &c, juce::Point<float> at, juce::Point<float> from, bool dragged) {
                    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f,
                                            0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, dragged);
                };
                // (the component is handed what the window would hand it; the real mouse is left alone)
                const auto drag = [&](juce::Component &c, juce::Point<float> from, juce::Point<float> to) {
                    onMsg([&] {
                        c.mouseDown(mouse(c, from, from, false));
                        if (from != to) {
                            c.mouseDrag(mouse(c, (from + to) * 0.5f, from, true));
                            c.mouseDrag(mouse(c, to, from, true));
                        }
                        c.mouseUp(mouse(c, to, from, from != to));
                    });
                };
                look();
                check(rows.size() == 2 && rows[0].uid == ua && rows[1].uid == ub && rows[0].name == juce::File(media).getFileName() &&
                          rows[1].name == juce::File(second).getFileName() && rows[0].showing && rows[1].showing && !area.isEmpty(),
                      "the compositor lists both samplers by their files, and both are in the frame: " + juce::String((int)rows.size()));
                check(sel == ub, "the front one is the picked one to begin with");
                shot(view.get(), outDir.getChildFile("c1_compositor.png"));
                if (rows.size() == 2 && !area.isEmpty()) {
                    // a drag moves the picture under it (the front one)
                    drag(view->picture(), area.getCentre(), area.getCentre() + juce::Point<float>(0.1f * area.getWidth(), -0.05f * area.getHeight()));
                    look();
                    check(sel == ub && std::abs(lb.x - 0.1) < 0.004 && std::abs(lb.y + 0.05) < 0.004 && lb.scale == 1.0,
                          "a drag on the picture moves the front sampler: " + juce::String(lb.x, 3) + ", " + juce::String(lb.y, 3));

                    // a corner of the picked one sizes it; the corner across stays
                    const juce::Rectangle<float> was = rows[1].box;
                    juce::Point<float> grip, corner, across;
                    onMsg([&] {
                        const juce::Rectangle<float> b = view->picture().boxInView(rows[1]);
                        grip = view->picture().handle(rows[1], 2);
                        corner = b.getBottomRight();
                        across = b.getTopLeft();
                    });
                    drag(view->picture(), grip, grip + (across - corner) * 0.5f);
                    look();
                    const juce::Rectangle<float> now = rows[1].box;
                    check(std::abs(lb.scale - 0.5) < 0.011 && std::abs(now.getX() - was.getX()) < 0.006 && std::abs(now.getY() - was.getY()) < 0.006 &&
                              std::abs(now.getWidth() - was.getWidth() * 0.5f) < 0.012,
                          "a drag on its bottom right corner halves it, and the top left corner stays: SIZE " + juce::String(lb.scale, 2) + ", the corner " +
                              juce::String(now.getX(), 3) + ", " + juce::String(now.getY(), 3) + " (was " + juce::String(was.getX(), 3) + ", " + juce::String(was.getY(), 3) + ")");
                    runBoth(rig, rb, 0.5, false);
                    shot(view.get(), outDir.getChildFile("c2_placed.png"));

                    // a click where only the back one is picks that one
                    const juce::Point<float> low(area.getX() + 0.97f * area.getWidth(), area.getY() + 0.97f * area.getHeight());
                    drag(view->picture(), low, low);
                    look();
                    check(sel == ua, "a click on the back sampler's picture picks it");

                    // the wheel sizes the picked one; a double click puts a picture back
                    const juce::Point<float> mid = now.getCentre() * juce::Point<float>(area.getWidth(), area.getHeight()) + area.getPosition();
                    drag(view->picture(), mid, mid);
                    look();
                    const bool again = sel == ub;
                    onMsg([&] {
                        juce::MouseWheelDetails w;
                        w.deltaX = 0.0f;
                        w.deltaY = 0.5f;
                        w.isReversed = false;
                        w.isSmooth = false;
                        w.isInertial = false;
                        view->picture().mouseWheelMove(mouse(view->picture(), mid, mid, false), w);
                    });
                    look();
                    const double wheeled = lb.scale;
                    onMsg([&] { view->picture().mouseDoubleClick(mouse(view->picture(), mid, mid, false)); });
                    look();
                    check(again && wheeled > 0.6 && wheeled < 0.75 && lb == tobo::Layout{},
                          "a click on the front one picks it again, the wheel sizes it (" + juce::String(wheeled, 2) + "), a double click puts it back");

                    // the list: the front at the top; a drag gives a sampler another place
                    const float rowH = (float)StageList::kRowH;
                    drag(view->list(), {40.0f, rowH * 0.5f}, {40.0f, rowH * 1.5f});
                    places();
                    const bool sunk = ia == 1 && ib == 0;
                    drag(view->list(), {40.0f, rowH * 1.5f}, {40.0f, rowH * 0.5f});
                    places();
                    look();
                    check(sunk && ia == 0 && ib == 1 && sel == ub, "a drag down the list sends the front sampler to the back, and a drag up brings it back");

                    // the settings beside the picture are the picked sampler's
                    std::vector<juce::Slider *> sliders;
                    onMsg([&] {
                        for (juce::Component *c : view->getChildren())
                            if (auto *s = dynamic_cast<juce::Slider *>(c))
                                sliders.push_back(s);
                        if (juce::ComboBox *blend = boxWith(view.get(), "Multiply"))
                            blend->setSelectedId(2, juce::sendNotificationSync);
                        if (sliders.size() == 2) {
                            sliders[0]->setValue(40.0, juce::sendNotificationSync);
                            sliders[1]->setValue(50.0, juce::sendNotificationSync);
                        }
                    });
                    runBoth(rig, rb, 0.3, false);
                    int blendA = -1, blendB = -1;
                    onMsg([&] {
                        blendA = stage.settings(proc->member()).blend;
                        blendB = stage.settings(pb->member()).blend;
                    });
                    check(blendA == 0 && blendB == 1 && std::abs(pb->opacityParam()->getValue() - 0.4f) < 0.01f && proc->opacityParam()->getValue() == 1.0f,
                          "BLEND and OPACITY there set the picked sampler's: blend " + juce::String(blendB) + ", opacity " + juce::String(pb->opacityParam()->getValue(), 2));
                    check(std::abs(proc->masterParam()->getValue() - 0.5f) < 0.01f && pb->masterParam()->getValue() == 1.0f,
                          "MASTER there is the whole picture's: the back sampler says it (" + juce::String(proc->masterParam()->getValue(), 2) + "), the others stand at 100%");
                    onMsg([&] {
                        if (sliders.size() == 2)
                            sliders[1]->setValue(100.0, juce::sendNotificationSync);
                        stage.setLook(pb->member(), 0.6, 0, 0);
                    });
                    runBoth(rig, rb, 0.3, false);

                    // the picked one's note ends and its picture goes: a drag in its outline still moves it, a click picks the one seen there
                    runBoth(rig, rb, 1.5, false, {}, {{0.0, 0x80, 64, 0}});
                    look();
                    const bool gone = sel == ub && !rows[1].showing && rows[0].showing;
                    drag(view->picture(), area.getCentre(), area.getCentre() + juce::Point<float>(-0.2f * area.getWidth(), 0.1f * area.getHeight()));
                    look();
                    const bool carried = sel == ub && std::abs(lb.x + 0.2) < 0.004 && std::abs(lb.y - 0.1) < 0.004;
                    drag(view->picture(), area.getCentre(), area.getCentre());
                    look();
                    check(gone && carried && sel == ua, "a picked sampler that shows nothing is still moved by a drag in its outline, and a click picks the one seen there");
                    onMsg([&] { stage.setLayout(pb->member(), tobo::Layout{}); });

                    // a chord in a row of three cells: its outline is the whole area, but only its pictures are it to a click
                    onMsg([&] {
                        pb->setVideoTracks(3);
                        tobo::Layout three;
                        three.cols = 3;
                        three.rows = 1;
                        stage.setLayout(pb->member(), three);
                    });
                    runBoth(rig, rb, 1.2, false, {}, {{0.1, 0x90, 64, 100}, {0.1, 0x90, 67, 100}, {0.1, 0x90, 71, 100}});
                    look();
                    const std::vector<juce::Rectangle<float>> cells = rows[1].painted;
                    const juce::Rectangle<float> whole = rows[1].box;
                    const auto inView = [&](juce::Point<float> p) { return juce::Point<float>(area.getX() + p.x * area.getWidth(), area.getY() + p.y * area.getHeight()); };
                    const juce::Point<float> empty(whole.getCentreX(), whole.getY() + 0.04f);
                    bool bare = cells.size() == 3 && whole.contains(empty);
                    for (const juce::Rectangle<float> &c : cells)
                        bare = bare && !c.contains(empty) && whole.contains(c) && c.getHeight() < whole.getHeight() * 0.6f;
                    say("  the chord's pictures: " + juce::String((int)cells.size()) + (cells.empty() ? juce::String() : ", the first " + cells[0].toString()) + " in " + whole.toString());
                    shot(view.get(), outDir.getChildFile("c3_grid.png"));
                    if (bare) {
                        drag(view->picture(), inView(cells[1].getCentre()), inView(cells[1].getCentre()));
                        look();
                        const bool on = sel == ub;
                        drag(view->picture(), inView(empty), inView(empty));
                        look();
                        const bool off = sel == ua;
                        drag(view->picture(), inView(cells[2].getCentre()), inView(cells[2].getCentre()) + juce::Point<float>(0.0f, 0.1f * area.getHeight()));
                        look();
                        check(on && off && sel == ub && std::abs(lb.y - 0.1) < 0.004,
                              "a chord's grid is picked and moved by its pictures; a click on the empty part of its area picks what is seen there");
                    } else {
                        check(false, "a chord in a row of three paints three pictures that leave part of its area empty");
                    }
                    onMsg([&] {
                        pb->setVideoTracks(1);
                        stage.setLayout(pb->member(), tobo::Layout{});
                    });
                    runBoth(rig, rb, 1.5, false, {}, {{0.0, 0x80, 64, 0}, {0.0, 0x80, 67, 0}, {0.0, 0x80, 71, 0}});
                }
                // POP OUT in a dock opens the one window, with that dock's sampler picked
                bool open = false, closed = false;
                uint64_t popped = 0;
                onMsg([&] {
                    proc->showCompositor();
                    open = proc->compositorShown() && pb->compositorShown();
                    popped = view->selected();
                    StageWindow::close();
                    closed = !proc->compositorShown();
                });
                check(open && closed && popped == ua, "POP OUT opens the one compositor for every sampler, with its own sampler picked");
                onMsg([&] { view.reset(); });
            }
            runBoth(rig, rb, 0.5, false, {{0.0, 0x80, 60, 0}}, {{0.0, 0x80, 64, 0}});

            {
                // ---- the song stops: what was on the screen stays there, to be laid out
                const auto front = [&] {
                    std::vector<tobo::LiveLayer> at;
                    stage.live(at, nullptr);
                    return at.size() == 2 && at[1].hide && at[1].shown().slot[0].head >= 0;
                };
                const bool silent = !front();
                rig.head.t = 0.0;
                runBoth(rig, rb, 1.0, true, {{0.1, 0x90, 60, 100}}, {{0.1, 0x90, 64, 100}}, !fast);
                const bool during = front();
                runBoth(rig, rb, 1.5, false, {{0.0, 0x80, 60, 0}}, {{0.0, 0x80, 64, 0}});
                const bool stopped = front();
                runBoth(rig, rb, 0.4, true, {}, {}, !fast);
                const bool running = front();
                runBoth(rig, rb, 0.4, false);
                check(silent && during && stopped && !running && !front(),
                      "the song stops: the front sampler's picture stays as it was, though its note has ended, until the song runs again");
            }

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
            tobo::Layout corner;
            corner.x = -0.25;
            corner.y = 0.25;
            corner.scale = 0.5;
            std::vector<tobo::ExportLayer> placed;
            onMsg([&] {
                stage.setLayout(pb->member(), corner);
                stage.exportLayers(placed);
            });
            check(placed.size() == 2 && placed[0].layout == tobo::Layout{} && placed[1].layout == corner, "each layer of the export has its own layout");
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
    onMsg([&] {
        tobo::Stage::get().setLook(proc->member(), 0.4, 2, 1);
        tobo::Stage::get().setMaster(proc->member(), 0.7);
    });
    tobo::Layout kept;
    kept.x = 0.25;
    kept.y = -0.1;
    kept.scale = 0.5;
    kept.pivot = 1;
    kept.cols = 3;
    kept.rows = 2;
    onMsg([&] { tobo::Stage::get().setLayout(proc->member(), kept); });
    proc->ui().scope = 1;
    tobo::Stage::get().setFrame(tobo::Frame{3, 4}, false);
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    tobo::Stage::get().setFrame(tobo::Frame{}, false);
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
        check(std::abs(ls.opacity - 0.4) < 1e-9 && std::abs(ls.master - 0.7) < 1e-9 && ls.blend == 2 && ls.silent == 1 && p2->ui().scope == 1,
              "and the same place in the stack: opacity " + juce::String(ls.opacity) + ", master " + juce::String(ls.master) + ", blend " + juce::String(ls.blend) +
                  ", silent " + juce::String(ls.silent) + ", scope " + juce::String(p2->ui().scope));
        check(std::abs(p2->opacityParam()->getValue() - 0.4f) < 1e-6f && std::abs(p2->masterParam()->getValue() - 0.7f) < 1e-6f, "which its two opacity parameters tell the host");
        const tobo::Frame fr = tobo::Stage::get().frame();
        check(fr.size == 3 && fr.fps == 4, "and the stage has the frame it was saved with: size " + juce::String(fr.size) + ", rate " + juce::String(fr.fps));
        check(ls.layout == kept, "and the same layout: " + juce::String(ls.layout.x) + ", " + juce::String(ls.layout.y) + ", size " + juce::String(ls.layout.scale) + ", pivot " +
                                     juce::String(ls.layout.pivot) + ", " + juce::String(ls.layout.cols) + " x " + juce::String(ls.layout.rows));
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

// ---------------------------------------------------------------- many samplers, no window: what a full Live Set costs
//   tobo_plugintest <media> <out folder> soak [count] [seconds] [second=<media of every other sampler>]
// Each sampler plays chords on a thread of its own, by the clock. Printed every 5 s: the memory, the processor time,
// the longest wait of the message thread, the longest block, and what the samplers told the host.

struct HostEar : juce::AudioProcessorListener {
    std::atomic<int> values{0}, gestures{0}, changes{0};
    void audioProcessorParameterChanged(juce::AudioProcessor *, int, float) override { ++values; }
    void audioProcessorChanged(juce::AudioProcessor *, const ChangeDetails &) override { ++changes; }
    void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor *, int) override { ++gestures; }
    void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor *, int) override {}
};

struct Beat : juce::Timer {
    double last = 0;
    std::atomic<double> worst{0};
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (last > 0)
            worst = std::max(worst.load(), now - last);
        last = now;
    }
};

#if defined(_WIN32)
#include <psapi.h>
static double privateMb()
{
    PROCESS_MEMORY_COUNTERS_EX pm{};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm));
    return (double)pm.PrivateUsage / (1024.0 * 1024.0);
}
static double cpuSeconds()
{
    FILETIME c, e, k, u;
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    const auto v = [](const FILETIME &f) { return (double)(((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime) * 1e-7; };
    return v(k) + v(u);
}
#else
static double privateMb() { return 0; }
static double cpuSeconds() { return 0; }
#endif

static int soakBody(const juce::String &media, const juce::String &second, int count, double seconds, int lookers)
{
    std::vector<std::unique_ptr<ToboProcessor>> procs;
    std::vector<std::unique_ptr<Rig>> rigs;
    HostEar ear;
    Beat beat;
    say("start: " + juce::String(privateMb(), 0) + " MB");
    onMsg([&] {
        for (int i = 0; i < count; ++i) {
            procs.emplace_back(new ToboProcessor());
            procs.back()->addListener(&ear);
        }
        beat.startTimer(10);
    });
    for (auto &p : procs) {
        if (!p->engine().isLoaded()) {
            say("the JSFX did not load: " + p->loadError());
            return 1;
        }
        rigs.emplace_back(new Rig(*p));
    }
    say(juce::String(count) + " samplers made: " + juce::String(privateMb(), 0) + " MB");

    // ---- the files in (every sampler on a thread of its own, as a host with one track each)
    const double l0 = juce::Time::getMillisecondCounterHiRes(), c0 = cpuSeconds();
    {
        std::vector<std::thread> ts;
        for (int i = 0; i < count; ++i)
            ts.emplace_back([&, i] {
                tobo::Engine &e = procs[(size_t)i]->engine();
                e.requestLoad((i % 2 ? second : media).toStdString());
                for (int k = 0; k < 3000 && e.readVar("smp_ok") < 1; ++k)
                    rigs[(size_t)i]->run(0.1, false);
            });
        for (auto &t : ts)
            t.join();
    }
    say("loaded in " + juce::String((juce::Time::getMillisecondCounterHiRes() - l0) / 1000.0, 1) + " s (" + juce::String(cpuSeconds() - c0, 1) +
        " s of processor time): " + juce::String(privateMb(), 0) + " MB, message thread waited at most " + juce::String(beat.worst.load(), 0) + " ms");
    beat.worst = 0;
    ear.values = 0; ear.gestures = 0; ear.changes = 0;
    // (as many monitors looking at the whole stage as asked: what a window left alive costs)
    static int lookTag[64];
    for (int i = 0; i < std::min(lookers, std::min(count, 64)); ++i) {
        procs[(size_t)i]->monitor().setAll(true);
        procs[(size_t)i]->monitor().setClient(&lookTag[i], 640, 360);
    }
    say(juce::String(lookers) + " monitors looking");

    // ---- the song: a chord of four notes every half second on every sampler
    std::atomic<bool> stop{false};
    std::vector<std::atomic<double>> longest((size_t)count), spent((size_t)count);
    std::vector<std::thread> ts;
    for (int i = 0; i < count; ++i)
        ts.emplace_back([&, i] {
            Rig &r = *rigs[(size_t)i];
            juce::AudioBuffer<float> buf(2, r.block);
            juce::MidiBuffer midi;
            r.head.playing = true;
            const double wall0 = juce::Time::getMillisecondCounterHiRes();
            const int per = (int)(0.5 * r.rate / r.block);
            for (juce::int64 b = 0; !stop.load(); ++b) {
                midi.clear();
                const int root = 48 + (int)((b / per + i) % 12);
                if (b % per == 0)
                    for (int n : {0, 4, 7, 12})
                        midi.addEvent(juce::MidiMessage::noteOn(1, root + n, (juce::uint8)100), 0);
                if (b % per == per - 2)
                    for (int n : {0, 4, 7, 12})
                        midi.addEvent(juce::MidiMessage::noteOff(1, root + n), 0);
                buf.clear();
                const double a = juce::Time::getMillisecondCounterHiRes();
                r.proc.processBlock(buf, midi);
                const double d = juce::Time::getMillisecondCounterHiRes() - a;
                longest[(size_t)i] = std::max(longest[(size_t)i].load(), d);
                spent[(size_t)i] = spent[(size_t)i].load() + d;
                r.peak = std::max(r.peak, (double)buf.getMagnitude(0, r.block));
                r.head.t = (double)(b + 1) * r.block / r.rate;
                const double due = wall0 + (double)(b + 1) * r.block / r.rate * 1000.0, now = juce::Time::getMillisecondCounterHiRes();
                if (due > now)
                    juce::Thread::sleep((int)(due - now));
            }
            r.head.playing = false;
        });

    double cpuWas = cpuSeconds();
    for (double t = 5; t <= seconds + 0.01; t += 5) {
        juce::Thread::sleep(5000);
        const double cpu = cpuSeconds();
        double lg = 0, sp = 0, pk = 1e9;
        for (int i = 0; i < count; ++i) {
            lg = std::max(lg, longest[(size_t)i].exchange(0));
            sp += spent[(size_t)i].exchange(0);
            pk = std::min(pk, rigs[(size_t)i]->peak);
        }
        say(juce::String(t, 0) + " s: " + juce::String(privateMb(), 0) + " MB, processor " + juce::String((cpu - cpuWas) / 5.0 * 100.0, 0) +
            "% of one core (sound alone " + juce::String(sp / 5000.0 * 100.0, 0) + "%), longest block " + juce::String(lg, 2) +
            " ms, message thread waited at most " + juce::String(beat.worst.exchange(0), 0) + " ms, told the host: " + juce::String(ear.values.exchange(0)) +
            " values, " + juce::String(ear.gestures.exchange(0)) + " gestures, " + juce::String(ear.changes.exchange(0)) + " changes; quietest sampler's peak " +
            juce::String(pk, 3));
        cpuWas = cpu;
    }
    stop = true;
    for (auto &t : ts)
        t.join();
    onMsg([&] {
        beat.stopTimer();
        for (auto &p : procs)
            p->removeListener(&ear);
        for (int i = 0; i < std::min(lookers, std::min(count, 64)); ++i)
            procs[(size_t)i]->monitor().removeClient(&lookTag[i]);
        rigs.clear();
        procs.clear();
    });
    return 0;
}

// What must not go on growing: windows opened and closed, the state saved and loaded, files changed, lookers coming and
// going. No window is shown: the editors are made and drawn without one.
static int churnBody(const juce::String &media, const juce::String &second, const juce::File &outDir)
{
    std::vector<std::unique_ptr<ToboProcessor>> procs;
    std::vector<std::unique_ptr<Rig>> rigs;
    int failed = 0;
    say("start: " + juce::String(privateMb(), 0) + " MB");
    onMsg([&] {
        for (int i = 0; i < 2; ++i)
            procs.emplace_back(new ToboProcessor());
    });
    for (auto &p : procs) {
        if (!p->engine().isLoaded()) {
            say("the JSFX did not load: " + p->loadError());
            return 1;
        }
        rigs.emplace_back(new Rig(*p));
    }
    auto load = [&](int i, const juce::String &file) {
        tobo::Engine &e = procs[(size_t)i]->engine();
        e.requestLoad(file.toStdString());
        for (int k = 0; k < 600 && (k < 10 || e.readVar("smp_ok") < 1); ++k)
            rigs[(size_t)i]->run(0.1, false);
    };
    auto play = [&](double seconds) {
        std::vector<std::thread> ts;
        for (size_t i = 0; i < rigs.size(); ++i)
            ts.emplace_back([&, i] {
                std::vector<Ev> evs;
                for (double t = 0; t < seconds - 0.3; t += 0.25) {
                    evs.push_back(Ev{t, 0x90, 60 + (int)(t * 4) % 7, 100});
                    evs.push_back(Ev{t + 0.2, 0x80, 60 + (int)(t * 4) % 7, 0});
                }
                rigs[i]->run(seconds, false, evs);
            });
        for (auto &t : ts)
            t.join();
    };
    // (grown: by more than `allow` MB over what it was when the round had been gone through once)
    auto verdict = [&](const char *what, double settled, double allow) {
        const double now = privateMb();
        const bool bad = now - settled > allow;
        say(juce::String(what) + ": " + juce::String(settled, 0) + " MB after the first rounds, " + juce::String(now, 0) + " MB at the end" +
            (bad ? "  ** GROWS **" : ""));
        if (bad)
            ++failed;
    };
    load(0, media);
    load(1, second.isNotEmpty() ? second : media);
    play(2.0);
    say("two samplers loaded and played: " + juce::String(privateMb(), 0) + " MB");

    // ---- the window, opened and closed
    pretendOnScreen(true);
    double settled = 0;
    for (int round = 0; round < 40; ++round) {
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        onMsg([&] { ed.reset(procs[(size_t)(round % 2)]->createEditor()); });
        play(0.4);
        onMsg([&] { ed.reset(); });
        if (round == 4)
            settled = privateMb();
        if (round % 10 == 9)
            say("  window opened and closed " + juce::String(round + 1) + " times: " + juce::String(privateMb(), 0) + " MB");
    }
    verdict("windows", settled, 60);

    // ---- two windows left open, the picture looked at, and let go of
    {
        std::unique_ptr<juce::AudioProcessorEditor> a, b;
        onMsg([&] {
            a.reset(procs[0]->createEditor());
            b.reset(procs[1]->createEditor());
        });
        static int tag[2];
        for (int round = 0; round < 6; ++round) {
            for (int i = 0; i < 2; ++i) {
                procs[(size_t)i]->monitor().setAll(true);
                procs[(size_t)i]->monitor().setClient(&tag[i], 640 + 64 * (round % 3), 360 + 36 * (round % 3));
            }
            play(3.0);
            if (round == 1)
                settled = privateMb();
            if (round == 5)
                say("  two windows open, both pictures looked at: " + juce::String(privateMb(), 0) + " MB");
        }
        verdict("looking", settled, 80);
        // (both monitors show the whole stage, from the one set of decoders: the same picture, and not an empty one)
        for (int i = 0; i < 2; ++i) {
            const juce::Image img = procs[(size_t)i]->monitor().image();
            double sum = 0;
            if (img.isValid()) {
                juce::Image::BitmapData bd(img, juce::Image::BitmapData::readOnly);
                for (int y = 0; y < bd.height; y += 4)
                    for (int x = 0; x < bd.width; x += 4)
                        sum += bd.getPixelColour(x, y).getBrightness();
                const juce::File f = outDir.getChildFile("churn_monitor_" + juce::String(i) + ".png");
                f.deleteFile();
                juce::FileOutputStream os(f);
                juce::PNGImageFormat().writeImageToStream(img, os);
            }
            const double mean = img.isValid() ? sum / ((img.getWidth() / 4.0) * (img.getHeight() / 4.0)) : 0;
            say("  monitor " + juce::String(i) + ": " + juce::String(img.getWidth()) + " x " + juce::String(img.getHeight()) + ", brightness " +
                juce::String(mean, 3) + (mean < 0.02 ? "  ** NO PICTURE **" : ""));
            if (mean < 0.02)
                ++failed;
        }
        const double looking = privateMb();
        // (the host hides both windows without closing them: their own pictures stop looking too)
        for (int i = 0; i < 2; ++i)
            procs[(size_t)i]->monitor().removeClient(&tag[i]);
        pretendOnScreen(false);
        play(17.0);
        const double after = privateMb();
        say("both windows hidden for 17 s: " + juce::String(after, 0) + " MB" + (after > looking - 20 ? "  ** THE DECODERS WERE NOT LET GO **" : ""));
        if (after > looking - 20)
            ++failed;
        onMsg([&] {
            a.reset();
            b.reset();
        });
    }
    pretendOnScreen(false);

    // ---- the state, saved and loaded
    for (int round = 0; round < 60; ++round) {
        onMsg([&] {
            juce::MemoryBlock mb;
            for (int k = 0; k < 20; ++k)
                procs[0]->getStateInformation(mb);
            if (round % 3 == 0)
                procs[1]->setStateInformation(mb.getData(), (int)mb.getSize());
        });
        if (round % 3 == 0)
            play(0.5);
        if (round == 8)
            settled = privateMb();
    }
    verdict("state", settled, 60);

    // ---- other files
    for (int round = 0; round < 12; ++round) {
        load(round % 2, (round / 2) % 2 ? media : (second.isNotEmpty() ? second : media));
        play(0.5);
        if (round == 3)
            settled = privateMb();
    }
    verdict("files", settled, 60);

    onMsg([&] {
        rigs.clear();
        procs.clear();
    });
    juce::Thread::sleep(300);
    say("everything closed: " + juce::String(privateMb(), 0) + " MB");
    return failed;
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

    const bool soak = args.size() > 2 && args[2] == "soak";
    const int soakCount = soak && args.size() > 3 ? std::max(1, args[3].getIntValue()) : 15;
    const double soakSeconds = soak && args.size() > 4 ? std::max(5.0, args[4].getDoubleValue()) : 30.0;

    const bool churn = args.size() > 2 && args[2] == "churn";
    int soakLook = 0;
    for (const juce::String &a : args)
        if (a.startsWith("look="))
            soakLook = a.fromFirstOccurrenceOf("=", false, false).getIntValue();
    int result = 0;
    juce::Thread::launch([&] {
        result = churn ? churnBody(media, second, outDir)
                 : soak ? soakBody(media, second, soakCount, soakSeconds, soakLook) : testBody(media, second, outDir, fast, hold);
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    say(result == 0 ? "ALL OK" : juce::String(result) + " FAILED");
    return result;
}
