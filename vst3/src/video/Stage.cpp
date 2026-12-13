#include "Stage.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace tobo {

static std::atomic<uint64_t> s_uid{1};

StageMember::StageMember() : uid(s_uid.fetch_add(1)) {}

Scene LiveLayer::shown() const
{
    Scene s = scene;
    if (!hide || s.layers)                 // (the grain video shows held pictures only as it is)
        return s;
    const int n = std::min(16, std::max(1, s.n));
    for (int k = 0; k < n; ++k)
        if (!((sounding >> k) & 1))
            s.slot[k].head = -1;
    return s;
}

Stage &Stage::get()
{
    static Stage stage;
    return stage;
}

void Stage::sort()
{
    std::stable_sort(m_members.begin(), m_members.end(), [](const StageMember *a, const StageMember *b) {
        if (a->layer.order != b->layer.order)
            return a->layer.order < b->layer.order;
        return a->seq < b->seq;
    });
}

void Stage::join(StageMember &m)
{
    const juce::ScopedLock lock(m_lock);
    m.seq = ++m_seq;
    if (m.layer.order < 0) {
        int top = -1;
        for (const StageMember *o : m_members)
            top = std::max(top, o->layer.order);
        m.layer.order = top + 1;
    }
    m_members.push_back(&m);
    sort();
}

void Stage::leave(StageMember &m)
{
    const juce::ScopedLock lock(m_lock);
    m_members.erase(std::remove(m_members.begin(), m_members.end(), &m), m_members.end());
}

// Which file: the sampler counts up when it loads one (and now and then it is looked at anyway).
void Stage::refreshPath(StageMember &m)
{
    if (!m.engine || !m.engine->isLoaded()) {
        m.path.clear();
        return;
    }
    const double count = m.engine->gmem(98);
    if (count != m.pathCount || ++m.pathAge > 40) {
        m.pathCount = count;
        m.pathAge = 0;
        m.path = m.engine->loadedPath();
    }
}

// Where every picture of a sampler is right now.
static void readLive(Engine &e, Scene &scene, unsigned &sounding)
{
    double g[100];
    scene = Scene{};
    sounding = 0;
    const int nvid = (int)std::floor(e.gmem(91) + 0.5);
    e.readGmem(9300, g, 100);
    if (nvid >= 2) {
        scene.n = std::min(16, nvid);
        scene.layers = g[80] == 1;
        const int turn0 = (int)std::floor(g[81] + 0.5);
        for (int k = 0; k < scene.n; ++k) {
            SlotView &v = scene.slot[k];
            const bool held = g[16 + k] == 1;
            v.head = g[k];
            v.weight = held ? std::min(1.0, std::max(0.0, g[64 + k])) : 0.0;
            v.turn = scene.layers ? turn0 : (int)std::floor(g[81 + k] + 0.5);
            v.turn = std::min(7, std::max(0, v.turn));
            if (held)
                sounding |= 1u << k;
        }
    } else {
        scene.n = 1;
        scene.slot[0].head = std::max(0.0, e.gmem(1));
        scene.slot[0].turn = std::min(7, std::max(0, (int)std::floor(g[81] + 0.5)));
        if (e.gmem(13) == 1)
            sounding = 1;
    }
}

void Stage::live(std::vector<LiveLayer> &out, StageMember *only)
{
    out.clear();
    const juce::ScopedLock lock(m_lock);
    bool bottom = true;
    const auto add = [&](StageMember &m, bool plain) {
        refreshPath(m);
        LiveLayer l;
        l.uid = m.uid;
        l.path = m.path;
        l.video = isVideoFile(l.path);
        if (l.video && m.engine && m.engine->isLoaded())
            readLive(*m.engine, l.scene, l.sounding);
        l.layout = m.layer.layout;                  // (where its pictures are is its own, stack or not)
        l.opacity = m.opacity.load();               // (and so is how much of them is seen)
        l.master = m.master.load();
        if (!plain) {
            l.blend = m.layer.blend;
            l.hide = m.layer.silent == 2 || (m.layer.silent == 0 && !bottom);
            if (l.video)
                bottom = false;
        }
        out.push_back(std::move(l));
    };
    if (only) {
        add(*only, true);
        return;
    }
    for (StageMember *m : m_members)
        add(*m, false);
}

LayerSettings Stage::settings(const StageMember &m)
{
    const juce::ScopedLock lock(m_lock);
    LayerSettings s = m.layer;
    s.opacity = m.opacity.load();
    s.master = m.master.load();
    return s;
}

void Stage::setLook(StageMember &m, double opacity, int blend, int silent)
{
    const juce::ScopedLock lock(m_lock);
    m.opacity = std::min(1.0, std::max(0.0, opacity));
    m.layer.blend = std::min((int)Blend::Count - 1, std::max(0, blend));
    m.layer.silent = std::min(2, std::max(0, silent));
}

