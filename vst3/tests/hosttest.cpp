// The built plug-in as a host has it: JUCE's VST3 host loads the bundle and plays it the MIDI of an MPE host. What
// tobo_mpetest checks in the sampler's own code is checked here through the VST3 itself, where a note comes with its
// channel and a channel's pitch bend, pressure and controllers come as parameters (IMidiMapping), the way Live
// sends them.
//   tobo_hosttest <Bebo Sampler.vst3> [folder for the test's sound file]
// It writes 20 seconds of a 440 Hz sine, makes a saved state that holds it (with the Tape engine: a key plays the
// sine at the key's pitch), gives that state to the plug-in and measures the pitches that come out: one keyboard
// with no zone; then the zone told by RPN 6, two notes on two member channels, the bend of one, the master channel's
// bend, pressure and slide (also with OPTIONS' PRESSURE set, as a host sets a parameter), and the note-offs. Exit
// code 0 when all of it holds.
#include <juce_audio_processors/juce_audio_processors.h>

#include "engine/Engine.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <thread>
#include <vector>

static const double SR = 48000;
static const int BLOCK = 512;
static const double PI = 3.14159265358979323846;
static const double F0 = 440;

static int g_fail = 0, g_checks = 0;
static void check(bool ok, const char *fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    ++g_checks;
    if (!ok) ++g_fail;
    printf("  %s  %s\n", ok ? "ok  " : "FAIL", buf);
}

static double keyHz(double key) { return F0 * std::pow(2.0, (key - 60) / 12.0); }

static void writeSine(const juce::File &to, double seconds)
{
    juce::MemoryOutputStream out;
    const int n = (int)(seconds * SR);
    out.write("RIFF", 4); out.writeInt(36 + n * 2); out.write("WAVEfmt ", 8);
    out.writeInt(16); out.writeShort(1); out.writeShort(1); out.writeInt((int)SR); out.writeInt((int)SR * 2);
    out.writeShort(2); out.writeShort(16); out.write("data", 4); out.writeInt(n * 2);
    for (int i = 0; i < n; ++i)
        out.writeShort((short)std::lrint(0.5 * std::sin(2 * PI * F0 * i / SR) * 32767));
    to.replaceWithData(out.getData(), out.getDataSize());
}

