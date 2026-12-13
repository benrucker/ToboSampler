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
    m_unused[slot] = 0;
    return m_src[slot].get();
}

static inline void mix(uint8_t *d, const uint8_t *s, int a)
{
    d[0] = (uint8_t)(d[0] + (((int)s[0] - d[0]) * a >> 8));
    d[1] = (uint8_t)(d[1] + (((int)s[1] - d[1]) * a >> 8));
    d[2] = (uint8_t)(d[2] + (((int)s[2] - d[2]) * a >> 8));
    d[3] = 255;
}

void Compositor::blit(int slot, int total, const SlotView &v, const Frame &f, int x, int y, int w, int h, double alpha)
{
    if (w < 1 || h < 1 || !(v.head >= 0))
        return;
    const int o = v.turn;
    if (f.mirrorAboutMiddle && o >= 4)
        x = f.w - (x + w);                              // (the picture changes sides as it turns over)
    if (x >= f.w || y >= f.h || x + w <= 0 || y + h <= 0)
        return;
    VideoSource *src = source(slot, total);
    if (!src)
        return;
    const double sw = m_info.width, sh = m_info.height;
    const int a = (int)std::lround(std::min(1.0, std::max(0.0, alpha)) * 256);
    if (a <= 0)
        return;

    // The picture at the size it has in the frame (SW x SH, before it is turned), and the part of the area it
    // covers (dw x dh): upright it fits inside, on its side it fills the area and loses its ends.
    const int r = o > 0 ? o % 4 : 0;
    const bool side = (r == 1 || r == 3);
    const double rw = side ? sh : sw, rh = side ? sw : sh;
    const double k = side ? std::max(w / rw, h / rh) : std::min(w / rw, h / rh);
    const int SW = std::max(1, (int)std::lround(sw * k)), SH = std::max(1, (int)std::lround(sh * k));
    const int dw = std::max(1, std::min(w, (int)std::lround(rw * k)));
    const int dh = std::max(1, std::min(h, (int)std::lround(rh * k)));
    const int ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;
    const int c0 = std::max(0, -ox), c1 = std::min(dw, f.w - ox);
    const int r0 = std::max(0, -oy), r1 = std::min(dh, f.h - oy);
    if (c0 >= c1 || r0 >= r1)
        return;

    // A picture much larger than the frame (scaled up, most of it outside) is asked of the decoder smaller than
    // that, and drawn from those pixels.
    const double most = (total <= 4 ? 4.0 : 2.0) * std::max((double)f.w * f.h, 640.0 * 360.0);
    const double q = std::min(1.0, std::sqrt(most / ((double)SW * SH)));
    const int DW = q < 1 ? std::max(1, (int)std::lround(SW * q)) : SW;
    const int DH = q < 1 ? std::max(1, (int)std::lround(SH * q)) : SH;
    const uint8_t *px = src->frameAt(v.head, DW, DH);
    if (!px)
        return;

    if (o <= 0 && DW == dw && DH == dh) {
        for (int row = r0; row < r1; ++row) {
            uint8_t *d = f.px + (size_t)(oy + row) * f.stride + (size_t)(ox + c0) * 4;
            const uint8_t *s = px + ((size_t)row * dw + c0) * 4;
            const int n = c1 - c0;
            if (a >= 256) {
                memcpy(d, s, (size_t)n * 4);
                for (int c = 0; c < n; ++c)
                    d[c * 4 + 3] = 255;
            } else {
                for (int c = 0; c < n; ++c)
                    mix(d + c * 4, s + c * 4, a);
            }
        }
        return;
    }

    int aU = 1, aV = 0, bU = 0, bV = 1;
    if (r == 1) { aU = 0; aV = 1; bU = -1; bV = 0; }
    else if (r == 2) { aU = -1; aV = 0; bU = 0; bV = -1; }
    else if (r == 3) { aU = 0; aV = -1; bU = 1; bV = 0; }
    if (o >= 4) { aU = -aU; aV = -aV; }

    const bool exact = DW == SW && DH == SH;
    const double qu = (double)DW / SW, qv = (double)DH / SH;
    for (int py = r0; py < r1; ++py) {
        const double dy = py + 0.5 - dh * 0.5;
        uint8_t *d = f.px + (size_t)(oy + py) * f.stride + (size_t)(ox + c0) * 4;
        for (int pxl = c0; pxl < c1; ++pxl, d += 4) {
            const double dx = pxl + 0.5 - dw * 0.5;
            const double fu = SW * 0.5 + aU * dx + aV * dy, fv = SH * 0.5 + bU * dx + bV * dy;
            if (exact) {
                const int u = std::min(SW - 1, std::max(0, (int)std::floor(fu)));
                const int vv = std::min(SH - 1, std::max(0, (int)std::floor(fv)));
                const uint8_t *s = px + ((size_t)vv * SW + u) * 4;
                if (a >= 256) {
                    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
                } else {
                    mix(d, s, a);
                }
                continue;
            }
            // between the four pixels around that point
            const double gu = std::min(DW - 1.0, std::max(0.0, fu * qu - 0.5)), gv = std::min(DH - 1.0, std::max(0.0, fv * qv - 0.5));
            const int u0 = (int)gu, v0 = (int)gv;
            const int u1 = std::min(DW - 1, u0 + 1), v1 = std::min(DH - 1, v0 + 1);
            const int tu = (int)((gu - u0) * 256), tv = (int)((gv - v0) * 256);
            const uint8_t *s00 = px + ((size_t)v0 * DW + u0) * 4, *s01 = px + ((size_t)v0 * DW + u1) * 4;
            const uint8_t *s10 = px + ((size_t)v1 * DW + u0) * 4, *s11 = px + ((size_t)v1 * DW + u1) * 4;
            uint8_t s[4];
            for (int i = 0; i < 3; ++i) {
                const int top = s00[i] * 256 + (s01[i] - s00[i]) * tu, bottom = s10[i] * 256 + (s11[i] - s10[i]) * tu;
                s[i] = (uint8_t)((top * 256 + (bottom - top) * tv) >> 16);
            }
            if (a >= 256) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                mix(d, s, a);
            }
        }
    }
}