void Stage::setMaster(StageMember &m, double master)
{
    m.master = std::min(1.0, std::max(0.0, master));
}

void Stage::setOrder(StageMember &m, int order)
{
    const juce::ScopedLock lock(m_lock);
    m.layer.order = std::max(0, order);
    sort();
}

void Stage::setLayout(StageMember &m, const Layout &layout)
{
    const juce::ScopedLock lock(m_lock);
    m.layer.layout = layout.limited();
}

void Stage::place(StageMember &m, int &index, int &count, bool &keeps)
{
    const juce::ScopedLock lock(m_lock);
    count = (int)m_members.size();
    index = 0;
    keeps = false;
    bool below = false;
    for (int i = 0; i < count; ++i) {
        StageMember *o = m_members[(size_t)i];
        if (o == &m) {
            index = i;
            keeps = !below;
        }
        refreshPath(*o);
        below = below || isVideoFile(o->path);
    }
}

void Stage::move(StageMember &m, int delta)
{
    const juce::ScopedLock lock(m_lock);
    const int n = (int)m_members.size();
    int at = -1;
    for (int i = 0; i < n; ++i)
        if (m_members[(size_t)i] == &m)
            at = i;
    const int to = at + delta;
    if (at < 0 || to < 0 || to >= n || to == at)
        return;
    std::swap(m_members[(size_t)at], m_members[(size_t)to]);
    writeOrder();
}

void Stage::reverse()
{
    const juce::ScopedLock lock(m_lock);
    std::reverse(m_members.begin(), m_members.end());
    writeOrder();
}

// Every place is written out again: what was saved may have held gaps or the same place twice.
void Stage::writeOrder()
{
    for (int i = 0; i < (int)m_members.size(); ++i) {
        StageMember *o = m_members[(size_t)i];
        if (o->layer.order != i) {
            o->layer.order = i;
            if (o->changed)
                o->changed();
        }
    }
}

Stage::Summary Stage::summary()
{
    using S = Capture::State;
    Summary s;
    const juce::ScopedLock lock(m_lock);
    bool rec = false, armed = false, finishing = false;
    double t0 = 0, t1 = 0;
    for (StageMember *m : m_members) {
        refreshPath(*m);
        ++s.samplers;
        const bool video = isVideoFile(m->path);
        if (video)
            ++s.withVideo;
        if (!m->capture)
            continue;
        switch (m->capture->state()) {
        case S::Recording:
            rec = true;
            s.seconds = std::max(s.seconds, m->capture->seconds());
            break;
        case S::Armed: armed = true; break;
        case S::Finishing: finishing = true; break;
        case S::Idle: break;
        }
        if (s.message.isEmpty())
            s.message = m->capture->message();
        if (const auto take = m->capture->take()) {
            const double a = take->tStart, b = (double)take->kmax / kRecHz;
            if (s.takes == 0) {
                t0 = a;
                t1 = b;
            } else {
                t0 = std::min(t0, a);
                t1 = std::max(t1, b);
            }
            ++s.takes;
            if (isVideoFile(take->videoPath))
                ++s.videoTakes;
        }
    }
    s.takeSeconds = std::max(0.0, t1 - t0);
    s.state = rec ? S::Recording : armed ? S::Armed : finishing ? S::Finishing : S::Idle;
    return s;
}

void Stage::armAll()
{
    const juce::ScopedLock lock(m_lock);
    for (StageMember *m : m_members) {
        refreshPath(*m);
        if (!m->capture || m->path.empty() || m->capture->state() != Capture::State::Idle)
            continue;
        m->capture->dropTake();            // (one export of takes from different passes would not be what was played)
        m->capture->arm();
    }
}

void Stage::stopAll()
{
    const juce::ScopedLock lock(m_lock);
    for (StageMember *m : m_members)
        if (m->capture)
            m->capture->stop();
}

void Stage::exportLayers(std::vector<ExportLayer> &out)
{
    out.clear();
    const juce::ScopedLock lock(m_lock);
    bool bottom = true;
    for (StageMember *m : m_members) {
        if (!m->capture)
            continue;
        ExportLayer l;
        l.take = m->capture->take();
        if (!l.take)
            continue;
        l.opacity = m->opacity.load();
        l.master = m->master.load();
        l.blend = m->layer.blend;
        l.layout = m->layer.layout;
        l.hide = m->layer.silent == 2 || (m->layer.silent == 0 && !bottom);
        if (isVideoFile(l.take->videoPath))
            bottom = false;
        out.push_back(std::move(l));
    }
}

} // namespace tobo
