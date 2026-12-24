#include "Processor.h"
#include "Editor.h"
#include "StageWindow.h"
#include "VideoDock.h"
#include "engine/MediaDecode.h"

#include <cmath>

// ---------------------------------------------------------------- one slider of the JSFX as a parameter

// Set while a change the panel made is being told to the host: the value is in the sampler already.
static thread_local bool t_fromPanel = false;

class SliderParam : public juce::AudioProcessorParameterWithID {
public:
    SliderParam(tobo::Engine &e, const tobo::SliderInfo &s)
        : juce::AudioProcessorParameterWithID(juce::ParameterID("s" + juce::String(s.index + 1), 1), nameOf(s)), m_engine(e), m_info(s)
    {
        m_step = s.isEnum ? 1.0 : s.inc;
        m_discrete = s.isEnum || (s.inc >= 1 && (s.max - s.min) / s.inc <= 2000);
        m_steps = m_discrete ? (int)std::lround((s.max - s.min) / m_step) + 1 : 0;
        m_decimals = s.inc >= 1 ? 0 : s.inc >= 0.1 ? 1 : s.inc >= 0.01 ? 2 : 3;
    }

    int sliderIndex() const { return m_info.index; }

    float getValue() const override { return toNorm(m_engine.sliderValue(m_info.index)); }
    void setValue(float v) override
    {
        if (!t_fromPanel)
            m_engine.setSliderValue(m_info.index, fromNorm(v));
    }
    float getDefaultValue() const override { return toNorm(m_info.def); }
    int getNumSteps() const override { return m_discrete ? std::max(2, m_steps) : juce::AudioProcessor::getDefaultNumParameterSteps(); }
    bool isDiscrete() const override { return m_discrete; }

    juce::String getText(float norm, int) const override
    {
        const double v = fromNorm(norm);
        if (m_info.isEnum && !m_info.enumNames.empty()) {
            const int i = std::min((int)m_info.enumNames.size() - 1, std::max(0, (int)std::lround(v - m_info.min)));
            return juce::String::fromUTF8(m_info.enumNames[(size_t)i].c_str());
        }
        return juce::String(v, m_decimals);
    }
    float getValueForText(const juce::String &text) const override
    {
        if (m_info.isEnum) {
            for (size_t i = 0; i < m_info.enumNames.size(); ++i)
                if (text.equalsIgnoreCase(juce::String::fromUTF8(m_info.enumNames[i].c_str())))
                    return toNorm(m_info.min + (double)i);
        }
        return toNorm(text.getDoubleValue());
    }

private:
    static juce::String nameOf(const tobo::SliderInfo &s)
    {
        juce::String n = juce::String::fromUTF8(s.name.c_str()).trim();
        if (n.startsWithChar('-'))
            n = n.substring(1).trim();
        return n.isEmpty() ? "Slider " + juce::String(s.index + 1) : n;
    }
    float toNorm(double v) const
    {
        const double span = m_info.max - m_info.min;
        if (span == 0)
            return 0.0f;
        return (float)std::min(1.0, std::max(0.0, (v - m_info.min) / span));
    }
    double fromNorm(float n) const
    {
        double v = m_info.min + (double)std::min(1.0f, std::max(0.0f, n)) * (m_info.max - m_info.min);
        if (m_discrete && m_step > 0)
            v = m_info.min + std::round((v - m_info.min) / m_step) * m_step;
        return v;
    }

    tobo::Engine &m_engine;
    tobo::SliderInfo m_info;
    double m_step = 0;
    bool m_discrete = false;
    int m_steps = 0;
    int m_decimals = 2;
};

// ---------------------------------------------------------------- an opacity of the video as a parameter

// The value lives with the stage's member, where the monitor and the capture read it; the host automates it here.
class LookParam : public juce::AudioProcessorParameterWithID {
public:
    LookParam(const juce::String &id, const juce::String &name, std::atomic<double> &value)
        : juce::AudioProcessorParameterWithID(juce::ParameterID(id, 2), name), m_value(value)
    {
    }

    float getValue() const override { return (float)m_value.load(std::memory_order_relaxed); }
    void setValue(float v) override { m_value.store((double)std::min(1.0f, std::max(0.0f, v)), std::memory_order_relaxed); }
    float getDefaultValue() const override { return 1.0f; }
    juce::String getText(float norm, int) const override { return juce::String((int)std::lround(norm * 100.0f)) + "%"; }
    float getValueForText(const juce::String &text) const override
    {
        return std::min(1.0f, std::max(0.0f, text.retainCharacters("0123456789.").getFloatValue() / 100.0f));
    }

private:
    std::atomic<double> &m_value;
};

