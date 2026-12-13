#include "Capture.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tobo {

static constexpr int kFifoFrames = 1 << 18;
static constexpr int kFifoMarkers = 1 << 13;

Take::~Take()
{
    if (audioFile != juce::File())
        audioFile.deleteFile();
}

double Take::lookAt(double t, int which, double otherwise) const
{
    const int64_t n = (int64_t)(look.size() / 2);
    which = which ? 1 : 0;
    if (n < 1 || !(which ? masterMoves : opacityMoves))
        return otherwise;
    const double x = t * kRecHz - (double)lookK0;
    const int64_t i = std::min(n - 1, std::max<int64_t>(0, (int64_t)std::floor(x))), j = std::min(n - 1, i + 1);
    const double f = std::min(1.0, std::max(0.0, x - (double)i));
    return (double)look[(size_t)(i * 2 + which)] * (1.0 - f) + (double)look[(size_t)(j * 2 + which)] * f;
}

// The points nothing was written at take their values from their neighbours: a line between two that are close (the
// blocks of a pass), else the one before (a gap in it). Says whether each value changed at all.
static void finishLook(std::vector<float> &v, bool moves[2])
{
    constexpr int64_t kNear = (int64_t)(kRecHz * 0.2);
    const int64_t n = (int64_t)(v.size() / 2);
    for (int c = 0; c < 2; ++c) {
        moves[c] = false;
        int64_t before = -1;
        float lo = 1.0f, hi = 0.0f;
        for (int64_t i = 0; i < n; ++i) {
            const float x = v[(size_t)(i * 2 + c)];
            if (std::isnan(x))
                continue;
            lo = std::min(lo, x);
            hi = std::max(hi, x);
            if (before < 0) {
                for (int64_t k = 0; k < i; ++k)
                    v[(size_t)(k * 2 + c)] = x;
            } else {
                const float a = v[(size_t)(before * 2 + c)];
                const bool line = i - before <= kNear;
                for (int64_t k = before + 1; k < i; ++k)
                    v[(size_t)(k * 2 + c)] = line ? a + (x - a) * (float)(k - before) / (float)(i - before) : a;
            }
            before = i;
        }
        for (int64_t k = before + 1; k < n; ++k)
            v[(size_t)(k * 2 + c)] = before >= 0 ? v[(size_t)(before * 2 + c)] : 1.0f;
        moves[c] = before >= 0 && hi - lo > 0.004f;
    }
}

Capture::Capture(Engine &engine)
    : juce::Thread("TOBO capture"), m_engine(engine), m_sampleFifo(kFifoFrames), m_markerFifo(kFifoMarkers)
{
    m_samples.resize((size_t)kFifoFrames * 2);
    m_markers.resize((size_t)kFifoMarkers);
    startThread();
}

Capture::~Capture()
{
    m_audioOn = false;
    if (m_state != State::Idle && m_engine.isLoaded())
        m_engine.setGmem(82, 0);
    stopThread(2000);
    closeAudio(false);
}

// ---------------------------------------------------------------- message thread

void Capture::arm()
{
    if (!m_engine.isLoaded() || m_state != State::Idle)
        return;
    m_message.clear();
    m_seconds = 0;

    // The sound: a file of its own for this pass.
    closeAudio(false);
    m_sampleFifo.reset();
    m_markerFifo.reset();
    {
        const juce::ScopedLock lock(m_fileLock);
        juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("BeboSampler");
        dir.createDirectory();
        m_file = dir.getNonexistentChildFile("take", ".f32", false);
        m_out.reset(new juce::FileOutputStream(m_file));
        if (!m_out->openedOk())
            m_out.reset();
        m_haveT0 = false;
        m_fileFrames = 0;
        m_look.clear();
        m_lookK0 = 0;
    }

    // The pictures: as the render script armed it.
    m_id = std::floor(m_engine.gmem(85)) + 1;
    m_engine.setGmem(83, 0);
    m_engine.setGmem(84, 0);
    m_engine.setGmem(86, 0);
    m_engine.setGmem(90, 0);
    m_engine.setGmem(82, m_id);
    m_stoppedSince = 0;
    m_audioOn = true;
    m_state = State::Armed;
}

void Capture::stop()
{
    if (m_state == State::Armed) {
        m_engine.setGmem(82, 0);
        m_audioOn = false;
        m_state = State::Idle;
        closeAudio(false);
    } else if (m_state == State::Recording) {
        beginFinish();
    }
}

void Capture::beginFinish()
{
    m_engine.setGmem(82, 0);
    m_audioOn = false;
    m_finishAt = juce::Time::getMillisecondCounter();
    m_state = State::Finishing;
}