Layout Layout::limited() const
{
    const auto within = [](double v, double lo, double hi, double otherwise) { return v >= lo && v <= hi ? v : v < lo ? lo : v > hi ? hi : otherwise; };
    Layout l;
    l.x = within(x, -1.0, 1.0, 0.0);
    l.y = within(y, -1.0, 1.0, 0.0);
    l.scale = within(scale, 0.1, 4.0, 1.0);
    l.pivot = pivot == 1 ? 1 : 0;
    l.cols = std::min(16, std::max(0, cols));
    l.rows = std::min(16, std::max(0, rows));
    return l;
}

void Layout::grid(int n, int &c, int &r) const
{
    n = std::min(16, std::max(1, n));
    const int wantC = std::min(16, std::max(0, cols)), wantR = std::min(16, std::max(0, rows));
    c = wantC > 0 ? wantC : wantR > 0 ? (n + wantR - 1) / wantR : (int)std::ceil(std::sqrt((double)n) - 1e-9);
    c = std::max(1, c);
    // (more pictures than the grid was given cells: it grows downwards, none is left out)
    r = std::max(wantR, (n + c - 1) / c);
}

void Compositor::render(const Scene &scene, uint8_t *dst, int w, int h, int stride, Ground ground, const Layout &layout)
{
    if (ground != Ground::Keep) {
        const uint32_t under = ground == Ground::Black ? 0xFF000000u : 0u;
        for (int r = 0; r < h; ++r) {
            uint32_t *row = (uint32_t *)(dst + (size_t)r * stride);
            std::fill(row, row + w, under);
        }
    }
    if (!m_ok || w < 1 || h < 1)
        return;
    const int n = std::min(16, std::max(1, scene.n));

    // The decoders of pictures that are no longer shown (fewer notes than before) are let go after a while.
    for (int k = std::max(1, n); k < 16; ++k)
        if (m_src[k] && ++m_unused[k] > 600)
            m_src[k].reset();

    // The area the pictures share: the frame, scaled and moved.
    const Layout lay = layout.limited();
    const int aw = std::max(1, (int)std::lround(w * lay.scale)), ah = std::max(1, (int)std::lround(h * lay.scale));
    const int ax = (int)std::lround(w * (0.5 + lay.x) - aw * 0.5), ay = (int)std::lround(h * (0.5 + lay.y) - ah * 0.5);
    const Frame f{dst, stride, w, h, lay.pivot == 1};

    if (n == 1) {
        blit(0, 1, scene.slot[0], f, ax, ay, aw, ah, 1.0);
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
            blit(k, n, v, f, ax, ay, aw, ah, v.weight / ws);
        }
        return;
    }

    int cols, rows;
    lay.grid(n, cols, rows);
    for (int k = 0; k < n; ++k) {
        const int c = k % cols, r = k / cols;
        const int x0 = c * aw / cols, x1 = (c + 1) * aw / cols;
        const int y0 = r * ah / rows, y1 = (r + 1) * ah / rows;
        blit(k, n, scene.slot[k], f, ax + x0, ay + y0, x1 - x0, y1 - y0, 1.0);
    }
}

