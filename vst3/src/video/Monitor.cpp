#include "Monitor.h"

#include <algorithm>
#include <cmath>

namespace tobo {

Monitor::Monitor(Engine &engine) : juce::Thread("TOBO monitor"), m_engine(engine)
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
    Compositor comp;
    Scene last;
    int lastW = 0, lastH = 0;
    bool drawn = false;
    double fileCount = -1;
    int sinceCheck = 1000, idle = 0;
    std::string path;
    double g[100];

    while (!threadShouldExit()) {
        int cw = 0, ch = 0, aw = 0, ah = 0;
        {
            const juce::ScopedLock lock(m_lock);
            for (auto &c : m_clients) {
                cw = std::max(cw, c.second.first);
                ch = std::max(ch, c.second.second);
            }
            aw = m_aspectW;
            ah = m_aspectH;
        }

        if (!m_engine.isLoaded()) {
            wait(200);
            continue;
        }

        // Which file: the sampler counts up when it loads one.
        const double count = m_engine.gmem(98);
        if (count != fileCount || ++sinceCheck > 60) {
            fileCount = count;
            sinceCheck = 0;
            std::string now = m_engine.loadedPath();
            if (now != path) {
                path = now;
                drawn = false;
                if (cw > 0)
                    comp.setFile(isVideoFile(path) ? path : std::string());
                else
                    comp.setFile(std::string());
                const VideoInfo vi = comp.info();
                const juce::ScopedLock lock(m_lock);
                m_status = Status{};
                m_status.video = isVideoFile(path);
                m_status.file = juce::File(juce::String::fromUTF8(path.c_str())).getFileName();
                m_status.width = vi.width;
                m_status.height = vi.height;
                m_status.fps = vi.fps;
                m_status.duration = vi.duration;
                if (!comp.ok())
                    m_image = juce::Image();
                sendChangeMessage();
            }
        }

        if (cw < 8 || ch < 8) {
            // Nobody looking: after a while the decoders are let go.
            if (++idle == 150) {
                comp.setFile(std::string());
                drawn = false;
            }
            wait(100);
            continue;
        }
        idle = 0;
        if (!comp.ok() && isVideoFile(path) && comp.file() != path) {
            comp.setFile(path);
            const VideoInfo vi = comp.info();
            const juce::ScopedLock lock(m_lock);
            m_status.width = vi.width;
            m_status.height = vi.height;
            m_status.fps = vi.fps;
            m_status.duration = vi.duration;
            drawn = false;
        }
        if (!comp.ok()) {
            wait(100);
            continue;
        }

        // Where everything is right now.
        Scene scene;
        const int nvid = (int)std::floor(m_engine.gmem(91) + 0.5);
        m_engine.readGmem(9300, g, 100);
        if (nvid >= 2) {
            scene.n = std::min(16, nvid);
            scene.layers = g[80] == 1;
            const int turn0 = (int)std::floor(g[81] + 0.5);
            for (int k = 0; k < scene.n; ++k) {
                SlotView &v = scene.slot[k];
                v.head = g[k];
                v.weight = g[16 + k] == 1 ? std::min(1.0, std::max(0.0, g[64 + k])) : 0.0;
                v.turn = scene.layers ? turn0 : (int)std::floor(g[81 + k] + 0.5);
                v.turn = std::min(7, std::max(0, v.turn));
            }
        } else {
            scene.n = 1;
            scene.slot[0].head = std::max(0.0, m_engine.gmem(1));
            scene.slot[0].turn = std::min(7, std::max(0, (int)std::floor(g[81] + 0.5)));
        }

        // The canvas: the asked shape, as large as the largest looker (no larger than full HD).
        const VideoInfo vi = comp.info();
        const double sw = aw > 0 && ah > 0 ? aw : vi.width, sh = aw > 0 && ah > 0 ? ah : vi.height;
        cw = std::min(cw, 1920);
        ch = std::min(ch, 1080);
        const double k = std::min(cw / sw, ch / sh);
        const int W = std::max(16, (int)std::lround(sw * k)), H = std::max(16, (int)std::lround(sh * k));

        if (!drawn || scene != last || W != lastW || H != lastH) {
            juce::Image img(juce::Image::ARGB, W, H, false, juce::SoftwareImageType());
            {
                juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
                comp.render(scene, bd.data, W, H, bd.lineStride);
            }
            last = scene;
            lastW = W;
            lastH = H;
            drawn = true;
            {
                const juce::ScopedLock lock(m_lock);
                m_image = img;
                m_status.mode = scene.n == 1 ? 1 : (scene.layers ? 3 : 2);
                m_status.n = scene.n;
            }
            sendChangeMessage();
        }
        wait(12);
    }
}

} // namespace tobo