// ---------------------------------------------------------------- the processor

// Every sampler of the host: the compositor finds the one a layer belongs to here.
static juce::CriticalSection s_allLock;
static std::vector<ToboProcessor *> s_all;

ToboProcessor *ToboProcessor::ofMember(uint64_t uid)
{
    const juce::ScopedLock lock(s_allLock);
    for (ToboProcessor *p : s_all)
        if (p->m_member.uid == uid)
            return p;
    return nullptr;
}

ToboProcessor::ToboProcessor()
    : juce::AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      m_capture(m_engine), m_monitor(m_engine, m_member)
{
    m_member.engine = &m_engine;
    m_member.capture = &m_capture;
    m_member.changed = [this] { stateChanged(); };

    const std::string jsfx = tobo::moduleDirectory() + "/../Resources/ToboSampler.jsfx";
    if (!m_engine.load(jsfx))
        m_loadError = juce::String::fromUTF8(m_engine.lastError().c_str());

    // Every parameter a project knows keeps its place: the 142 sliders the plug-in began with, then the two video
    // opacities, then the sliders that came later (PRESSURE and SLIDE).
    const int firstLaterSlider = 142;
    auto addSliders = [this](int from, int to) {
        for (const tobo::SliderInfo &s : m_engine.sliders()) {
            if (s.index < from || s.index >= to)
                continue;
            auto *p = new SliderParam(m_engine, s);
            m_params.push_back(p);
            addParameter(p);
        }
    };
    addSliders(0, firstLaterSlider);
    m_opacityParam = new LookParam("vopacity", "Video Opacity", m_member.opacity);
    m_masterParam = new LookParam("vmaster", "Video Master Opacity", m_member.master);
    addParameter(m_opacityParam);
    addParameter(m_masterParam);
    addSliders(firstLaterSlider, 1 << 30);
    m_gestureAt.assign(m_params.size(), 0);
    m_tracksVar = m_engine.isLoaded() ? m_engine.var("vid_n") : nullptr;
    // MPE: Live plays every note on channel 1 unless MPE Mode is on for the plug-in, and tells the zone when it is
    // (RPN 6). Should that not have come, a note on another channel says as much: the JSFX's mpe_auto.
    if (double *autoZone = m_engine.isLoaded() ? m_engine.var("mpe_auto") : nullptr)
        *autoZone = juce::PluginHostType().isAbletonLive() ? 1.0 : 0.0;
    for (const tobo::SliderInfo &s : m_engine.sliders())
        if (juce::String::fromUTF8(s.name.c_str()).containsIgnoreCase("Video Turn"))
            m_turnSlider = s.index;
    tobo::Stage::get().join(m_member);
    {
        const juce::ScopedLock lock(s_allLock);
        s_all.push_back(this);
    }
    startTimerHz(30);
}

ToboProcessor::~ToboProcessor()
{
    bool last = false;
    {
        const juce::ScopedLock lock(s_allLock);
        s_all.erase(std::remove(s_all.begin(), s_all.end(), this), s_all.end());
        last = s_all.empty();
    }
    tobo::Stage::get().leave(m_member);
    stopTimer();
    // (the compositor is everyone's: it goes with the last sampler)
    if (last)
        StageWindow::shutDown();
}

void ToboProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    m_engine.prepare(sampleRate, samplesPerBlock);
    m_scratch.assign((size_t)std::max(16, samplesPerBlock) * 2, 0.0f);
}

bool ToboProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ToboProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (!m_engine.isLoaded() || buffer.getNumChannels() < 1 || n < 1) {
        buffer.clear();
        midi.clear();
        return;
    }

    tobo::TimeInfo ti;
    bool haveTime = false;
    if (auto *ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            ti.playing = pos->getIsPlaying();
            ti.recording = pos->getIsRecording();
            if (auto bpm = pos->getBpm())
                ti.tempo = *bpm;
            if (auto t = pos->getTimeInSeconds()) {
                ti.timeSeconds = *t;
                haveTime = true;
            }
            if (auto ppq = pos->getPpqPosition())
                ti.beatPosition = *ppq;
            if (auto sig = pos->getTimeSignature()) {
                ti.timeSigNum = sig->numerator;
                ti.timeSigDen = sig->denominator;
            }
        }
    }
    if (!haveTime) {
        // (a host that tells no time: count it here while it plays)
        ti.timeSeconds = m_ownTime;
        if (ti.playing)
            m_ownTime += n / getSampleRate();
    } else {
        m_ownTime = ti.timeSeconds;
    }

    m_member.transport(ti.playing);

    for (const auto meta : midi) {
        if (meta.numBytes >= 1 && meta.numBytes <= 3)
            m_engine.sendMidi(meta.samplePosition, meta.data, meta.numBytes);
    }
    midi.clear();

    if ((int)m_scratch.size() < n)
        m_scratch.resize((size_t)n);                    // (a block larger than promised)
    float *outs[2] = {buffer.getWritePointer(0), buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : m_scratch.data()};
    m_engine.process(ti, outs, 2, n);
    for (int c = 2; c < buffer.getNumChannels(); ++c)
        buffer.clear(c, 0, n);

    m_capture.audioBlock(ti, outs[0], outs[1], n, getSampleRate(), isNonRealtime(), m_member.opacity.load(std::memory_order_relaxed),
                         m_member.master.load(std::memory_order_relaxed));
}