void Capture::poll()
{
    const juce::uint32 now = juce::Time::getMillisecondCounter();
    const bool playing = m_playing.load() && (now - m_lastBlock.load()) < 500;

    switch (m_state) {
    case State::Idle:
        break;
    case State::Armed:
        if (m_engine.gmem(84) >= 1)
            m_state = State::Recording;
        break;
    case State::Recording:
        m_seconds = std::max(0.0, m_engine.gmem(83) / kRecHz - m_engine.gmem(88));
        if (m_engine.gmem(90) == 1) {
            beginFinish();
        } else if (!playing) {
            if (m_stoppedSince == 0)
                m_stoppedSince = now;
            else if (now - m_stoppedSince > 200)
                beginFinish();
        } else {
            m_stoppedSince = 0;
        }
        break;
    case State::Finishing:
        if (now - m_finishAt > 150 && m_markerFifo.getNumReady() == 0)
            complete();
        break;
    }
}

void Capture::complete()
{
    m_state = State::Idle;

    auto take = std::make_shared<Take>();
    const int st = (int)std::floor(m_engine.gmem(89) + 0.5);
    take->stride = (st == 17 || st == 33) ? st : 2;
    take->layers = take->stride == 33;
    take->nslot = take->stride == 2 ? 1 : std::min(16, std::max(2, (int)std::floor(m_engine.gmem(91) + 0.5)));
    take->id = m_id;
    take->tStart = m_engine.gmem(88);
    take->kmax = (int64_t)std::floor(m_engine.gmem(83));
    take->kmin = std::max<int64_t>(0, (int64_t)std::floor(take->tStart * kRecHz) - 2);
    take->full = m_engine.gmem(90) == 1;
    take->videoPath = m_engine.loadedPath();

    if (m_engine.gmem(84) < 1 || take->kmax < take->kmin) {
        closeAudio(false);
        {
            const juce::ScopedLock lock(m_fileLock);
            m_look.clear();
        }
        m_message = "Nothing was captured.";
        return;
    }
    const int64_t points = take->kmax - take->kmin + 1;
    take->log.resize((size_t)(points * take->stride));
    m_engine.readGmem((uint32_t)(kRecBase + (int64_t)take->stride * take->kmin), take->log.data(), (uint32_t)take->log.size());

    {
        const juce::ScopedLock lock(m_fileLock);
        // (what was automated: the part of it the pictures cover is all the export asks for, the rest does no harm)
        bool moves[2] = {false, false};
        finishLook(m_look, moves);
        take->look = std::move(m_look);
        take->lookK0 = m_lookK0;
        take->opacityMoves = moves[0];
        take->masterMoves = moves[1];
        m_look.clear();
        if (m_out) {
            m_out->flush();
            m_out.reset();
        }
        if (m_haveT0 && m_fileFrames > 0) {
            take->audioFile = m_file;
            take->audioRate = m_rate;
            take->audioT0 = m_t0;
            take->audioFrames = m_fileFrames;
        } else {
            m_file.deleteFile();
        }
        m_file = juce::File();
    }

    m_seconds = take->seconds();
    if (take->full)
        m_message = "The capture ran out of room and ends early.";
    m_take = take;
}

void Capture::closeAudio(bool keep)
{
    const juce::ScopedLock lock(m_fileLock);
    m_out.reset();
    if (!keep && m_file != juce::File())
        m_file.deleteFile();
    m_file = juce::File();
}

// ---------------------------------------------------------------- audio thread

// The automated values of a block, at the point where it began (under the file lock). A loop writes over the pass
// before it, as the log does.
void Capture::writeLook(double pos, float opacity, float master)
{
    constexpr int64_t kMost = (int64_t)(kRecHz * 3600 * 6);
    const float none = std::numeric_limits<float>::quiet_NaN();
    const int64_t k = (int64_t)std::floor(pos * kRecHz + 0.5);
    if (k < 0)
        return;
    if (m_look.empty())
        m_lookK0 = k;
    if (k < m_lookK0) {
        if (m_lookK0 - k + (int64_t)(m_look.size() / 2) > kMost)
            return;
        m_look.insert(m_look.begin(), (size_t)(m_lookK0 - k) * 2, none);
        m_lookK0 = k;
    }
    const int64_t i = k - m_lookK0;
    if (i >= kMost)
        return;
    if ((size_t)(i + 1) * 2 > m_look.size())
        m_look.resize((size_t)(i + 1) * 2, none);
    m_look[(size_t)i * 2] = std::min(1.0f, std::max(0.0f, opacity));
    m_look[(size_t)i * 2 + 1] = std::min(1.0f, std::max(0.0f, master));
}

