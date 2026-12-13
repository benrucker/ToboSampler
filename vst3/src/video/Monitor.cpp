#include "Monitor.h"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace tobo {

// One set of decoders for the whole host. Every sampler has a monitor, and each of them used to open the files of all
// the others for itself: n samplers looked at from n windows were n * n decoders, each keeping its pictures. Now the
// monitors draw from the same ones, in turn, and a picture one of them has just made does for the others too.
namespace {

struct Shared {
    std::mutex lock;
    LayerStack stack;

    struct Looker {
        int w = 0, h = 0;              // the pixels it has (0: it is not looking)
        std::vector<uint64_t> keys;    // whose files it needs open
    };
    std::map<const void *, Looker> lookers;

    // The last picture made of each kind asked for.
    struct Shot {
        uint64_t scope = 0;            // 0: the whole stage; else the one sampler's
        int w = 0, h = 0;
        std::vector<LayerView> views;
        double master = 1;
        juce::Image image;
        juce::uint32 made = 0, used = 0;
    };
    std::vector<Shot> shots;

    // (under the lock) The files nobody needs any more are closed; with nobody looking, the pictures go too.
    void tidy()
    {
        std::vector<uint64_t> keys;
        bool anyone = false;
        for (auto &l : lookers) {
            keys.insert(keys.end(), l.second.keys.begin(), l.second.keys.end());
            anyone = anyone || l.second.w > 0;
        }
        stack.keepOnly(keys);
        if (!anyone)
            shots.clear();
    }

    // (under the lock) The picture of `views`: the one just made if it shows the same, or was made a moment ago by
    // another monitor (which then says what it shows: `views` and `master` become that); else a new one.
    juce::Image picture(uint64_t scope, std::vector<LayerView> &views, double &master, int w, int h)
    {
        const juce::uint32 now = juce::Time::getMillisecondCounter();
        for (size_t i = shots.size(); i-- > 0;)
            if (now - shots[i].used > 2000)
                shots.erase(shots.begin() + (std::ptrdiff_t)i);
        Shot *shot = nullptr;
        for (Shot &s : shots)
            if (s.scope == scope && s.w == w && s.h == h)
                shot = &s;
        if (!shot) {
            shots.emplace_back();
            shot = &shots.back();
            shot->scope = scope;
            shot->w = w;
            shot->h = h;
        }
        shot->used = now;
        const bool same = shot->image.isValid() && shot->master == master && shot->views == views;
        if (!same && !(shot->image.isValid() && now - shot->made < 10)) {
            juce::Image img(juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
            {
                juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
                stack.render(views, bd.data, w, h, bd.lineStride, master);
            }
            shot->image = img;
            shot->views = views;
            shot->master = master;
            shot->made = juce::Time::getMillisecondCounter();
            return img;
        }
        views = shot->views;
        master = shot->master;
        return shot->image;
    }
};

// (never taken down: the host unloads the plugin with it empty)
Shared &shared()
{
    static Shared *s = new Shared;
    return *s;
}

} // namespace

Monitor::Monitor(Engine &engine, StageMember &member) : juce::Thread("TOBO monitor"), m_engine(&engine), m_member(&member)
{
    startThread(juce::Thread::Priority::low);
}

Monitor::Monitor() : juce::Thread("TOBO monitor")
{
    startThread(juce::Thread::Priority::low);
}

Monitor::~Monitor()
{
    stopThread(4000);
    Shared &host = shared();
    const std::lock_guard<std::mutex> held(host.lock);
    host.lookers.erase(this);
    host.tidy();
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

bool Monitor::sizeOf(uint64_t uid, int &width, int &height)
{
    const juce::ScopedLock lock(m_lock);
    for (const Sized &s : m_sizes) {
        if (s.uid == uid && s.width > 0 && s.height > 0) {
            width = s.width;
            height = s.height;
            return true;
        }
    }
    return false;
}

void Monitor::run()
{
    Shared &host = shared();
    std::vector<LiveLayer> live;
    std::vector<LayerView> views, last;
    std::vector<uint64_t> keys;
    std::vector<Sized> sizes;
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
            all = m_all;
        }
        Stage::get().frame().pixels(aw, ah);

        if (m_engine && !m_engine->isLoaded()) {
            wait(200);
            continue;
        }
        const bool looking = cw >= 8 && ch >= 8;

        // Everyone on the stage (nobody looking: this sampler alone, for the name of its file).
        if (looking && all)
            Stage::get().live(live, nullptr);
        else if (m_member)
            Stage::get().live(live, m_member);
        else
            live.clear();
        const LiveLayer *mine = nullptr;
        for (const LiveLayer &l : live)
            if (m_member && l.uid == m_member->uid)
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
            // Nobody looking: it asks for no pixels from now on, and after a while its files are let go.
            ++idle;
            if (idle == 1 || idle == 150) {
                const std::lock_guard<std::mutex> held(host.lock);
                Shared::Looker &me = host.lookers[this];
                me.w = me.h = 0;
                if (idle == 150) {
                    me.keys.clear();
                    drawn = false;
                    measured = false;
                }
                host.tidy();
            }
            wait(100);
            continue;
        }
        idle = 0;

        // (the decoders are everyone's: one monitor at a time)
        std::unique_lock<std::mutex> held(host.lock);
        Shared::Looker &me = host.lookers[this];
        me.w = cw;
        me.h = ch;

        // The pictures of everyone in view, from the bottom up.
        views.clear();
        keys.clear();
        sizes.clear();
        double master = 1;
        for (const LiveLayer &l : live) {
            master *= l.master;
            if (!l.video)
                continue;
            keys.push_back(l.uid);
            Compositor *c = host.stack.layer(l.uid, l.path);
            if (!c)
                continue;
            sizes.push_back({l.uid, c->info().width, c->info().height});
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
        me.keys = keys;
        host.tidy();
        {
            const juce::ScopedLock lock(m_lock);
            if (!(sizes == m_sizes))
                m_sizes = sizes;
        }

        if (views.empty()) {
            held.unlock();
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

        // The canvas: the shape of the stage's frame (else the bottom picture's), as large as the largest looker (no larger than full HD).
        const VideoInfo vi = host.stack.layer(views[0].key, views[0].path)->info();
        const double sw = aw > 0 && ah > 0 ? aw : vi.width, sh = aw > 0 && ah > 0 ? ah : vi.height;
        for (auto &l : host.lookers) {        // (of every sampler's lookers: the decoders keep pictures of one size)
            cw = std::max(cw, l.second.w);
            ch = std::max(ch, l.second.h);
        }
        cw = std::min(cw, 1920);
        ch = std::min(ch, 1080);
        const double k = std::min(cw / sw, ch / sh);
        const int W = std::max(16, (int)std::lround(sw * k)), H = std::max(16, (int)std::lround(sh * k));

        if (!drawn || W != lastW || H != lastH || master != lastMaster || !(views == last)) {
            const juce::Image img = host.picture(all || !m_member ? 0 : m_member->uid, views, master, W, H);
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
        held.unlock();
        wait(12);
    }
}

} // namespace tobo