juce::AudioProcessorEditor *ToboProcessor::createEditor()
{
    return new ToboEditor(*this);
}

// ---------------------------------------------------------------- what the panel changed, told to the host

void ToboProcessor::timerCallback()
{
    m_capture.poll();
    if (!m_engine.isLoaded())
        return;

    uint64_t changed[4], touched[4];
    m_engine.fetchSliderChanges(changed, touched);
    juce::uint32 now = juce::Time::getMillisecondCounter();
    if (now == 0)
        now = 1;

    for (size_t i = 0; i < m_params.size(); ++i) {
        SliderParam *p = m_params[i];
        const int idx = p->sliderIndex();
        if (idx < 0 || idx >= 256)
            continue;
        const bool ch = (changed[idx / 64] >> (idx % 64)) & 1;
        const bool held = (touched[idx / 64] >> (idx % 64)) & 1;
        if (ch) {
            if (m_gestureAt[i] == 0)
                p->beginChangeGesture();
            t_fromPanel = true;
            p->setValueNotifyingHost(p->getValue());
            t_fromPanel = false;
            m_gestureAt[i] = now;
        } else if (m_gestureAt[i] != 0) {
            // The panel tells when a knob is let go for some sliders only: for the rest, a pause ends the gesture.
            if (held)
                m_gestureAt[i] = now;
            else if (now - m_gestureAt[i] > 250) {
                p->endChangeGesture();
                m_gestureAt[i] = 0;
            }
        }
    }
    if (m_engine.fetchWantUndoPoint())
        updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
}

// ---------------------------------------------------------------- the saved state

static juce::ValueTree uiToTree(const UiSettings &u)
{
    juce::ValueTree t("ui");
    t.setProperty("scale", u.scale, nullptr);
    t.setProperty("dock", u.dockOpen, nullptr);
    t.setProperty("xaudio", u.exportAudio, nullptr);
    t.setProperty("xaudiofile", u.exportAudioFile, nullptr);
    t.setProperty("xfolder", u.exportFolder, nullptr);
    return t;
}

static void uiFromTree(const juce::ValueTree &t, UiSettings &u)
{
    u.scale = juce::jlimit(0.5, 3.0, (double)t.getProperty("scale", 1.0));
    u.dockOpen = (bool)t.getProperty("dock", true);
    u.exportAudio = juce::jlimit(0, 2, (int)t.getProperty("xaudio", 0));
    u.exportAudioFile = t.getProperty("xaudiofile", "").toString();
    u.exportFolder = t.getProperty("xfolder", "").toString();
}

void ToboProcessor::getStateInformation(juce::MemoryBlock &dest)
{
    juce::MemoryOutputStream out(dest, false);
    out.write("TBV3", 4);
    out.writeInt(1);
    std::vector<uint8_t> blob;
    if (m_engine.isLoaded())
        blob = m_engine.saveState();
    out.writeInt((int)blob.size());
    if (!blob.empty())
        out.write(blob.data(), blob.size());
    juce::ValueTree t = uiToTree(m_ui);
    const tobo::LayerSettings ls = tobo::Stage::get().settings(m_member);
    t.setProperty("scope", m_ui.scope, nullptr);
    // (the frame is the stage's, one for all samplers: each saves it, and the last one loaded says what it is)
    const tobo::Frame frame = tobo::Stage::get().frame();
    t.setProperty("xsize", frame.size, nullptr);
    t.setProperty("xfps", frame.fps, nullptr);
    t.setProperty("lorder", ls.order, nullptr);
    t.setProperty("lopacity", ls.opacity, nullptr);
    t.setProperty("lmaster", ls.master, nullptr);
    t.setProperty("lblend", ls.blend, nullptr);
    t.setProperty("lsilent", ls.silent, nullptr);
    t.setProperty("lx", ls.layout.x, nullptr);
    t.setProperty("ly", ls.layout.y, nullptr);
    t.setProperty("lscale", ls.layout.scale, nullptr);
    t.setProperty("lpivot", ls.layout.pivot, nullptr);
    t.setProperty("lcols", ls.layout.cols, nullptr);
    t.setProperty("lrows", ls.layout.rows, nullptr);
    out.writeString(t.toXmlString());
}