// the plug-in's saved state with the sine in it: the sampler's own state, made by the sampler with no host, in the
// plug-in's wrapping (Processor.cpp) and in the wrapping JUCE's host gives a VST3 its state in
static juce::MemoryBlock stateWith(const juce::File &jsfx, const juce::File &wav)
{
    juce::MemoryBlock none;
    tobo::Engine e;
    if (!e.load(jsfx.getFullPathName().toStdString())) {
        printf("the sampler did not load:\n%s\n", e.lastError().c_str());
        return none;
    }
    e.prepare(SR, BLOCK);
    std::vector<float> l(BLOCK), r(BLOCK);
    float *outs[2] = {l.data(), r.data()};
    tobo::TimeInfo ti;
    for (int i = 0; i < 10; ++i) e.process(ti, outs, 2, BLOCK);
    for (const tobo::SliderInfo &s : e.sliders())
        if (s.name == "-Engine") e.setSliderValue(s.index, 0);
    e.requestLoad(wav.getFullPathName().toStdString());
    bool in = false;
    for (int i = 0; i < 20000 && !in; ++i) {
        e.process(ti, outs, 2, BLOCK);
        in = e.readVar("smp_ok") > 0 && e.readVar("ld_stage") == 0 && e.readVar("ld_served") >= e.readVar("ld_req_n");
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if (!in)
        return none;
    const std::vector<uint8_t> blob = e.saveState();
    juce::MemoryOutputStream own;
    own.write("TBV3", 4); own.writeInt(1); own.writeInt((int)blob.size()); own.write(blob.data(), blob.size()); own.writeString({});
    juce::XmlElement head("VST3PluginState");
    head.createNewChildElement("IComponent")->addTextElement(own.getMemoryBlock().toBase64Encoding());
    juce::MemoryBlock wrapped;
    juce::AudioProcessor::copyXmlToBinary(head, wrapped);
    return wrapped;
}

struct Host {
    juce::AudioPluginInstance &p;
    juce::AudioBuffer<float> buf{2, BLOCK};
    juce::MidiBuffer midi;

    explicit Host(juce::AudioPluginInstance &inst) : p(inst) {}

    void block(std::vector<double> *mono = nullptr)
    {
        buf.clear();
        p.processBlock(buf, midi);
        midi.clear();
        if (mono)
            for (int i = 0; i < BLOCK; ++i) mono->push_back(0.5 * ((double)buf.getSample(0, i) + buf.getSample(1, i)));
    }
    void blocks(int n) { for (int i = 0; i < n; ++i) block(); }
    // (channels as MIDI counts them: 1..16)
    void on(int ch, int key, int vel = 100) { midi.addEvent(juce::MidiMessage::noteOn(ch, key, (juce::uint8)vel), 0); }
    void off(int ch, int key) { midi.addEvent(juce::MidiMessage::noteOff(ch, key), 0); }
    void cc(int ch, int num, int val) { midi.addEvent(juce::MidiMessage::controllerEvent(ch, num, val), 0); }
    void bend(int ch, double part) { midi.addEvent(juce::MidiMessage::pitchWheel(ch, juce::jlimit(0, 16383, 8192 + (int)std::lround(part * 8192))), 0); }
    void pressure(int ch, int val) { midi.addEvent(juce::MidiMessage::channelPressureChange(ch, val), 0); }

    std::vector<double> listen(const std::vector<double> &hz)
    {
        std::vector<double> x;
        for (int i = 0; i < 32; ++i) block(&x);
        std::vector<double> out;
        const size_t n = x.size();
        for (double f : hz) {
            double re = 0, im = 0;
            for (size_t i = 0; i < n; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2 * PI * (double)i / (double)(n - 1));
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
};

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        printf("usage: tobo_hosttest <Bebo Sampler.vst3> [folder]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File bundle = juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(argv[1]));
    const juce::File folder = argc > 2 ? juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(argv[2]))
                                       : juce::File::getSpecialLocation(juce::File::tempDirectory);
    folder.createDirectory();
    const juce::File wav = folder.getChildFile("hosttest_sine.wav");
    writeSine(wav, 20);

    const juce::MemoryBlock state = stateWith(bundle.getChildFile("Contents/Resources/ToboSampler.jsfx"), wav);
    check(state.getSize() > 0, "a saved state with the sine in it (%d bytes)", (int)state.getSize());
    if (state.getSize() == 0)
        return 1;

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, bundle.getFullPathName());
    check(found.size() == 1, "the bundle holds one plug-in (%d)", found.size());
    if (found.isEmpty())
        return 1;
    printf("  %s, %s, %s\n", found[0]->name.toRawUTF8(), found[0]->pluginFormatName.toRawUTF8(), found[0]->isInstrument ? "an instrument" : "not an instrument");
    juce::String error;
    std::unique_ptr<juce::AudioPluginInstance> inst = format.createInstanceFromDescription(*found[0], SR, BLOCK, error);
    check(inst != nullptr, "the host makes an instance%s%s", error.isEmpty() ? "" : ": ", error.toRawUTF8());
    if (!inst)
        return 1;
    {
        inst->enableAllBuses();
        inst->setRateAndBufferSizeDetails(SR, BLOCK);
        inst->prepareToPlay(SR, BLOCK);
        inst->setStateInformation(state.getData(), (int)state.getSize());
        Host h(*inst);

        // the sample comes in on the plug-in's own thread: a key is tried until it sounds
        double lv = 0;
        for (int tries = 0; tries < 200 && lv < 0.01; ++tries) {
            juce::Thread::sleep(50);
            h.on(1, 60); h.blocks(4); lv = h.level(); h.off(1, 60); h.blocks(4);
        }
        check(lv >= 0.01, "the state's sample is in and a key sounds (level %.3f)", lv);
        h.blocks(60);

        const double k60 = keyHz(60), k67 = keyHz(67);
        printf("no zone: one keyboard\n");
        h.on(1, 60); h.blocks(10);
        std::vector<double> a = h.listen({k60});
        const double amp = a[0];
        check(amp > 0.05, "channel 1's key at its pitch (amplitude %.3f at %.1f Hz)", amp, k60);
        h.bend(2, 1); h.blocks(10);
        a = h.listen({keyHz(62), k60});
        check(a[0] > 0.7 * amp && a[1] < 0.1 * amp, "channel 2's wheel bends it by BEND RANGE (%.3f at +2, %.3f at 0)", a[0], a[1]);
        h.bend(2, 0); h.off(1, 60); h.blocks(60);
        check(h.level() < 1e-4, "let go: silence");

        printf("the lower zone, told as Live tells it (CC 121, then RPN 6 = 15 on channel 1)\n");
        h.cc(1, 121, 0); h.cc(1, 100, 6); h.cc(1, 101, 0); h.cc(1, 6, 15); h.blocks(2);
        h.on(2, 60); h.on(3, 67); h.blocks(10);
        a = h.listen({k60, k67});
        check(a[0] > 0.7 * amp && a[1] > 0.7 * amp, "two notes on channels 2 and 3 (%.3f, %.3f)", a[0], a[1]);
        h.bend(2, 12.0 / 48); h.blocks(10);
        a = h.listen({keyHz(72), k60, k67});
        check(a[0] > 0.7 * amp && a[1] < 0.1 * amp, "channel 2's bend of an octave (of 48 semitones) moves its note (%.3f at +12, %.3f at 0)", a[0], a[1]);
        check(a[2] > 0.7 * amp, "and leaves channel 3's note where it is (%.3f)", a[2]);
        h.bend(1, 1); h.blocks(10);
        a = h.listen({keyHz(74), keyHz(69), keyHz(72)});
        check(a[0] > 0.7 * amp && a[1] > 0.7 * amp && a[2] < 0.1 * amp, "the master channel's wheel takes both 2 semitones up (%.3f, %.3f)", a[0], a[1]);
        h.bend(1, 0); h.blocks(10);
        const double lv0 = h.level();
        h.pressure(2, 127); h.cc(2, 74, 127); h.pressure(3, 3); h.cc(3, 74, 0); h.blocks(10);
        const double lv1 = h.level();
        a = h.listen({keyHz(72), k67});
        check(std::fabs(lv1 / lv0 - 1) < 0.1 && a[0] > 0.7 * amp && a[1] > 0.7 * amp, "pressure and slide on the member channels: the notes go on as they were (level %.3f -> %.3f)", lv0, lv1);
        h.off(2, 60); h.blocks(60);
        a = h.listen({keyHz(72), k67});
        check(a[0] < 0.05 * amp && a[1] > 0.7 * amp, "channel 2's note-off ends its note only (%.3f, %.3f)", a[0], a[1]);
        h.off(3, 67); h.blocks(60);
        check(h.level() < 1e-4, "both let go: silence");

        printf("PRESSURE = Volume, set as a host sets a parameter\n");
        {
            const juce::Array<juce::AudioProcessorParameter *> &ps = inst->getParameters();
            // (the host sees the wrapper's MIDI controller parameters after the plug-in's own 146)
            const bool there = ps.size() >= 146 && ps[142]->getName(64) == "Video Opacity" && ps[143]->getName(64) == "Video Master Opacity"
                               && ps[144]->getName(64) == "Pressure" && ps[145]->getName(64) == "Slide";
            check(there, "the two video opacities where they were (parameters 143 and 144), then Pressure and Slide (\"%s\", \"%s\")",
                  ps.size() > 145 ? ps[144]->getName(64).toRawUTF8() : "", ps.size() > 145 ? ps[145]->getName(64).toRawUTF8() : "");
            if (there) {
                h.bend(2, 0); h.blocks(2);                 // (channel 2 was left an octave up)
                h.on(2, 60, 20); h.on(3, 67, 20); h.blocks(10);
                const std::vector<double> b = h.listen({k60, k67});
                h.pressure(2, 127); h.blocks(10);
                a = h.listen({k60, k67});
                check(std::fabs(a[0] / b[0] - 1) < 0.05, "Off: a note pressed stays as loud as it was (x%.3f)", a[0] / b[0]);
                ps[144]->setValue(1.0f / 3); h.blocks(10);
                a = h.listen({k60, k67});
                check(std::fabs(a[0] / b[0] - 2) < 0.1 && std::fabs(a[1] / b[1] - 1) < 0.05, "Volume: it is twice as loud (x%.3f), the other note as it was (x%.3f)", a[0] / b[0], a[1] / b[1]);
                h.pressure(2, 0); h.blocks(10);
                a = h.listen({k60});
                check(std::fabs(a[0] / b[0] - 1) < 0.05, "let up: as it was (x%.3f)", a[0] / b[0]);
                h.off(2, 60); h.off(3, 67); ps[144]->setValue(0); h.blocks(60);
            }
        }

        printf("the zone taken away (RPN 6 = 0)\n");
        h.cc(1, 100, 6); h.cc(1, 101, 0); h.cc(1, 6, 0); h.blocks(2);
        h.on(1, 60); h.bend(4, 1); h.blocks(10);
        a = h.listen({keyHz(62), k60});
        check(a[0] > 0.7 * amp && a[1] < 0.1 * amp, "any channel's wheel bends all notes by BEND RANGE again (%.3f)", a[0]);
        h.off(1, 60); h.blocks(60);

        inst->releaseResources();
    }
    inst.reset();

    printf(g_fail ? "\n%d of %d FAILED\n" : "\nall %d ok\n", g_fail ? g_fail : g_checks, g_checks);
    return g_fail ? 1 : 0;
}