void Capture::audioBlock(const TimeInfo &time, const float *left, const float *right, int n, double sampleRate, bool offline, double opacity, double master)
{
    m_playing.store(time.playing, std::memory_order_relaxed);
    m_lastBlock.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    if (!m_audioOn.load(std::memory_order_relaxed) || !time.playing || n <= 0 || n > kFifoFrames / 2)
        return;

    if (m_sampleFifo.getFreeSpace() < n || m_markerFifo.getFreeSpace() < 1) {
        if (!offline)
            return;                         // (live: better a gap in the kept sound than a late block)
        // Rendering: nothing is in a hurry, the writer catches up.
        for (int i = 0; i < 4000 && (m_sampleFifo.getFreeSpace() < n || m_markerFifo.getFreeSpace() < 1); ++i) {
            notify();
            juce::Thread::sleep(1);
        }
        if (m_sampleFifo.getFreeSpace() < n || m_markerFifo.getFreeSpace() < 1)
            return;
    }

    int s1, n1, s2, n2;
    m_sampleFifo.prepareToWrite(n, s1, n1, s2, n2);
    const float *r = right ? right : left;
    int k = 0;
    for (int i = 0; i < n1; ++i, ++k) {
        m_samples[(size_t)(s1 + i) * 2] = left[k];
        m_samples[(size_t)(s1 + i) * 2 + 1] = r[k];
    }
    for (int i = 0; i < n2; ++i, ++k) {
        m_samples[(size_t)(s2 + i) * 2] = left[k];
        m_samples[(size_t)(s2 + i) * 2 + 1] = r[k];
    }
    m_sampleFifo.finishedWrite(n1 + n2);

    m_markerFifo.prepareToWrite(1, s1, n1, s2, n2);
    if (n1 + n2 > 0) {
        m_markers[(size_t)(n1 > 0 ? s1 : s2)] = Marker{time.timeSeconds, sampleRate, n, (float)opacity, (float)master};
        m_markerFifo.finishedWrite(1);
    }
}

// ---------------------------------------------------------------- the writer

void Capture::run()
{
    std::vector<float> zeros;
    while (!threadShouldExit()) {
        bool did = false;
        while (m_markerFifo.getNumReady() > 0 && !threadShouldExit()) {
            int s1, n1, s2, n2;
            m_markerFifo.prepareToRead(1, s1, n1, s2, n2);
            if (n1 + n2 < 1)
                break;
            const Marker mk = m_markers[(size_t)(n1 > 0 ? s1 : s2)];
            m_markerFifo.finishedRead(1);

            m_chunk.resize((size_t)mk.frames * 2);
            m_sampleFifo.prepareToRead(mk.frames, s1, n1, s2, n2);
            if (n1 > 0)
                std::copy_n(m_samples.data() + (size_t)s1 * 2, (size_t)n1 * 2, m_chunk.data());
            if (n2 > 0)
                std::copy_n(m_samples.data() + (size_t)s2 * 2, (size_t)n2 * 2, m_chunk.data() + (size_t)n1 * 2);
            m_sampleFifo.finishedRead(n1 + n2);
            int n = n1 + n2;
            did = true;

            const juce::ScopedLock lock(m_fileLock);
            writeLook(mk.pos, mk.opacity, mk.master);
            if (!m_out)
                continue;
            if (!m_haveT0) {
                m_t0 = mk.pos;
                m_rate = mk.rate;
                m_haveT0 = true;
            }
            // Each block goes where its song position says: a loop writes over the pass before it, as the log does.
            int64_t at = (int64_t)std::llround((mk.pos - m_t0) * m_rate);
            const float *data = m_chunk.data();
            if (at < 0) {
                const int64_t skip = std::min<int64_t>(n, -at);
                data += skip * 2;
                n -= (int)skip;
                at = 0;
            }
            if (n <= 0)
                continue;
            if (at > m_fileFrames) {
                int64_t gap = at - m_fileFrames;
                if (gap > (int64_t)(m_rate * 3600))
                    continue;
                zeros.assign(8192, 0.0f);
                m_out->setPosition(m_fileFrames * 8);
                while (gap > 0) {
                    const int64_t g = std::min<int64_t>(gap, 4096);
                    m_out->write(zeros.data(), (size_t)g * 8);
                    gap -= g;
                }
            }
            m_out->setPosition(at * 8);
            m_out->write(data, (size_t)n * 8);
            m_fileFrames = std::max(m_fileFrames, at + n);
        }
        if (!did)
            wait(4);
    }
}

} // namespace tobo