void ToboProcessor::setStateInformation(const void *data, int size)
{
    if (size < 12 || memcmp(data, "TBV3", 4) != 0)
        return;
    juce::MemoryInputStream in(data, (size_t)size, false);
    in.skipNextBytes(4);
    if (in.readInt() != 1)
        return;
    const int n = in.readInt();
    if (n < 0 || (juce::int64)n > in.getNumBytesRemaining())
        return;
    if (n > 0 && m_engine.isLoaded())
        m_engine.loadState((const uint8_t *)data + in.getPosition(), (size_t)n);
    in.skipNextBytes(n);
    const juce::ValueTree t = juce::ValueTree::fromXml(in.readString());
    if (t.isValid()) {
        uiFromTree(t, m_ui);
        m_ui.scope = juce::jlimit(0, 1, (int)t.getProperty("scope", 0));
        tobo::Stage &stage = tobo::Stage::get();
        if (t.hasProperty("lorder"))
            stage.setOrder(m_member, (int)t.getProperty("lorder"));
        stage.setLook(m_member, juce::jlimit(0.0, 1.0, (double)t.getProperty("lopacity", 1.0)),
                      juce::jlimit(0, (int)tobo::Blend::Count - 1, (int)t.getProperty("lblend", 0)),
                      juce::jlimit(0, 2, (int)t.getProperty("lsilent", 0)));
        stage.setMaster(m_member, juce::jlimit(0.0, 1.0, (double)t.getProperty("lmaster", 1.0)));
        tobo::Layout lay;                           // (a project from before there was one: the picture fills the frame)
        lay.x = (double)t.getProperty("lx", 0.0);
        lay.y = (double)t.getProperty("ly", 0.0);
        lay.scale = (double)t.getProperty("lscale", 1.0);
        lay.pivot = (int)t.getProperty("lpivot", 0);
        lay.cols = (int)t.getProperty("lcols", 0);
        lay.rows = (int)t.getProperty("lrows", 0);
        stage.setLayout(m_member, lay);
        if (t.hasProperty("xsize")) {
            tobo::Frame frame;
            frame.size = (int)t.getProperty("xsize", 0);
            frame.fps = (int)t.getProperty("xfps", 0);
            stage.setFrame(frame, false);
        }
        applyScope();
    }
}

// ---------------------------------------------------------------- the monitor

void ToboProcessor::applyScope()
{
    m_monitor.setAll(m_ui.scope == 0);
}

void ToboProcessor::stateChanged()
{
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
}

void ToboProcessor::showCompositor()
{
    StageWindow::show(m_member.uid, m_ui);
}

bool ToboProcessor::compositorShown() const
{
    return StageWindow::shown();
}

// ---------------------------------------------------------------- the sampler's own video settings

int ToboProcessor::videoTracks()
{
    return m_tracksVar ? juce::jlimit(1, 16, (int)std::lround(*m_tracksVar)) : 0;
}

void ToboProcessor::setVideoTracks(int n)
{
    if (!m_tracksVar || n < 1 || n == videoTracks())
        return;
    *m_tracksVar = juce::jlimit(1, 16, n);
    stateChanged();
}

bool ToboProcessor::videoGrid()
{
    return videoTracks() >= 2 && m_engine.gmem(9380) != 1;
}

int ToboProcessor::videoTurn()
{
    if (m_turnSlider < 0 || !m_engine.isLoaded())
        return -1;
    return juce::jlimit(0, 3, (int)std::lround(m_engine.sliderValue(m_turnSlider)));
}

void ToboProcessor::setVideoTurn(int choice)
{
    if (m_turnSlider < 0 || choice < 0 || choice == videoTurn())
        return;
    // (through the host's parameter, so that the host knows of it and can undo it)
    for (SliderParam *p : m_params) {
        if (p->sliderIndex() != m_turnSlider)
            continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost((float)juce::jlimit(0, 3, choice) / 3.0f);
        p->endChangeGesture();
        break;
    }
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new ToboProcessor();
}
