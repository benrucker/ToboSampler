#include "Compose.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tobo {

bool Scene::operator==(const Scene &o) const
{
    if (n != o.n || layers != o.layers)
        return false;
    for (int i = 0; i < 16; ++i)
        if (slot[i].head != o.slot[i].head || slot[i].weight != o.slot[i].weight || slot[i].turn != o.slot[i].turn)
            return false;
    return true;
}

Compositor::Compositor() {}
Compositor::~Compositor() {}

bool Compositor::setFile(const std::string &path)
{
    if (path == m_path)
        return m_ok;
    for (auto &s : m_src)
        s.reset();
    m_path = path;
    m_ok = false;
    m_info = VideoInfo{};
    if (path.empty() || !isVideoFile(path))
        return false;
    m_src[0].reset(new VideoSource);
    if (!m_src[0]->open(path, 0, (size_t)96 << 20)) {
        m_src[0].reset();
        return false;
    }
    m_info = m_src[0]->info();
    m_ok = true;
    return true;
}

VideoSource *Compositor::source(int slot, int total)
{
    if (!m_ok || slot < 0 || slot >= 16)
        return nullptr;
    if (!m_src[slot]) {
        // Many pictures at once: each decoder on fewer threads, each keeping less.
        std::unique_ptr<VideoSource> s(new VideoSource);
        if (!s->open(m_path, total <= 4 ? 2 : 1, (size_t)24 << 20))
            return nullptr;
        m_src[slot] = std::move(s);
    }
    return m_src[slot].get();
}

static inline void mix(uint8_t *d, const uint8_t *s, int a)
{
    d[0] = (uint8_t)(d[0] + (((int)s[0] - d[0]) * a >> 8));
    d[1] = (uint8_t)(d[1] + (((int)s[1] - d[1]) * a >> 8));
    d[2] = (uint8_t)(d[2] + (((int)s[2] - d[2]) * a >> 8));
    d[3] = 255;
}

void Compositor::blit(int slot, int total, const SlotView &v, uint8_t *dst, int stride, int x, int y, int w, int h, double alpha)
{
    if (w < 1 || h < 1 || !(v.head >= 0))
        return;
    VideoSource *src = source(slot, total);
    if (!src)
        return;
    const double sw = m_info.width, sh = m_info.height;
    const int a = (int)std::lround(std::min(1.0, std::max(0.0, alpha)) * 256);
    if (a <= 0)
        return;
    const int o = v.turn;

    if (o <= 0) {
        const double k = std::min(w / sw, h / sh);
        const int dw = std::max(1, std::min(w, (int)std::lround(sw * k)));
        const int dh = std::max(1, std::min(h, (int)std::lround(sh * k)));
        const uint8_t *px = src->frameAt(v.head, dw, dh);
        if (!px)
            return;
        const int ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;
        for (int r = 0; r < dh; ++r) {
            uint8_t *d = dst + (size_t)(oy + r) * stride + (size_t)ox * 4;
            const uint8_t *s = px + (size_t)r * dw * 4;
            if (a >= 256) {
                memcpy(d, s, (size_t)dw * 4);
                for (int c = 0; c < dw; ++c)
                    d[c * 4 + 3] = 255;
            } else {
                for (int c = 0; c < dw; ++c)
                    mix(d + c * 4, s + c * 4, a);
            }
        }
        return;
    }

    const int r = o % 4;
    const bool side = (r == 1 || r == 3);
    const double rw = side ? sh : sw, rh = side ? sw : sh;
    const double k = side ? std::max(w / rw, h / rh) : std::min(w / rw, h / rh);
    const int SW = std::max(1, (int)std::lround(sw * k)), SH = std::max(1, (int)std::lround(sh * k));
    const int dw = std::max(1, std::min(w, (int)std::lround(rw * k)));
    const int dh = std::max(1, std::min(h, (int)std::lround(rh * k)));
    const uint8_t *px = src->frameAt(v.head, SW, SH);
    if (!px)
        return;
    int aU = 1, aV = 0, bU = 0, bV = 1;
    if (r == 1) { aU = 0; aV = 1; bU = -1; bV = 0; }
    else if (r == 2) { aU = -1; aV = 0; bU = 0; bV = -1; }
    else if (r == 3) { aU = 0; aV = -1; bU = 1; bV = 0; }
    if (o >= 4) { aU = -aU; aV = -aV; }

    const int ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;
    for (int py = 0; py < dh; ++py) {
        const double dy = py + 0.5 - dh * 0.5;
        uint8_t *d = dst + (size_t)(oy + py) * stride + (size_t)ox * 4;
        for (int pxl = 0; pxl < dw; ++pxl) {
            const double dx = pxl + 0.5 - dw * 0.5;
            int u = (int)std::floor(SW * 0.5 + aU * dx + aV * dy);
            int vv = (int)std::floor(SH * 0.5 + bU * dx + bV * dy);
            u = std::min(SW - 1, std::max(0, u));
            vv = std::min(SH - 1, std::max(0, vv));
            const uint8_t *s = px + ((size_t)vv * SW + u) * 4;
            if (a >= 256) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                mix(d, s, a);
            }
            d += 4;
        }
    }
}

void Compositor::render(const Scene &scene, uint8_t *dst, int w, int h, int stride)
{
    for (int r = 0; r < h; ++r) {
        uint32_t *row = (uint32_t *)(dst + (size_t)r * stride);
        std::fill(row, row + w, 0xFF000000u);
    }
    if (!m_ok)
        return;
    const int n = std::min(16, std::max(1, scene.n));

    if (n == 1) {
        blit(0, 1, scene.slot[0], dst, stride, 0, 0, w, h, 1.0);
        return;
    }

    if (scene.layers) {
        // A running average: each layer over the ones before it, by its share of the weight so far.
        double ws = 0;
        for (int k = 0; k < n; ++k) {
            const SlotView &v = scene.slot[k];
            if (!(v.head >= 0) || !(v.weight > 0))
                continue;
            ws += v.weight;
            blit(k, n, v, dst, stride, 0, 0, w, h, v.weight / ws);
        }
        return;
    }

    const int cols = (int)std::ceil(std::sqrt((double)n) - 1e-9);
    const int rows = (int)std::ceil((double)n / cols - 1e-9);
    for (int k = 0; k < n; ++k) {
        const int c = k % cols, r = k / cols;
        const int x0 = c * w / cols, x1 = (c + 1) * w / cols;
        const int y0 = r * h / rows, y1 = (r + 1) * h / rows;
        blit(k, n, scene.slot[k], dst, stride, x0, y0, x1 - x0, y1 - y0, 1.0);
    }
}

} // namespace tobo
