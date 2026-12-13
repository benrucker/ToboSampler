#include "Monitor.h"

#include <algorithm>
#include <cmath>

namespace tobo {

Monitor::Monitor(Engine &engine, StageMember &member) : juce::Thread("TOBO monitor"), m_engine(engine), m_member(member)
{
    startThread(juce::Thread::Priority::low);
}

Monitor::~Monitor()
{
    stopThread(4000);
}

void Monitor::setClient(void *who, int w, int h)
{
    {
        const juce::ScopedLock lock(m_lock);
        m_clients[who] = {w, h};
    }
    notify();
}

void Monitor::removeClient(void *who)
{
    const juce::ScopedLock lock(m_lock);
    m_clients.erase(who);
}

void Monitor::setAspect(int w, int h)
{
    const juce::ScopedLock lock(m_lock);
    m_aspectW = w;
    m_aspectH = h;
}

void Monitor::setAll(bool all)
{
    {
        const juce::ScopedLock lock(m_lock);
        m_all = all;
    }
    notify();
}

juce::Image Monitor::image()
{
    const juce::ScopedLock lock(m_lock);
    return m_image;
}

Monitor::Status Monitor::status()
{
    const juce::ScopedLock lock(m_lock);
    return m_status;
}

void Monitor::run()
{
    LayerStack stack;
    std::vector<LiveLayer> live;
    std::vector<LayerView> views, last;
    std::vector<uint64_t> keys;
    int lastW = 0, lastH = 0;
    double lastMaster = 1;
    bool drawn = false, told = false, measured = false;
    int idle = 0;
    std::string path;

    while (!threadShouldExit()) {
        int cw = 0, ch = 0, aw = 0, ah = 0;
        bool all = true;
        {
            const juce::ScopedLock lock(m_lock);
            for (auto &c : m_clients) {
                cw = std::max(cw, c.second.first);
                ch = std::max(ch, c.second.second);
            }
            aw = m_aspectW;
            ah = m_aspectH;
            all = m_all;
        }

        if (!m_engine.isLoaded()) {
            wait(200);
            continue;
        }
        const bool looking = cw >= 8 && ch >= 8;

        // Everyone on the stage (nobody looking: this sampler alone, for the name of its file).
        Stage::get().live(live, looking && all ? nullptr : &m_member);
        const LiveLayer *mine = nullptr;
        for (const LiveLayer &l : live)
            if (l.uid == m_member.uid)
                mine = &l;

        // This sampler's own file.
        if (mine && (!told || mine->path != path)) {
            path = mine->path;
            told = true;
            measured = false;
            {
                const juce::ScopedLock lock(m_lock);
                Status s;
                s.video = mine->video;
                s.file = juce::File(juce::String::fromUTF8(path.c_str())).getFileName();
                s.picture = m_status.picture;
                s.samplers = m_status.samplers;
                m_status = s;
            }
            sendChangeMessage();
        }

        if (!looking) {
            // Nobody looking: after a while the decoders are let go.
            if (++idle == 150) {
                stack.clear();
                drawn = false;
                measured = false;
            }
            wait(100);
            continue;
        }
        idle = 0;

        // The pictures of everyone in view, from the bottom up.
        views.clear();
        keys.clear();
        double master = 1;
        for (const LiveLayer &l : live) {
            master *= l.master;
            if (!l.video)
                continue;
            keys.push_back(l.uid);
            Compositor *c = stack.layer(l.uid, l.path);
            if (!c)
                continue;
            if (&l == mine && !measured) {
                measured = true;
                const VideoInfo vi = c->info();
                {
                    const juce::ScopedLock lock(m_lock);
                    m_status.width = vi.width;
                    m_status.height = vi.height;
                    m_status.fps = vi.fps;
                    m_status.duration = vi.duration;
                }
                sendChangeMessage();
            }
            LayerView v;
            v.key = l.uid;
            v.path = l.path;
            v.scene = l.shown();
            v.opacity = l.opacity;
            v.blend = l.blend;
            v.layout = l.layout;
            views.push_back(std::move(v));
        }
        stack.keepOnly(keys);

        if (views.empty()) {
            bool tell = false;
            {
                const juce::ScopedLock lock(m_lock);
                if (m_status.picture || m_image.isValid()) {
                    m_image = juce::Image();
                    m_status.picture = false;
                    m_status.samplers = 0;
                    m_status.mode = 0;
                    tell = true;
                }
            }
            if (tell)
                sendChangeMessage();
            drawn = false;
            wait(100);
            continue;
        }

        // The canvas: the asked shape (else the bottom picture's), as large as the largest looker (no larger than full HD).
        const VideoInfo vi = stack.layer(views[0].key, views[0].path)->info();
        const double sw = aw > 0 && ah > 0 ? aw : vi.width, sh = aw > 0 && ah > 0 ? ah : vi.height;
        cw = std::min(cw, 1920);
        ch = std::min(ch, 1080);
        const double k = std::min(cw / sw, ch / sh);
        const int W = std::max(16, (int)std::lround(sw * k)), H = std::max(16, (int)std::lround(sh * k));

        if (!drawn || W != lastW || H != lastH || master != lastMaster || !(views == last)) {
            juce::Image img(juce::Image::ARGB, W, H, false, juce::SoftwareImageType());
            {
                juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
                stack.render(views, bd.data, W, H, bd.lineStride, master);
            }
            last = views;
            lastMaster = master;
            lastW = W;
            lastH = H;
            drawn = true;
            {
                const juce::ScopedLock lock(m_lock);
                m_image = img;
                m_status.picture = true;
                m_status.samplers = (int)views.size();
                const bool own = mine && mine->video && m_status.width > 0;
                m_status.mode = !own ? 0 : mine->scene.n == 1 ? 1 : (mine->scene.layers ? 3 : 2);
                m_status.n = own ? mine->scene.n : 1;
            }
            sendChangeMessage();
        }
        wait(12);
    }
}

} // namespace tobo