// ---------------------------------------------------------------- the stack

Compositor *LayerStack::layer(uint64_t key, const std::string &path)
{
    std::unique_ptr<Compositor> &c = m_comp[key];
    if (!c)
        c.reset(new Compositor);
    return c->setFile(path) ? c.get() : nullptr;
}

void LayerStack::keepOnly(const std::vector<uint64_t> &keys)
{
    for (auto it = m_comp.begin(); it != m_comp.end();) {
        if (std::find(keys.begin(), keys.end(), it->first) == keys.end())
            it = m_comp.erase(it);
        else
            ++it;
    }
}

static bool showsAnything(const Scene &s)
{
    const int n = std::min(16, std::max(1, s.n));
    for (int k = 0; k < n; ++k) {
        const SlotView &v = s.slot[k];
        if (v.head >= 0 && (n == 1 || !s.layers || v.weight > 0))
            return true;
    }
    return false;
}

static inline int blendOf(int mode, int d, int s)
{
    switch ((Blend)mode) {
    case Blend::Screen: return 255 - ((255 - d) * (255 - s) + 127) / 255;
    case Blend::Add: return std::min(255, d + s);
    case Blend::Multiply: return (d * s + 127) / 255;
    case Blend::Lighten: return std::max(d, s);
    case Blend::Darken: return std::min(d, s);
    case Blend::Difference: return std::abs(d - s);
    default: return s;
    }
}

// `src` (see-through where its alpha is 0) onto `dst`.
static void blendOnto(uint8_t *dst, int dstStride, const uint8_t *src, int w, int h, int op, int mode)
{
    for (int r = 0; r < h; ++r) {
        uint8_t *d = dst + (size_t)r * dstStride;
        const uint8_t *s = src + (size_t)r * w * 4;
        for (int c = 0; c < w; ++c, d += 4, s += 4) {
            if (!s[3])
                continue;
            for (int i = 0; i < 3; ++i) {
                const int b = blendOf(mode, d[i], s[i]);
                d[i] = (uint8_t)(d[i] + ((b - d[i]) * op >> 8));
            }
        }
    }
}

void LayerStack::render(const std::vector<LayerView> &layers, uint8_t *dst, int w, int h, int stride, double master)
{
    for (int r = 0; r < h; ++r) {
        uint32_t *row = (uint32_t *)(dst + (size_t)r * stride);
        std::fill(row, row + w, 0xFF000000u);
    }
    const uint32_t all = (uint32_t)std::lround(std::min(1.0, std::max(0.0, master)) * 256);
    if (all == 0)
        return;
    bool untouched = true;
    for (const LayerView &v : layers) {
        Compositor *c = layer(v.key, v.path);
        const int op = (int)std::lround(std::min(1.0, std::max(0.0, v.opacity)) * 256);
        if (!c || op <= 0 || !showsAnything(v.scene))
            continue;
        // (the grain video's pictures are an average of their own: over another layer they are made apart first)
        const bool average = v.scene.layers && v.scene.n > 1;
        const bool straight = v.blend == (int)Blend::Normal && op >= 256 && (!average || untouched);
        untouched = false;
        if (straight) {
            c->render(v.scene, dst, w, h, stride, Compositor::Ground::Keep, v.layout);
            continue;
        }
        m_scratch.resize((size_t)w * h * 4);
        c->render(v.scene, m_scratch.data(), w, h, w * 4, Compositor::Ground::Clear, v.layout);
        blendOnto(dst, stride, m_scratch.data(), w, h, op, v.blend);
    }
    if (all >= 256 || untouched)
        return;
    for (int r = 0; r < h; ++r) {
        uint32_t *row = (uint32_t *)(dst + (size_t)r * stride);
        for (int x = 0; x < w; ++x) {
            const uint32_t p = row[x];
            row[x] = 0xFF000000u | ((((p & 0x00FF00FFu) * all) >> 8) & 0x00FF00FFu) | ((((p & 0x0000FF00u) * all) >> 8) & 0x0000FF00u);
        }
    }
}

} // namespace tobo
