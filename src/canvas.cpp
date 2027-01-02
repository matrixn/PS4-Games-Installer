#include "canvas.hpp"
#include "glow_sprites_embed.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#ifndef PSGI_HOST
#include <orbis/Sysmodule.h>
#endif

namespace psgi {
namespace {
inline uint32_t blend(uint32_t previous, uint32_t color, unsigned alpha) {
    if (alpha == 0) return previous;
    if (alpha >= 255) return 0xff000000u | color;
    const unsigned inv = 256u - alpha;
    const unsigned r = (((color >> 16) & 255u) * alpha + ((previous >> 16) & 255u) * inv) >> 8;
    const unsigned g = (((color >> 8) & 255u) * alpha + ((previous >> 8) & 255u) * inv) >> 8;
    const unsigned b = ((color & 255u) * alpha + (previous & 255u) * inv) >> 8;
    return 0xff000000u | (r << 16) | (g << 8) | b;
}

inline void blendColorSpan(uint32_t* dst, int count, uint32_t color, unsigned alpha) {
    if (count <= 0 || alpha == 0) return;
    if (alpha >= 255) { std::fill(dst, dst + count, 0xff000000u | color); return; }
    const unsigned inv = 256u - alpha;
    const unsigned sr = ((color >> 16) & 255u) * alpha;
    const unsigned sg = ((color >> 8) & 255u) * alpha;
    const unsigned sb = (color & 255u) * alpha;
    for (int i = 0; i < count; ++i) {
        const uint32_t prev = dst[i];
        const unsigned r = (sr + ((prev >> 16) & 255u) * inv) >> 8;
        const unsigned g = (sg + ((prev >> 8) & 255u) * inv) >> 8;
        const unsigned b = (sb + (prev & 255u) * inv) >> 8;
        dst[i] = 0xff000000u | (r << 16) | (g << 8) | b;
    }
}
uint32_t nextCodepoint(const std::string& text, size_t& i) {
    uint32_t first = static_cast<uint8_t>(text[i++]);
    if (first < 128) return first < 32 ? ' ' : first;
    unsigned count = first >= 0xf0 && first <= 0xf4 ? 3 : first >= 0xe0 && first <= 0xef ? 2 : first >= 0xc2 && first <= 0xdf ? 1 : 0;
    uint32_t value = count ? first & ((1u << (6 - count)) - 1) : 0xfffd;
    if (!count || i + count > text.size()) return 0xfffd;
    for (unsigned j = 0; j < count; ++j) {
        uint8_t ch = text[i + j];
        if ((ch & 0xc0) != 0x80) return 0xfffd;
        value = value << 6 | (ch & 63);
    }
    i += count;
    if (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff) || value < (count == 1 ? 0x80u : count == 2 ? 0x800u : 0x10000u)) return 0xfffd;
    return value;
}

// ── Fast Cached Sanctuary Scene & Integer-Blit Glow Sprites ─────────────────
constexpr uint32_t kGroove = 0x040a11u;
constexpr uint32_t kShadow = 0x091320u;
constexpr uint32_t kSteel  = 0x45739eu;
constexpr uint32_t kCyan   = 0x38bdf8u;
constexpr uint32_t kSky    = 0x7dd3fcu;
constexpr uint32_t kIce    = 0xf0f9ffu;
constexpr uint32_t kGold   = 0xe0b254u;
constexpr uint32_t kGoldHi = 0xfff3c8u;
constexpr double   kPi     = 3.14159265358979323846;

inline float hash01(uint32_t s) {
    s ^= s >> 16; s *= 0x7feb352du; s ^= s >> 15; s *= 0x846ca68bu; s ^= s >> 16;
    return float(s & 0x00ffffffu) / float(0x01000000u);
}

inline float evalFlicker(double time, bool animate, uint32_t id, double speed = 1.0) {
    if (!animate) return 0.78f;
    const float p1 = hash01(id * 37u + 11u) * 6.28318f;
    const float p2 = hash01(id * 71u + 29u) * 6.28318f;
    const double t = time * speed;
    const double breath = 0.62 + 0.38 * std::sin(t * 1.15 + p1) * std::cos(t * 0.43 + p2);
    const double cellPos = t * (4.2 + hash01(id * 19u + 7u) * 3.4) + p1;
    const uint32_t cell = uint32_t(std::max(0.0, std::floor(cellPos)));
    const float frac = float(cellPos - double(cell));
    const float sm = frac * frac * (3.0f - 2.0f * frac);
    const float r0 = hash01(id * 131u + cell * 17u);
    const float r1 = hash01(id * 131u + (cell + 1u) * 17u);
    const float rnd = r0 + (r1 - r0) * sm;
    float spark = 0.90f;
    if (rnd < 0.14f) spark = 0.40f + (rnd / 0.14f) * 0.42f;
    else if (rnd > 0.84f) spark = 1.0f + ((rnd - 0.84f) / 0.16f) * 0.35f;
    return std::clamp(float(breath * spark), 0.28f, 1.18f);
}

// Pure integer additive blit of a tiny pre-baked mask sprite (zero sqrt/atan2/pow/float!).
inline void addMask(uint32_t* dstBuf, int dstX, int dstY, int w, int h,
                    const uint8_t* mask, uint32_t color, unsigned scale256) {
    if (scale256 < 4 || w <= 0 || h <= 0) return;
    const int sr = (color >> 16) & 255u;
    const int sg = (color >> 8) & 255u;
    const int sb = color & 255u;
    const int y0 = std::max(0, dstY), y1 = std::min(Canvas::Height, dstY + h);
    const int x0 = std::max(0, dstX), x1 = std::min(Canvas::Width, dstX + w);
    for (int y = y0; y < y1; ++y) {
        const uint8_t* mrow = mask + size_t(y - dstY) * w + (x0 - dstX);
        uint32_t* drow = dstBuf + size_t(y) * Canvas::Width + x0;
        const int span = x1 - x0;
        for (int i = 0; i < span; ++i) {
            const unsigned ma = mrow[i];
            if (!ma) continue;
            const unsigned a = (ma * scale256) >> 8;
            if (!a) continue;
            const uint32_t dst = drow[i];
            const unsigned r = std::min(255u, ((dst >> 16) & 255u) + ((sr * a) >> 8));
            const unsigned g = std::min(255u, ((dst >> 8) & 255u) + ((sg * a) >> 8));
            const unsigned b = std::min(255u, (dst & 255u) + ((sb * a) >> 8));
            drow[i] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
}

// Clipped horizontal/vertical blit of a pre-baked dual-channel (halo + core) comet sprite.
struct CometMask {
    int w = 0, h = 0;
    const uint8_t* halo = nullptr;
    const uint8_t* core = nullptr;
};

inline void blitCometH(uint32_t* dstBuf, int headX, int centerY, bool dirRight,
                       const CometMask& cm, uint32_t coreCol, uint32_t haloCol,
                       unsigned scale256, int clipMinX, int clipMaxX) {
    if (scale256 < 6 || !cm.halo || !cm.core) return;
    const int hr = (haloCol >> 16) & 255u, hg = (haloCol >> 8) & 255u, hb = haloCol & 255u;
    const int cr = (coreCol >> 16) & 255u, cg = (coreCol >> 8) & 255u, cb = coreCol & 255u;
    const int startX = dirRight ? (headX - cm.w + 1) : headX;
    const int topY = centerY - cm.h / 2;
    const int x0 = std::max({0, clipMinX, startX});
    const int x1 = std::min({Canvas::Width, clipMaxX, startX + cm.w});
    const int y0 = std::max(0, topY);
    const int y1 = std::min(Canvas::Height, topY + cm.h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; ++y) {
        const int sy = y - topY;
        const uint8_t* hrow = cm.halo + size_t(sy) * cm.w;
        const uint8_t* crow = cm.core + size_t(sy) * cm.w;
        uint32_t* drow = dstBuf + size_t(y) * Canvas::Width;
        for (int x = x0; x < x1; ++x) {
            const int sx = dirRight ? (x - startX) : (cm.w - 1 - (x - startX));
            const unsigned ha = (unsigned(hrow[sx]) * scale256) >> 8;
            const unsigned ca = (unsigned(crow[sx]) * scale256) >> 8;
            if (!ha && !ca) continue;
            const uint32_t dst = drow[x];
            const unsigned r = std::min(255u, ((dst >> 16) & 255u) + ((hr * ha + cr * ca) >> 8));
            const unsigned g = std::min(255u, ((dst >> 8) & 255u) + ((hg * ha + cg * ca) >> 8));
            const unsigned b = std::min(255u, (dst & 255u) + ((hb * ha + cb * ca) >> 8));
            drow[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
}

inline void blitCometV(uint32_t* dstBuf, int centerX, int headY, bool dirDown,
                       const CometMask& cm, uint32_t coreCol, uint32_t haloCol,
                       unsigned scale256, int clipMinY, int clipMaxY) {
    if (scale256 < 6 || !cm.halo || !cm.core) return;
    const int hr = (haloCol >> 16) & 255u, hg = (haloCol >> 8) & 255u, hb = haloCol & 255u;
    const int cr = (coreCol >> 16) & 255u, cg = (coreCol >> 8) & 255u, cb = coreCol & 255u;
    const int startY = dirDown ? (headY - cm.w + 1) : headY;
    const int leftX = centerX - cm.h / 2;
    const int y0 = std::max({0, clipMinY, startY});
    const int y1 = std::min({Canvas::Height, clipMaxY, startY + cm.w});
    const int x0 = std::max(0, leftX);
    const int x1 = std::min(Canvas::Width, leftX + cm.h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; ++y) {
        const int sPos = dirDown ? (y - startY) : (cm.w - 1 - (y - startY));
        uint32_t* drow = dstBuf + size_t(y) * Canvas::Width;
        for (int x = x0; x < x1; ++x) {
            const int sOff = x - leftX;
            const size_t idx = size_t(sOff) * cm.w + sPos;
            const unsigned ha = (unsigned(cm.halo[idx]) * scale256) >> 8;
            const unsigned ca = (unsigned(cm.core[idx]) * scale256) >> 8;
            if (!ha && !ca) continue;
            const uint32_t dst = drow[x];
            const unsigned r = std::min(255u, ((dst >> 16) & 255u) + ((hr * ha + cr * ca) >> 8));
            const unsigned g = std::min(255u, ((dst >> 8) & 255u) + ((hg * ha + cg * ca) >> 8));
            const unsigned b = std::min(255u, (dst & 255u) + ((hb * ha + cb * ca) >> 8));
            drow[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
}

struct MaskLayer {
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<uint8_t> halo;
    std::vector<uint8_t> core;
    uint32_t haloCol = kCyan;
    uint32_t coreCol = kIce;
    uint32_t id = 0;
    double speed = 1.0;
    float peak = 0.8f;
    int pulseIdx = -1; // optional wave activation from a pulse
    float xm = 0.0f;
    uint32_t auraCol = kCyan;
};

struct SunRaySprite {
    int x = 0, y = 0, w = 0, h = 0;
    int tipX = 0, tipY = 0;
    float midDeg = 0.0f;
    std::vector<uint8_t> body;
    std::vector<uint8_t> rim;
};

struct SunSprite {
    float cx = 0, cy = 0, rIn = 0, rOut = 0;
    uint32_t id = 0;
    float auraStr = 0.22f;
    std::vector<SunRaySprite> rays;
};

struct SpiralSprite {
    int x = 0, y = 0, w = 0, h = 0;
    float cx = 0, cy = 0;
    uint32_t id = 0;
    uint32_t auraCol = kCyan;
    std::vector<uint8_t> coil;
    std::vector<std::pair<int16_t, int16_t>> path;
};

struct NodeItem {
    int x = 0, y = 0;
    uint32_t id = 0;
    uint32_t col = kCyan;
    uint32_t coreCol = kIce;
    double speed = 1.0;
};

struct PulseItem {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool horiz = true;
    bool dirPos = true;
    double speed = 180.0;
    double phase = 0.0;
    double trail = 300.0;
    uint32_t coreCol = kIce;
    uint32_t haloCol = kCyan;
    float peak = 0.9f;
    uint32_t flickId = 0;
};

struct SceneCache {
    bool valid = false;
    BgLayout layout = BgLayout::Generic;
    std::vector<uint32_t> base;
    CometMask comet;              // 320x36 Pillow GaussianBlur comet mask
    const uint8_t* disk48 = nullptr;   // 48x48 Pillow GaussianBlur radial glow
    const uint8_t* disk96 = nullptr;   // 96x96 Pillow GaussianBlur mystic aura
    const uint8_t* disk160 = nullptr;  // 160x160 Pillow GaussianBlur wide solar aura
    std::vector<MaskLayer> layers;
    std::vector<SunSprite> suns;
    std::vector<SpiralSprite> spirals;
    std::vector<NodeItem> nodes;
    std::vector<PulseItem> pulses;
    void build(BgLayout target);
};

inline void ensureGlobalSprites(SceneCache& sc) {
    if (sc.comet.halo) return;
    sc.comet.w = glow_sprites::kCometW;
    sc.comet.h = glow_sprites::kCometH;
    sc.comet.halo = glow_sprites::kSpriteCometHalo;
    sc.comet.core = glow_sprites::kSpriteCometCore;
    sc.disk48 = glow_sprites::kSpriteDisk48;
    sc.disk96 = glow_sprites::kSpriteDisk96;
    sc.disk160 = glow_sprites::kSpriteDisk160;
}

void SceneCache::build(BgLayout target) {
    ensureGlobalSprites(*this);
    valid = true;
    layout = target;
    base.assign(size_t(Canvas::Width) * Canvas::Height, 0xff000000u);
    layers.clear(); suns.clear(); spirals.clear(); nodes.clear(); pulses.clear();

    // 1. Crisp, lit steel-slate dome gradient (ZERO fog overlay)
    const float fcx = Canvas::Width * 0.50f, fcy = Canvas::Height * 0.44f;
    const float invRx = 1.0f / (Canvas::Width * 0.64f), invRy = 1.0f / (Canvas::Height * 0.70f);
    for (int y = 0; y < Canvas::Height; ++y) {
        const float dy = (float(y) - fcy) * invRy;
        const float dy2 = dy * dy;
        auto* row = base.data() + size_t(y) * Canvas::Width;
        for (int x = 0; x < Canvas::Width; ++x) {
            const float dx = (float(x) - fcx) * invRx;
            const float d2 = std::min(1.0f, dx * dx + dy2);
            const float lit = 1.0f - d2;
            const uint32_t r = uint32_t(14 + lit * 19.0f);
            const uint32_t g = uint32_t(29 + lit * 30.0f);
            const uint32_t b = uint32_t(48 + lit * 40.0f);
            row[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }

    auto blendBase = [&](int px, int py, uint32_t col, float a01) {
        if (px < 0 || px >= Canvas::Width || py < 0 || py >= Canvas::Height || a01 <= 0.002f) return;
        const unsigned a = unsigned(std::min(1.0f, a01) * 255.0f + 0.5f);
        if (a) base[size_t(py) * Canvas::Width + px] = blend(base[size_t(py) * Canvas::Width + px], col, a);
    };

    auto segDist = [](float px, float py, float x0, float y0, float x1, float y1, float& tOut) -> float {
        const float vx = x1 - x0, vy = y1 - y0;
        const float len2 = vx * vx + vy * vy;
        float t = len2 > 1e-4f ? ((px - x0) * vx + (py - y0) * vy) / len2 : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        tOut = t;
        return std::hypot(px - (x0 + vx * t), py - (y0 + vy * t));
    };

    auto grooveLine = [&](int x0, int y0, int x1, int y1, float halfW = 1.8f) {
        const int pad = int(std::ceil(halfW)) + 4;
        const int minX = std::max(0, std::min(x0, x1) - pad);
        const int maxX = std::min(Canvas::Width - 1, std::max(x0, x1) + pad);
        const int minY = std::max(0, std::min(y0, y1) - pad);
        const int maxY = std::min(Canvas::Height - 1, std::max(y0, y1) + pad);
        if (y0 == y1) {
            const float cy = float(y0);
            for (int y = minY; y <= maxY; ++y) {
                const float d = std::fabs((float(y) + 0.5f) - cy);
                const float core = std::clamp(float(halfW + 0.6f - d), 0.0f, 1.0f);
                const float sh   = std::clamp(float(1.2f - std::fabs((float(y) + 0.5f) - (cy - halfW - 1.0f))), 0.0f, 1.0f);
                const float hi   = std::clamp(float(1.2f - std::fabs((float(y) + 0.5f) - (cy + halfW + 1.0f))), 0.0f, 1.0f);
                for (int x = minX; x <= maxX; ++x) {
                    if (core > 0.0f) blendBase(x, y, kGroove, core * 0.88f);
                    else if (sh > 0.0f) blendBase(x, y, kShadow, sh * 0.55f);
                    else if (hi > 0.0f) blendBase(x, y, kSteel, hi * 0.52f);
                }
            }
            return;
        }
        if (x0 == x1) {
            const float cx = float(x0);
            for (int x = minX; x <= maxX; ++x) {
                const float d = std::fabs((float(x) + 0.5f) - cx);
                const float core = std::clamp(float(halfW + 0.6f - d), 0.0f, 1.0f);
                const float sh   = std::clamp(float(1.2f - std::fabs((float(x) + 0.5f) - (cx - halfW - 1.0f))), 0.0f, 1.0f);
                const float hi   = std::clamp(float(1.2f - std::fabs((float(x) + 0.5f) - (cx + halfW + 1.0f))), 0.0f, 1.0f);
                for (int y = minY; y <= maxY; ++y) {
                    if (core > 0.0f) blendBase(x, y, kGroove, core * 0.88f);
                    else if (sh > 0.0f) blendBase(x, y, kShadow, sh * 0.55f);
                    else if (hi > 0.0f) blendBase(x, y, kSteel, hi * 0.52f);
                }
            }
            return;
        }
        float t = 0.0f;
        const float fx0 = float(x0) + 0.5f, fy0 = float(y0) + 0.5f;
        const float fx1 = float(x1) + 0.5f, fy1 = float(y1) + 0.5f;
        for (int y = minY; y <= maxY; ++y) {
            const float py = float(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = float(x) + 0.5f;
                const float d = segDist(px, py, fx0, fy0, fx1, fy1, t);
                if (d < halfW + 0.6f) blendBase(x, y, kGroove, std::clamp(float(halfW + 0.6f - d), 0.0f, 1.0f) * 0.86f);
                else if (d < halfW + 2.1f) blendBase(x, y, py > fy0 ? kSteel : kShadow, (1.0f - (d - (halfW + 0.6f)) / 1.5f) * 0.44f);
            }
        }
    };

    auto normDeg = [](float d) {
        while (d < 0.0f) d += 360.0f;
        while (d >= 360.0f) d -= 360.0f;
        return d;
    };

    auto grooveArc = [&](float cx, float cy, float r, float a0Deg, float a1Deg, float halfW = 1.8f) {
        const float outer = r + halfW + 2.5f;
        const int minX = std::max(0, int(cx - outer)), maxX = std::min(Canvas::Width - 1, int(cx + outer));
        const int minY = std::max(0, int(cy - outer)), maxY = std::min(Canvas::Height - 1, int(cy + outer));
        float span = a1Deg - a0Deg; if (span < 0) span += 360.0f;
        const bool full = span >= 359.5f;
        const float start = normDeg(a0Deg);
        for (int y = minY; y <= maxY; ++y) {
            const float dy = float(y) + 0.5f - cy;
            for (int x = minX; x <= maxX; ++x) {
                const float dx = float(x) + 0.5f - cx;
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float dr = std::fabs(dist - r);
                if (dr > halfW + 2.4f) continue;
                if (!full && normDeg(normDeg(std::atan2(dy, dx) * float(180.0 / kPi)) - start) > span + 1.5f) continue;
                if (dr < halfW + 0.6f) blendBase(x, y, kGroove, std::clamp(float(halfW + 0.6f - dr), 0.0f, 1.0f) * 0.86f);
                else blendBase(x, y, dist > r ? kSteel : kShadow, (1.0f - (dr - (halfW + 0.6f)) / 1.8f) * 0.48f);
            }
        }
    };

    auto bakeLineGlow = [&](int x0, int y0, int x1, int y1, uint32_t id, uint32_t col, float peak, double speed = 1.0) {
        MaskLayer ml;
        const float glowW = 10.0f, halfW = 1.9f;
        const int pad = int(std::ceil(glowW)) + 1;
        ml.x = std::max(0, std::min(x0, x1) - pad);
        ml.y = std::max(0, std::min(y0, y1) - pad);
        const int ex = std::min(Canvas::Width, std::max(x0, x1) + pad);
        const int ey = std::min(Canvas::Height, std::max(y0, y1) + pad);
        ml.w = std::max(1, ex - ml.x);
        ml.h = std::max(1, ey - ml.y);
        ml.halo.assign(size_t(ml.w) * ml.h, 0);
        ml.core.assign(size_t(ml.w) * ml.h, 0);
        ml.haloCol = col; ml.coreCol = (col == kGold) ? kGoldHi : kIce;
        ml.id = id; ml.speed = speed; ml.peak = peak;
        float t = 0.0f;
        for (int yy = 0; yy < ml.h; ++yy) {
            const float fy = float(ml.y + yy) + 0.5f;
            for (int xx = 0; xx < ml.w; ++xx) {
                const float fx = float(ml.x + xx) + 0.5f;
                const float d = segDist(fx, fy, float(x0), float(y0), float(x1), float(y1), t);
                if (d >= glowW) continue;
                const float env = float(std::pow(std::sin(kPi * double(t)), 0.55));
                const float gn = 1.0f - d / glowW;
                ml.halo[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(gn * gn * 0.62f * env * 255.0f, 0.0f, 255.0f));
                if (d < halfW + 1.0f)
                    ml.core[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(float(halfW + 0.7f - d) * env * 0.88f * 255.0f, 0.0f, 255.0f));
            }
        }
        layers.push_back(std::move(ml));
    };

    auto bakeArcGlow = [&](float cx, float cy, float r, float a0Deg, float a1Deg, uint32_t id,
                           uint32_t col, float peak, double speed = 1.0, float halfW = 2.0f, float glowW = 10.0f) {
        MaskLayer ml;
        const float outer = r + glowW + 1.0f;
        ml.x = std::max(0, int(std::floor(cx - outer)));
        ml.y = std::max(0, int(std::floor(cy - outer)));
        const int ex = std::min(Canvas::Width, int(std::ceil(cx + outer)));
        const int ey = std::min(Canvas::Height, int(std::ceil(cy + outer)));
        ml.w = std::max(1, ex - ml.x);
        ml.h = std::max(1, ey - ml.y);
        ml.halo.assign(size_t(ml.w) * ml.h, 0);
        ml.core.assign(size_t(ml.w) * ml.h, 0);
        ml.haloCol = col; ml.coreCol = (col == kGold) ? kGoldHi : kIce;
        ml.id = id; ml.speed = speed; ml.peak = peak;
        float span = a1Deg - a0Deg; if (span < 0) span += 360.0f;
        const float start = normDeg(a0Deg);
        for (int yy = 0; yy < ml.h; ++yy) {
            const float dy = float(ml.y + yy) + 0.5f - cy;
            for (int xx = 0; xx < ml.w; ++xx) {
                const float dx = float(ml.x + xx) + 0.5f - cx;
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float dr = std::fabs(dist - r);
                if (dr >= glowW) continue;
                const float rel = normDeg(normDeg(std::atan2(dy, dx) * float(180.0 / kPi)) - start);
                if (rel > span) continue;
                const float u = rel / std::max(1.0f, span);
                const float env = float(std::pow(std::sin(kPi * double(u)), 0.5));
                const float gn = 1.0f - dr / glowW;
                ml.halo[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(gn * gn * 0.65f * env * 255.0f, 0.0f, 255.0f));
                if (dr < halfW + 0.9f)
                    ml.core[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(float(halfW + 0.7f - dr) * env * 0.86f * 255.0f, 0.0f, 255.0f));
            }
        }
        layers.push_back(std::move(ml));
    };

    auto bakeNode = [&](int nx, int ny, float r, uint32_t id, uint32_t col, bool diamond = false, double speed = 1.0) {
        const int pad = int(std::ceil(r)) + 4;
        for (int dy = -pad; dy <= pad; ++dy) {
            for (int dx = -pad; dx <= pad; ++dx) {
                const float d = diamond ? float(std::abs(dx) + std::abs(dy)) * 0.88f : std::sqrt(float(dx * dx + dy * dy));
                if (d >= r - 0.2f && d <= r + 1.8f) blendBase(nx + dx, ny + dy, kGroove, 0.86f);
                else if (d > r + 1.8f && d <= r + 2.9f) blendBase(nx + dx, ny + dy, kSteel, 0.48f);
                else if (d < r - 0.1f) blendBase(nx + dx, ny + dy, col, 0.62f);
            }
        }
        nodes.push_back({nx, ny, id, col, (col == kGold) ? kGoldHi : kIce, speed});
    };

    auto bakeWolfTeeth = [&](int x0, int x1, int yBase, int tw, int th, bool pointUp,
                             uint32_t idBase, int pulseIdx, uint32_t auraCol) {
        const float dir = pointUp ? -1.0f : 1.0f;
        const float half = float(tw) * 0.5f;
        int idx = 0;
        for (int x = x0; x + tw <= x1; x += tw, ++idx) {
            const float xl = float(x), xm = float(x) + half, xr = float(x + tw);
            const float yb = float(yBase), yp = float(yBase) + dir * float(th);
            grooveLine(int(xl), int(yb), int(xm), int(yp), 1.4f);
            grooveLine(int(xm), int(yp), int(xr), int(yb), 1.4f);
            MaskLayer ml;
            ml.x = std::max(0, x - 8);
            ml.y = std::max(0, int(std::min(yb, yp)) - 8);
            const int ex = std::min(Canvas::Width, x + tw + 8);
            const int ey = std::min(Canvas::Height, int(std::max(yb, yp)) + 8);
            ml.w = std::max(1, ex - ml.x);
            ml.h = std::max(1, ey - ml.y);
            ml.halo.assign(size_t(ml.w) * ml.h, 0);
            ml.core.assign(size_t(ml.w) * ml.h, 0);
            ml.haloCol = auraCol; ml.coreCol = kGoldHi;
            ml.id = idBase + uint32_t(idx); ml.speed = 0.9; ml.peak = 1.0f;
            ml.pulseIdx = pulseIdx; ml.xm = xm; ml.auraCol = auraCol;
            float t = 0.0f;
            for (int yy = 0; yy < ml.h; ++yy) {
                const float fy = float(ml.y + yy) + 0.5f;
                for (int xx = 0; xx < ml.w; ++xx) {
                    const float fx = float(ml.x + xx) + 0.5f;
                    const float d1 = segDist(fx, fy, xl, yb, xm, yp, t);
                    const float d2 = segDist(fx, fy, xm, yp, xr, yb, t);
                    const float d = std::min(d1, d2);
                    // Subtle inner triangle fill
                    const float frac = std::fabs(fy - yp) / std::max(1.0f, float(th));
                    const bool inside = (fy >= std::min(yb, yp) && fy <= std::max(yb, yp) && std::fabs(fx - xm) <= half * frac);
                    float hA = 0.0f, cA = 0.0f;
                    if (inside) hA = 0.30f * (1.0f - frac * 0.45f);
                    if (d < 7.5f) {
                        const float gn = 1.0f - d / 7.5f;
                        hA = std::max(hA, gn * gn * 0.72f);
                    }
                    if (d < 2.2f) cA = std::clamp(float(1.9f - d), 0.0f, 1.0f) * 0.90f;
                    ml.halo[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(hA * 255.0f, 0.0f, 255.0f));
                    ml.core[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(cA * 255.0f, 0.0f, 255.0f));
                }
            }
            layers.push_back(std::move(ml));
        }
    };

    auto bakeMeander = [&](int xStart, int yBase, int count, int cell, bool dirUp, uint32_t idBase) {
        const int d = dirUp ? -1 : 1;
        const int h = cell * 3;
        for (int i = 0; i < count; ++i) {
            const int x0 = xStart + i * (cell * 4);
            const int pts[5][2] = {
                {x0, yBase}, {x0, yBase + d * h}, {x0 + cell * 3, yBase + d * h},
                {x0 + cell * 3, yBase + d * cell}, {x0 + cell, yBase + d * cell},
            };
            for (int s = 0; s < 4; ++s) grooveLine(pts[s][0], pts[s][1], pts[s + 1][0], pts[s + 1][1], 1.4f);
            MaskLayer ml;
            ml.x = std::max(0, x0 - 6);
            ml.y = std::max(0, std::min(yBase, yBase + d * h) - 6);
            ml.w = std::min(Canvas::Width, x0 + cell * 3 + 6) - ml.x;
            ml.h = std::min(Canvas::Height, std::max(yBase, yBase + d * h) + 6) - ml.y;
            if (ml.w < 1 || ml.h < 1) continue;
            ml.halo.assign(size_t(ml.w) * ml.h, 0);
            ml.core.assign(size_t(ml.w) * ml.h, 0);
            ml.haloCol = kGold; ml.coreCol = kGoldHi;
            ml.id = idBase + uint32_t(i); ml.speed = 0.85; ml.peak = 0.85f;
            float t = 0.0f;
            for (int yy = 0; yy < ml.h; ++yy) {
                const float fy = float(ml.y + yy) + 0.5f;
                for (int xx = 0; xx < ml.w; ++xx) {
                    const float fx = float(ml.x + xx) + 0.5f;
                    float md = 999.0f;
                    for (int s = 0; s < 4; ++s)
                        md = std::min(md, segDist(fx, fy, float(pts[s][0]), float(pts[s][1]), float(pts[s + 1][0]), float(pts[s + 1][1]), t));
                    if (md < 5.5f) ml.halo[size_t(yy) * ml.w + xx] = uint8_t((1.0f - md / 5.5f) * (1.0f - md / 5.5f) * 185.0f);
                    if (md < 2.0f) ml.core[size_t(yy) * ml.w + xx] = uint8_t(std::clamp(float(1.8f - md), 0.0f, 1.0f) * 235.0f);
                }
            }
            layers.push_back(std::move(ml));
        }
    };

    auto bakeSpiral = [&](float cx, float cy, float rMax, float turns, float phaseRad, uint32_t id, uint32_t auraCol) {
        SpiralSprite sp;
        sp.cx = cx; sp.cy = cy; sp.id = id; sp.auraCol = auraCol;
        const int pad = int(std::ceil(rMax)) + 10;
        sp.x = std::max(0, int(cx) - pad);
        sp.y = std::max(0, int(cy) - pad);
        sp.w = std::min(Canvas::Width, int(cx) + pad) - sp.x;
        sp.h = std::min(Canvas::Height, int(cy) + pad) - sp.y;
        sp.coil.assign(size_t(sp.w) * sp.h, 0);
        constexpr int segs = 40;
        sp.path.reserve(segs + 1);
        for (int i = 0; i <= segs; ++i) {
            const float u = float(i) / float(segs);
            const float a = phaseRad + u * turns * float(2.0 * kPi);
            const float r = (0.16f + 0.84f * u) * rMax;
            sp.path.push_back({int16_t(cx + std::cos(a) * r), int16_t(cy + std::sin(a) * r)});
        }
        float t = 0.0f;
        for (int yy = 0; yy < sp.h; ++yy) {
            const float fy = float(sp.y + yy) + 0.5f;
            for (int xx = 0; xx < sp.w; ++xx) {
                const float fx = float(sp.x + xx) + 0.5f;
                float md = 999.0f;
                for (int s = 0; s < segs; ++s) {
                    md = std::min(md, segDist(fx, fy, float(sp.path[s].first), float(sp.path[s].second),
                                              float(sp.path[s + 1].first), float(sp.path[s + 1].second), t));
                }
                if (md < 2.2f) blendBase(sp.x + xx, sp.y + yy, kGroove, std::clamp(float(2.0f - md), 0.0f, 1.0f) * 0.72f);
                if (md < 5.0f) {
                    const float g = 1.0f - md / 5.0f;
                    sp.coil[size_t(yy) * sp.w + xx] = uint8_t(std::clamp(g * g * 185.0f + (md < 1.8f ? 90.0f : 0.0f), 0.0f, 255.0f));
                }
            }
        }
        spirals.push_back(std::move(sp));
        nodes.push_back({int(cx), int(cy), id + 3u, kGold, kGoldHi, 1.1});
    };

    auto bakeSun = [&](float cx, float cy, float rIn, float rOut, int rays, uint32_t id, float auraStr) {
        grooveArc(cx, cy, rIn, 0, 360, 1.8f);
        grooveArc(cx, cy, rOut, 0, 360, 1.8f);
        SunSprite sun;
        sun.cx = cx; sun.cy = cy; sun.rIn = rIn; sun.rOut = rOut; sun.id = id; sun.auraStr = auraStr;
        const float step = 360.0f / float(rays);
        for (int i = 0; i < rays; ++i) {
            const float aMid = (float(i) + 0.5f) * step;
            const float rm = aMid * float(kPi / 180.0);
            const float halfAng = step * 0.36f;
            // Tight bounding box for this single ray petal
            const float a0 = (aMid - halfAng) * float(kPi / 180.0);
            const float a1 = (aMid + halfAng) * float(kPi / 180.0);
            const float xs[4] = {float(cx + std::cos(a0) * rIn), float(cx + std::cos(a1) * rIn), float(cx + std::cos(rm) * rOut), float(cx + std::cos(rm) * rIn)};
            const float ys[4] = {float(cy + std::sin(a0) * rIn), float(cy + std::sin(a1) * rIn), float(cy + std::sin(rm) * rOut), float(cy + std::sin(rm) * rIn)};
            int minX = Canvas::Width, maxX = 0, minY = Canvas::Height, maxY = 0;
            for (int k = 0; k < 4; ++k) {
                minX = std::min(minX, int(std::floor(xs[k])) - 4);
                maxX = std::max(maxX, int(std::ceil(xs[k])) + 4);
                minY = std::min(minY, int(std::floor(ys[k])) - 4);
                maxY = std::max(maxY, int(std::ceil(ys[k])) + 4);
            }
            minX = std::max(0, minX); maxX = std::min(Canvas::Width, maxX);
            minY = std::max(0, minY); maxY = std::min(Canvas::Height, maxY);
            SunRaySprite rs;
            rs.x = minX; rs.y = minY; rs.w = std::max(1, maxX - minX); rs.h = std::max(1, maxY - minY);
            rs.midDeg = aMid;
            rs.tipX = int(cx + std::cos(rm) * rOut);
            rs.tipY = int(cy + std::sin(rm) * rOut);
            rs.body.assign(size_t(rs.w) * rs.h, 0);
            rs.rim.assign(size_t(rs.w) * rs.h, 0);
            for (int yy = 0; yy < rs.h; ++yy) {
                const float dy = float(rs.y + yy) + 0.5f - cy;
                for (int xx = 0; xx < rs.w; ++xx) {
                    const float dx = float(rs.x + xx) + 0.5f - cx;
                    const float dist = std::sqrt(dx * dx + dy * dy);
                    const float rFrac = (dist - rIn) / std::max(1.0f, rOut - rIn);
                    if (rFrac < 0.0f || rFrac > 1.0f) continue;
                    float da = std::fabs(normDeg(std::atan2(dy, dx) * float(180.0 / kPi)) - aMid);
                    if (da > 180.0f) da = 360.0f - da;
                    const float halfSpan = halfAng * (1.0f - rFrac * 0.90f);
                    const float edgeAA = std::clamp(float((halfSpan - da) * 0.55f + 0.5f), 0.0f, 1.0f);
                    if (edgeAA <= 0.0f) continue;
                    const float b = (0.45f + 0.55f * (1.0f - rFrac * 0.4f)) * edgeAA;
                    rs.body[size_t(yy) * rs.w + xx] = uint8_t(std::clamp(b * 235.0f, 0.0f, 255.0f));
                    if (da < halfSpan * 0.45f)
                        rs.rim[size_t(yy) * rs.w + xx] = uint8_t(std::clamp(edgeAA * 115.0f, 0.0f, 255.0f));
                    // Subtle carved petal shadow on static base
                    blendBase(rs.x + xx, rs.y + yy, kCyan, 0.14f * b);
                }
            }
            sun.rays.push_back(std::move(rs));
        }
        suns.push_back(std::move(sun));
    };

    auto cradleBox = [&](int x, int y, int w, int h, int rad, uint32_t idBase, bool goldCorners) {
        const uint32_t cCol = goldCorners ? kGold : kCyan;
        const int ox = x - 8, oy = y - 8, ow = w + 16, oh = h + 16;
        grooveArc(float(ox + rad),      float(oy + rad),      float(rad), 180.0f, 270.0f, 1.8f);
        grooveArc(float(ox + ow - rad), float(oy + rad),      float(rad), 270.0f, 360.0f, 1.8f);
        grooveArc(float(ox + rad),      float(oy + oh - rad), float(rad),  90.0f, 180.0f, 1.8f);
        grooveArc(float(ox + ow - rad), float(oy + oh - rad), float(rad),   0.0f,  90.0f, 1.8f);
        bakeArcGlow(float(ox + rad),      float(oy + rad),      float(rad), 182.0f, 268.0f, idBase + 1, cCol,  0.90f, 0.9);
        bakeArcGlow(float(ox + ow - rad), float(oy + rad),      float(rad), 272.0f, 358.0f, idBase + 2, kCyan, 0.85f, 1.1);
        bakeArcGlow(float(ox + rad),      float(oy + oh - rad), float(rad),  92.0f, 178.0f, idBase + 3, kCyan, 0.85f, 1.0);
        bakeArcGlow(float(ox + ow - rad), float(oy + oh - rad), float(rad),   2.0f,  88.0f, idBase + 4, cCol,  0.90f, 0.85);
    };

    auto addPulse = [&](int x0, int y0, int x1, int y1, double speed, double phase,
                        uint32_t coreCol, uint32_t haloCol, float peak, uint32_t flickId) -> int {
        const bool h = (y0 == y1);
        const bool dirPos = h ? (x1 >= x0) : (y1 >= y0);
        pulses.push_back({x0, y0, x1, y1, h, dirPos, speed, phase, 320.0, coreCol, haloCol, peak, flickId});
        return int(pulses.size()) - 1;
    };

    auto buildHeaderAndSidebar = [&]() {
        grooveLine(0, 146, 1920, 146, 1.8f);
        grooveLine(0, 156, 1920, 156, 1.8f);
        grooveLine(0, 28, 1920, 28, 1.6f);
        grooveLine(1498, 36, 1498, 142, 1.6f);
        grooveArc(1508, 36, 10, 180, 270, 1.6f);
        grooveLine(1508, 26, 1876, 26, 1.6f);
        bakeLineGlow(180, 146, 560, 146, 11, kCyan, 0.72f, 1.1);
        bakeLineGlow(660, 156, 1240, 156, 12, kSky, 0.58f, 0.85);
        bakeLineGlow(1518, 26, 1850, 26, 13, kGold, 0.72f, 0.9);
        bakeNode(1498, 82, 5.5f, 14, kGold, true, 0.95);
        bakeNode(338, 151, 5.5f, 15, kCyan, true, 1.2);
        bakeNode(1868, 151, 4.5f, 16, kSky, false, 1.1);

        const int pHdr = addPulse(0, 146, 1920, 146, 220.0, 120.0, kIce, kCyan, 0.95f, 31);
        addPulse(1920, 156, 0, 156, 190.0, 880.0, kGoldHi, kGold, 0.82f, 32);
        bakeWolfTeeth(400, 1460, 146, 30, 12, true, 900, pHdr, kCyan);
        bakeMeander(1524, 134, 5, 3, false, 940);

        grooveLine(36, 156, 36, 938, 1.8f);
        grooveLine(338, 156, 338, 938, 1.8f);
        grooveLine(36, 938, 338, 938, 1.8f);
        static const int btnY[] = {196, 253, 310, 367, 424};
        for (int i = 0; i < 5; ++i) {
            const int by = btnY[i];
            grooveArc(54, float(by), 18, 122, 238, 1.6f);
            grooveArc(320, float(by), 18, -58, 58, 1.6f);
            grooveLine(36, by, 52, by, 1.5f);
            grooveLine(322, by, 338, by, 1.5f);
            bakeArcGlow(54, float(by), 18, 128, 232, 40 + uint32_t(i), i == 0 ? kGold : kCyan, 0.82f, 1.0, 2.0f, 8.5f);
            bakeNode(36, by, 4.5f, 50 + uint32_t(i), i == 0 ? kGold : kSky, true, 1.15);
            bakeNode(338, by, 3.8f, 60 + uint32_t(i), kCyan, false, 1.25);
        }

        bakeSun(187.0f, 718.0f, 32.0f, 72.0f, 10, 950, 0.24f);
        grooveArc(187, 718, 90, 18, 162, 1.8f);
        grooveArc(187, 718, 90, 198, 342, 1.8f);
        bakeArcGlow(187, 718, 90, 28, 152, 71, kCyan, 0.85f, 0.85, 2.2f, 10.0f);
        bakeArcGlow(187, 718, 90, 208, 332, 72, kGold, 0.82f, 0.72, 2.2f, 10.0f);
        bakeSpiral(104.0f, 872.0f, 26.0f, 2.0f, 0.2f, 960, kCyan);
        bakeSpiral(270.0f, 872.0f, 26.0f, 2.0f, 3.34f, 961, kGold);
        bakeNode(187, 718, 6.0f, 73, kGold, true, 0.85);

        addPulse(36, 156, 36, 938, 145.0, 40.0, kIce, kCyan, 0.88f, 33);
        addPulse(338, 938, 338, 156, 165.0, 390.0, kSky, kCyan, 0.82f, 34);
    };

    if (target == BgLayout::Dashboard) {
        buildHeaderAndSidebar();
        cradleBox(366, 228, 1492, 298, 26, 100, true);
        grooveLine(338, 377, 1920, 377, 1.8f);
        grooveLine(338, 296, 1920, 296, 1.5f);
        grooveLine(338, 458, 1920, 458, 1.5f);
        addPulse(338, 377, 1920, 377, 210.0, 0.0, kIce, kCyan, 0.92f, 111);
        addPulse(1920, 296, 338, 296, 170.0, 460.0, kGoldHi, kGold, 0.78f, 112);

        grooveLine(338, 550, 356, 550, 1.8f);
        grooveLine(498, 550, 1920, 550, 1.8f);
        const int pMid = addPulse(498, 550, 1920, 550, 195.0, 310.0, kIce, kCyan, 0.92f, 113);
        bakeWolfTeeth(528, 1852, 550, 30, 11, false, 140, pMid, kGold);

        static const int gGapX[] = {734, 1111, 1488};
        for (int i = 0; i < 3; ++i) {
            const int gx = gGapX[i];
            grooveLine(gx, 550, gx, 944, 1.8f);
            bakeNode(gx, 550, 5.5f, 160 + uint32_t(i), i == 1 ? kGold : kCyan, true, 1.0);
            bakeNode(gx, 751, 4.5f, 170 + uint32_t(i), kSky, false, 1.15);
            bakeNode(gx, 944, 4.5f, 180 + uint32_t(i), kGold, true, 0.9);
            addPulse(gx, 550, gx, 944, 115.0 + i * 18.0, i * 140.0, kIce, kCyan, 0.85f, 190 + uint32_t(i));
        }
        grooveLine(338, 751, 1920, 751, 1.6f);
        addPulse(1920, 751, 338, 751, 180.0, 710.0, kSky, kCyan, 0.84f, 195);
        for (int ci = 0; ci < 4; ++ci)
            cradleBox(366 + ci * 377, 576, 360, 350, 20, 220 + uint32_t(ci * 10), ci == 0 || ci == 3);

        grooveLine(0, 944, 1920, 944, 1.8f);
        bakeMeander(1620, 962, 5, 4, false, 294);
        bakeLineGlow(360, 944, 1520, 944, 290, kGold, 0.56f, 0.75);
        return;
    }

    if (target == BgLayout::Grid) {
        buildHeaderAndSidebar();
        grooveLine(650, 196, 1882, 196, 1.5f);
        bakeLineGlow(668, 196, 1480, 196, 301, kSky, 0.55f, 0.9);
        grooveLine(338, 398, 1920, 398, 1.8f);
        grooveLine(338, 570, 1920, 570, 1.8f);
        grooveLine(338, 742, 1920, 742, 1.8f);
        grooveLine(0, 938, 1920, 938, 1.8f);
        addPulse(338, 398, 1920, 398, 205.0, 90.0, kIce, kCyan, 0.92f, 340);
        const int pGap = addPulse(1920, 570, 338, 570, 185.0, 520.0, kGoldHi, kGold, 0.80f, 341);
        addPulse(338, 742, 1920, 742, 220.0, 810.0, kSky, kCyan, 0.88f, 342);
        bakeWolfTeeth(400, 1840, 570, 32, 10, true, 320, pGap, kGold);
        bakeSpiral(1884.0f, 312.0f, 20.0f, 2.0f, 0.6f, 430, kGold);
        bakeSpiral(1884.0f, 822.0f, 20.0f, 2.0f, 3.7f, 431, kCyan);
        bakeMeander(1620, 962, 5, 4, false, 432);

        static const int colGaps[] = {733, 1112, 1491};
        grooveLine(1874, 156, 1874, 938, 1.6f);
        for (int i = 0; i < 3; ++i) {
            const int gx = colGaps[i];
            grooveLine(gx, 218, gx, 938, 1.8f);
            grooveArc(float(gx), 570.0f, 18.0f, 0, 90, 1.6f);
            grooveArc(float(gx), 570.0f, 18.0f, 180, 270, 1.6f);
            bakeArcGlow(float(gx), 570.0f, 18.0f, 8, 82, 350 + uint32_t(i), kCyan, 0.85f, 1.0, 2.0f, 9.0f);
            bakeArcGlow(float(gx), 570.0f, 18.0f, 188, 262, 360 + uint32_t(i), kGold, 0.78f, 0.9, 2.0f, 9.0f);
            bakeNode(gx, 570, 5.5f, 370 + uint32_t(i), i == 1 ? kGold : kCyan, true, 1.1);
            bakeNode(gx, 222, 4.5f, 380 + uint32_t(i), kSky, false, 1.0);
            bakeNode(gx, 938, 4.5f, 390 + uint32_t(i), kGold, true, 0.85);
            addPulse(gx, 938, gx, 218, 130.0 + i * 20.0, i * 190.0, kIce, kCyan, 0.86f, 400 + uint32_t(i));
        }
        cradleBox(366, 236, 1492, 668, 24, 410, true);
        return;
    }

    if (target == BgLayout::Settings) {
        grooveLine(0, 112, 1920, 112, 1.8f);
        grooveLine(0, 104, 1920, 104, 1.5f);
        const int pSh = addPulse(0, 112, 1920, 112, 215.0, 40.0, kIce, kCyan, 0.94f, 519);
        bakeWolfTeeth(480, 1450, 112, 30, 11, true, 500, pSh, kCyan);
        bakeMeander(1500, 102, 5, 4, true, 512);
        bakeLineGlow(110, 112, 480, 112, 515, kGold, 0.72f, 0.85);
        bakeLineGlow(1480, 112, 1824, 112, 516, kCyan, 0.76f, 1.05);

        bakeSpiral(28.0f, 165.0f, 20.0f, 2.0f, 0.4f, 620, kGold);
        bakeSpiral(1892.0f, 165.0f, 20.0f, 2.0f, 3.54f, 621, kGold);
        bakeSpiral(28.0f, 895.0f, 20.0f, 2.0f, 1.1f, 622, kCyan);
        bakeSpiral(1892.0f, 895.0f, 20.0f, 2.0f, 4.24f, 623, kCyan);

        grooveLine(58, 120, 58, 956, 1.8f);
        grooveLine(1862, 120, 1862, 956, 1.8f);
        grooveArc(82, 144, 24, 180, 270, 1.8f);
        grooveArc(1838, 144, 24, 270, 360, 1.8f);
        grooveArc(82, 932, 24, 90, 180, 1.8f);
        grooveArc(1838, 932, 24, 0, 90, 1.8f);
        bakeArcGlow(82, 144, 24, 186, 264, 520, kGold, 0.85f, 0.9, 2.2f, 10.0f);
        bakeArcGlow(1838, 144, 24, 276, 354, 521, kGold, 0.85f, 0.9, 2.2f, 10.0f);
        addPulse(58, 120, 58, 956, 150.0, 220.0, kIce, kCyan, 0.88f, 522);
        addPulse(1862, 956, 1862, 120, 165.0, 610.0, kGoldHi, kGold, 0.80f, 523);

        grooveLine(58, 216, 1862, 216, 1.8f);
        static const int tabGaps[] = {523, 960, 1397};
        for (int i = 0; i < 3; ++i) {
            const int tx = tabGaps[i];
            grooveLine(tx, 112, tx, 216, 1.8f);
            bakeNode(tx, 165, 5.5f, 530 + uint32_t(i), i == 1 ? kGold : kCyan, true, 1.0);
            bakeNode(tx, 216, 4.5f, 540 + uint32_t(i), kSky, false, 1.15);
        }

        for (int r = 0; r < 6; ++r) {
            const int rowMid = 276 + r * 106;
            const int rowGap = 329 + r * 106;
            grooveLine(58, rowMid, 1862, rowMid, 1.8f);
            grooveArc(82, float(rowMid), 18, 125, 235, 1.6f);
            grooveArc(1838, float(rowMid), 18, -55, 55, 1.6f);
            bakeArcGlow(82, float(rowMid), 18, 130, 230, 550 + uint32_t(r), r % 2 ? kSky : kCyan, 0.80f, 1.0, 2.0f, 8.5f);
            bakeArcGlow(1838, float(rowMid), 18, -50, 50, 560 + uint32_t(r), r % 2 ? kGold : kCyan, 0.78f, 0.9, 2.0f, 8.5f);
            bakeNode(58, rowMid, 4.5f, 570 + uint32_t(r), r % 3 == 0 ? kGold : kCyan, true, 1.05);
            bakeNode(1862, rowMid, 4.5f, 580 + uint32_t(r), r % 3 == 1 ? kGold : kSky, true, 0.95);
            if (r < 5) {
                grooveLine(96, rowGap, 1824, rowGap, 1.3f);
                bakeLineGlow(360 + r * 140, rowGap, 760 + r * 140, rowGap, 590 + uint32_t(r), r % 2 ? kGold : kCyan, 0.56f, 0.85);
            }
            const bool right = (r % 2 == 0);
            addPulse(right ? 58 : 1862, rowMid, right ? 1862 : 58, rowMid, 175.0 + r * 16.0, r * 260.0,
                     r == 3 ? kGoldHi : kIce, r == 3 ? kGold : kCyan, r == 3 ? 0.80f : 0.88f, 600 + uint32_t(r));
        }
        grooveLine(0, 962, 1920, 962, 1.8f);
        return;
    }

    if (target == BgLayout::GamePage) {
        const float mcx = 257.0f, mcy = 327.0f;
        bakeSun(mcx, mcy, 222.0f, 276.0f, 12, 700, 0.22f);
        grooveArc(mcx, mcy, 248.0f, 118, 242, 2.0f);
        grooveArc(mcx, mcy, 282.0f, 108, 252, 1.8f);
        grooveArc(mcx, mcy, 248.0f, -62,  62, 2.0f);
        grooveArc(mcx, mcy, 282.0f, -72,  72, 1.8f);
        bakeArcGlow(mcx, mcy, 248.0f, 128, 232, 701, kCyan, 0.92f, 0.9, 2.4f, 11.5f);
        bakeArcGlow(mcx, mcy, 248.0f, -52,  52, 702, kGold, 0.86f, 0.8, 2.4f, 11.5f);
        bakeArcGlow(mcx, mcy, 282.0f, 140, 220, 703, kSky,  0.74f, 1.1, 2.0f, 9.5f);
        bakeSpiral(118.0f, 822.0f, 24.0f, 2.0f, 0.2f, 706, kCyan);
        bakeSpiral(396.0f, 822.0f, 24.0f, 2.0f, 3.34f, 707, kGold);
        bakeNode(257, 52, 5.5f, 704, kGold, true, 0.9);
        bakeNode(257, 766, 5.5f, 705, kGold, true, 0.85);
        cradleBox(65, 75, 385, 665, 26, 710, true);

        grooveLine(475, 232, 1920, 232, 1.8f);
        grooveLine(475, 336, 1920, 336, 1.8f);
        const int pGp = addPulse(475, 232, 1920, 232, 200.0, 60.0, kIce, kCyan, 0.92f, 730);
        addPulse(1920, 336, 475, 336, 185.0, 480.0, kGoldHi, kGold, 0.78f, 731);
        bakeWolfTeeth(520, 1810, 232, 30, 11, true, 720, pGp, kCyan);
        bakeMeander(1620, 962, 5, 4, false, 726);

        grooveLine(475, 60, 475, 948, 1.8f);
        grooveLine(1270, 336, 1270, 948, 1.8f);
        bakeNode(475, 232, 5.5f, 740, kGold, true, 0.95);
        bakeNode(475, 336, 4.5f, 741, kCyan, false, 1.2);
        bakeNode(475, 615, 5.5f, 742, kCyan, true, 1.0);
        bakeNode(1270, 336, 5.5f, 743, kGold, true, 0.9);
        bakeNode(1270, 615, 5.5f, 744, kCyan, true, 1.15);
        bakeNode(1270, 886, 4.5f, 745, kGold, true, 0.85);
        addPulse(475, 60, 475, 948, 145.0, 120.0, kIce, kCyan, 0.88f, 746);
        addPulse(1270, 948, 1270, 336, 155.0, 380.0, kSky, kCyan, 0.84f, 747);

        grooveLine(0, 520, 1920, 520, 1.8f);
        grooveLine(0, 695, 1920, 695, 1.8f);
        grooveLine(0, 948, 1920, 948, 1.8f);
        addPulse(0, 520, 1920, 520, 210.0, 180.0, kIce, kCyan, 0.92f, 748);
        addPulse(1920, 695, 0, 695, 175.0, 690.0, kGoldHi, kGold, 0.78f, 749);
        cradleBox(500, 365, 750, 500, 26, 750, true);
        cradleBox(1290, 365, 550, 500, 26, 760, false);
        return;
    }

    // BgLayout::Generic (Splash, Playarr-Loader, empty modals)
    grooveLine(0, 160, 1920, 160, 1.8f);
    grooveLine(0, 920, 1920, 920, 1.8f);
    grooveLine(220, 160, 220, 920, 1.8f);
    grooveLine(1700, 160, 1700, 920, 1.8f);
    bakeSun(960.0f, 480.0f, 218.0f, 280.0f, 12, 800, 0.24f);
    grooveArc(960.0f, 480.0f, 294.0f, 128, 232, 2.0f);
    grooveArc(960.0f, 480.0f, 294.0f, -52,  52, 2.0f);
    bakeArcGlow(960.0f, 480.0f, 294.0f, 138, 222, 801, kCyan, 0.90f, 0.9, 2.4f, 11.5f);
    bakeArcGlow(960.0f, 480.0f, 294.0f, -42,  42, 802, kGold, 0.85f, 0.85, 2.4f, 11.5f);
    bakeSpiral(340.0f, 540.0f, 36.0f, 2.2f, 0.3f, 820, kCyan);
    bakeSpiral(1580.0f, 540.0f, 36.0f, 2.2f, 3.44f, 821, kGold);
    bakeNode(220, 160, 5.5f, 803, kGold, true, 0.9);
    bakeNode(1700, 160, 5.5f, 804, kGold, true, 0.9);
    bakeNode(220, 920, 5.5f, 805, kCyan, true, 1.0);
    bakeNode(1700, 920, 5.5f, 806, kCyan, true, 1.0);
    addPulse(0, 160, 1920, 160, 200.0, 0.0, kIce, kCyan, 0.90f, 810);
    addPulse(1920, 920, 0, 920, 180.0, 420.0, kGoldHi, kGold, 0.80f, 811);
}
}

Canvas::Canvas(const std::string& font) : fontBytes(readFile(font)), pixels(Width * Height) {
#ifndef PSGI_HOST
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL) < 0) throw std::runtime_error("Cannot load font module");
#endif
    if (FT_Init_FreeType(&library)) throw std::runtime_error("Cannot initialize font renderer");
    // Keep the bytes alive for the face: FreeType reads glyph data lazily.
    if (FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte*>(fontBytes.data()),
                           static_cast<FT_Long>(fontBytes.size()), 0, &face)) {
        FT_Done_FreeType(library); library = nullptr;
        throw std::runtime_error("Cannot load bundled font");
    }
}
Canvas::~Canvas() {
    if (face) FT_Done_Face(face);
    if (library) FT_Done_FreeType(library);
}
const Canvas::Glyph& Canvas::glyph(uint32_t codepoint, int size) {
    uint64_t key = uint64_t(size) << 32 | codepoint;
    auto found = glyphs.find(key);
    if (found != glyphs.end()) return found->second;
    if (glyphs.size() > 2048) glyphs.clear();
    FT_Set_Pixel_Sizes(face, 0, size);
    if (FT_Load_Char(face, codepoint, FT_LOAD_RENDER)) FT_Load_Char(face, '?', FT_LOAD_RENDER);
    auto g = face->glyph;
    Glyph out{static_cast<int>(g->bitmap.width), static_cast<int>(g->bitmap.rows), g->bitmap_left, g->bitmap_top, static_cast<int>(g->advance.x >> 6), {}};
    out.alpha.resize(out.width * out.height);
    for (int row = 0; row < out.height; ++row) {
        const uint8_t* line = g->bitmap.pitch >= 0 ? g->bitmap.buffer + row * g->bitmap.pitch : g->bitmap.buffer + (out.height - row - 1) * (-g->bitmap.pitch);
        for (int col = 0; col < out.width; ++col) out.alpha[row * out.width + col] = line[col];
    }
    return glyphs.emplace(key, std::move(out)).first->second;
}
void Canvas::rectangle(int x, int y, int w, int h, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0 || x >= Width || y >= Height || x + w <= 0 || y + h <= 0) return;
    const int sx = std::max(0, x), ex = std::min(Width, x + w);
    const int bottom = std::min(Height, y + h);
    const int span = ex - sx;
    for (int row = std::max(0, y); row < bottom; ++row)
        blendColorSpan(pixels.data() + size_t(row) * Width + sx, span, color, alpha);
}
static float roundedBoxSdf(float px, float py, float halfW, float halfH, float r) {
    const float qx = std::fabs(px) - halfW + r;
    const float qy = std::fabs(py) - halfH + r;
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

void Canvas::rounded(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0 || x >= Width || y >= Height || x + w <= 0 || y + h <= 0) return;
    const float r = std::min({std::max(0.0f, float(radius)), w * 0.5f, h * 0.5f});
    if (r < 0.5f) { rectangle(x, y, w, h, color, alpha); return; }
    const int beginX = std::max(0, x - 1), endX = std::min(Width, x + w + 1);
    const int beginY = std::max(0, y - 1), endY = std::min(Height, y + h + 1);
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const float hw = w * 0.5f, hh = h * 0.5f;
    const int ir = int(std::ceil(r)) + 1;
    const int innerL = x + ir, innerR = x + w - ir;
    const int innerT = y + ir, innerB = y + h - ir;
    for (int row = beginY; row < endY; ++row) {
        auto* target = pixels.data() + size_t(row) * Width;
        const bool midY = (row >= innerT && row < innerB);
        if (midY && row >= y && row < y + h) {
            const int sx = std::max(0, x), ex = std::min(Width, x + w);
            blendColorSpan(target + sx, ex - sx, color, alpha);
            continue;
        }
        const float py = (row + 0.5f) - cy;
        for (int col = beginX; col < endX; ++col) {
            if (col >= innerL && col < innerR) {
                if (row >= y && row < y + h) {
                    const int spanEnd = std::min(endX, innerR);
                    blendColorSpan(target + col, spanEnd - col, color, alpha);
                    col = spanEnd - 1;
                }
                continue;
            }
            const float d = roundedBoxSdf((col + 0.5f) - cx, py, hw, hh, r);
            if (d >= 0.7f) continue;
            float cov = 0.5f - d;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            const unsigned a = static_cast<unsigned>(cov * alpha + 0.5f);
            if (a) target[col] = blend(target[col], color, a);
        }
    }
}

void Canvas::roundedWithHole(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha,
                             int holeX, int holeY, int holeW, int holeH) {
    if (holeW <= 0 || holeH <= 0) { rounded(x, y, w, h, radius, color, alpha); return; }
    if (w <= 0 || h <= 0 || alpha == 0 || x >= Width || y >= Height || x + w <= 0 || y + h <= 0) return;
    const float r = std::min({std::max(0.0f, float(radius)), w * 0.5f, h * 0.5f});
    const int beginX = std::max(0, x - 1), endX = std::min(Width, x + w + 1);
    const int beginY = std::max(0, y - 1), endY = std::min(Height, y + h + 1);
    const int hx0 = std::max(x, holeX), hx1 = std::min(x + w, holeX + holeW);
    const int hy0 = std::max(y, holeY), hy1 = std::min(y + h, holeY + holeH);
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const float hw = w * 0.5f, hh = h * 0.5f;
    const int ir = int(std::ceil(r)) + 1;
    const int innerL = x + ir, innerR = x + w - ir;
    const int innerT = y + ir, innerB = y + h - ir;
    for (int row = beginY; row < endY; ++row) {
        auto* target = pixels.data() + size_t(row) * Width;
        const bool midY = (row >= innerT && row < innerB);
        const bool inHoleY = (row >= hy0 && row < hy1 && hx0 < hx1);
        if (midY && row >= y && row < y + h) {
            const int sx = std::max(0, x), ex = std::min(Width, x + w);
            if (inHoleY) {
                if (sx < hx0) blendColorSpan(target + sx, std::min(ex, hx0) - sx, color, alpha);
                if (hx1 < ex) blendColorSpan(target + std::max(sx, hx1), ex - std::max(sx, hx1), color, alpha);
            } else {
                blendColorSpan(target + sx, ex - sx, color, alpha);
            }
            continue;
        }
        const float py = (row + 0.5f) - cy;
        for (int col = beginX; col < endX; ++col) {
            if (col >= innerL && col < innerR) {
                if (row >= y && row < y + h) {
                    const int spanEnd = std::min(endX, innerR);
                    if (inHoleY) {
                        if (col < hx0) blendColorSpan(target + col, std::min(spanEnd, hx0) - col, color, alpha);
                        if (hx1 < spanEnd) blendColorSpan(target + std::max(col, hx1), spanEnd - std::max(col, hx1), color, alpha);
                    } else {
                        blendColorSpan(target + col, spanEnd - col, color, alpha);
                    }
                    col = spanEnd - 1;
                }
                continue;
            }
            const float d = roundedBoxSdf((col + 0.5f) - cx, py, hw, hh, r);
            if (d >= 0.7f) continue;
            float cov = 0.5f - d;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            const unsigned a = static_cast<unsigned>(cov * alpha + 0.5f);
            if (a) target[col] = blend(target[col], color, a);
        }
    }
}

void Canvas::strokeRounded(int x, int y, int w, int h, int radius, int thickness, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0 || thickness <= 0 || alpha == 0 || x >= Width || y >= Height || x + w <= 0 || y + h <= 0) return;
    const float r = std::min({std::max(0.0f, float(radius)), w * 0.5f, h * 0.5f});
    const float t = float(thickness);
    const int pad = thickness + 2;
    const int beginX = std::max(0, x - 1), endX = std::min(Width, x + w + 1);
    const int beginY = std::max(0, y - 1), endY = std::min(Height, y + h + 1);
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const float hw = w * 0.5f, hh = h * 0.5f;
    const int skipL = x + pad, skipR = x + w - pad;
    const int skipT = y + pad, skipB = y + h - pad;
    for (int row = beginY; row < endY; ++row) {
        auto* target = pixels.data() + size_t(row) * Width;
        const bool midY = (row >= skipT && row < skipB);
        const float py = (row + 0.5f) - cy;
        for (int col = beginX; col < endX; ++col) {
            if (midY && col >= skipL && col < skipR) {
                col = skipR - 1;
                continue;
            }
            const float d = roundedBoxSdf((col + 0.5f) - cx, py, hw, hh, r);
            if (d > 0.7f || d < -t - 0.7f) continue;
            const float outer = std::clamp(0.5f - d, 0.0f, 1.0f);
            const float inner = std::clamp(0.5f - (d + t), 0.0f, 1.0f);
            const float cov = std::clamp(outer - inner, 0.0f, 1.0f);
            const unsigned a = static_cast<unsigned>(cov * alpha + 0.5f);
            if (a) target[col] = blend(target[col], color, a);
        }
    }
}
void Canvas::text(const std::string& value, int x, int baseline, int size, uint32_t color, int maxWidth, uint8_t opacity) {
    textWindow(value,x,baseline,size,color,x,std::min(Width,x+maxWidth),opacity,true);
}
void Canvas::textWindow(const std::string& value, int x, int baseline, int size, uint32_t color,
                        int left, int right, uint8_t opacity, bool ellipsis) {
    int pen=x;
    for (size_t i = 0; i < value.size();) {
        auto& g = glyph(nextCodepoint(value, i), size);
        if (ellipsis && pen + g.advance > right) {
            auto& dot = glyph(0x2026, size);
            if (pen + dot.advance <= right) text("…", pen, baseline, size, color, right - pen, opacity);
            break;
        }
        for (int row = 0; row < g.height; ++row) {
            int dy = baseline - g.top + row;
            if (dy < 0 || dy >= Height) continue;
            for (int col = 0; col < g.width; ++col) {
                int dx = pen + g.left + col;
                if (dx < std::max(0, left) || dx >= std::min(Width,right)) continue;
                unsigned alpha = unsigned(g.alpha[row * g.width + col]) * opacity / 255;
                if (alpha) pixels[dy * Width + dx] = blend(pixels[dy * Width + dx], color, alpha);
            }
        }
        pen += g.advance;
    }
}
void Canvas::scrollingText(const std::string& value, int x, int baseline, int size, uint32_t color,
                           int width, double seconds, bool animate) {
    const int distance=textWidth(value,size)-width;
    if(!animate||distance<=0||!std::isfinite(seconds)||seconds<0){text(value,x,baseline,size,color,width);return;}
    constexpr double pause=0.35, speed=38;
    const double travel=distance/speed, phase=std::fmod(seconds,2*(pause+travel));
    double offset=0;
    if(phase>pause&&phase<pause+travel)offset=(phase-pause)*speed;
    else if(phase>=pause+travel&&phase<2*pause+travel)offset=distance;
    else if(phase>=2*pause+travel)offset=distance-(phase-2*pause-travel)*speed;
    textWindow(value,x-int(offset),baseline,size,color,x,std::min(Width,x+width),255,false);
}
void Canvas::boldText(const std::string& value, int x, int baseline, int size, uint32_t color, int maxWidth) {
    text(value,x,baseline,size,color,maxWidth);
    text(value,x+1,baseline,size,color,maxWidth-1);
}
int Canvas::textWidth(const std::string& text, int size) {
    int result = 0;
    for (size_t i = 0; i < text.size();) result += glyph(nextCodepoint(text, i), size).advance;
    return result;
}
void Canvas::centered(const std::string& value, int baseline, int size, uint32_t color) {
    text(value, std::max(0, (Width - textWidth(value, size)) / 2), baseline, size, color);
}
void Canvas::chamfered(int x, int y, int w, int h, int cut, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0) return;
    cut = std::min({std::max(cut, 0), w/2, h/2});
    rectangle(x, y+cut, w, h-2*cut, color, alpha);
    for (int row = 0; row < cut; ++row) {
        const int inset = cut-row;
        rectangle(x+inset, y+row, w-2*inset, 1, color, alpha);
        rectangle(x+inset, y+h-1-row, w-2*inset, 1, color, alpha);
    }
}
namespace {
uint64_t imageSignature(const Image& source) {
    const size_t n = source.pixels.size();
    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    mix(uint64_t(source.width));
    mix(uint64_t(source.height));
    mix(uint64_t(n));
    if (n > 0) {
        const size_t step = std::max<size_t>(1, n / 7);
        for (size_t i = 0; i < n; i += step) mix(source.pixels[i]);
        mix(source.pixels[n - 1]);
    }
    return h;
}

struct ScaledImageKey {
    const uint32_t* ptr = nullptr;
    int srcW = 0, srcH = 0;
    uint64_t sig = 0;
    int w = 0, h = 0;
    int radius = -1; // -1 = plain image(), >=0 = imageRounded()
    bool cover = false;
    bool operator==(const ScaledImageKey& o) const {
        return ptr == o.ptr && srcW == o.srcW && srcH == o.srcH &&
               sig == o.sig && w == o.w && h == o.h &&
               radius == o.radius && cover == o.cover;
    }
};

struct ScaledImageEntry {
    ScaledImageKey key;
    std::vector<uint32_t> argb;
    bool allOpaque = false;
    int innerL = 0, innerR = 0, innerT = 0, innerB = 0;
    uint64_t lastUse = 0;
};

ScaledImageEntry buildScaledImage(const Image& source, int w, int h, int radius, bool cover, uint64_t sig) {
    ScaledImageEntry out;
    out.key = {source.pixels.data(), source.width, source.height, sig, w, h, radius, cover};
    out.argb.assign(size_t(w) * h, 0);
    const double scale = cover
        ? std::max(double(w) / source.width, double(h) / source.height)
        : std::min(double(w) / source.width, double(h) / source.height);
    const int dw = std::max(1, int(source.width * scale));
    const int dh = std::max(1, int(source.height * scale));
    const int left = (w - dw) / 2, top = (h - dh) / 2;
    const int lx0 = std::max(0, left), lx1 = std::min(w, left + dw);
    const int ly0 = std::max(0, top), ly1 = std::min(h, top + dh);
    const bool rounded = radius >= 0;
    const float r = rounded ? std::min({std::max(0.0f, float(radius)), w * 0.5f, h * 0.5f}) : 0.0f;
    const float cx = w * 0.5f, cy = h * 0.5f;
    const float hw = w * 0.5f, hh = h * 0.5f;
    const int ir = rounded ? int(std::ceil(r)) + 1 : 0;
    out.innerL = rounded ? std::min(w, ir) : 0;
    out.innerR = rounded ? std::max(0, w - ir) : w;
    out.innerT = rounded ? std::min(h, ir) : 0;
    out.innerB = rounded ? std::max(0, h - ir) : h;

    // Precompute horizontal bilinear coords once!
    struct XTap { int x0, x1; uint16_t fx; };
    std::vector<XTap> xtaps(std::max(0, lx1 - lx0));
    for (int lx = lx0; lx < lx1; ++lx) {
        const double sx = std::clamp((lx - left + 0.5) * source.width / dw - 0.5, 0.0, double(source.width - 1));
        const int x0 = int(sx);
        xtaps[lx - lx0] = {x0, std::min(x0 + 1, source.width - 1), uint16_t(std::clamp((sx - x0) * 256.0 + 0.5, 0.0, 256.0))};
    }

    bool interiorOpaque = (lx0 == 0 && lx1 == w && ly0 <= out.innerT && ly1 >= out.innerB && out.innerT < out.innerB);
    for (int ly = ly0; ly < ly1; ++ly) {
        const double sy = std::clamp((ly - top + 0.5) * source.height / dh - 0.5, 0.0, double(source.height - 1));
        const int y0 = int(sy), y1 = std::min(y0 + 1, source.height - 1);
        const uint32_t fy = uint32_t(std::clamp((sy - y0) * 256.0 + 0.5, 0.0, 256.0));
        const uint32_t ify = 256u - fy;
        const uint32_t* srow0 = source.pixels.data() + size_t(y0) * source.width;
        const uint32_t* srow1 = source.pixels.data() + size_t(y1) * source.width;
        uint32_t* drow = out.argb.data() + size_t(ly) * w;
        const bool cornerY = rounded && (ly < ir || ly >= h - ir);
        const bool inInteriorRow = (ly >= out.innerT && ly < out.innerB);
        const float py = (ly + 0.5f) - cy;
        for (int lx = lx0; lx < lx1; ++lx) {
            unsigned cov256 = 256u;
            if (cornerY && (lx < ir || lx >= w - ir)) {
                const float d = roundedBoxSdf((lx + 0.5f) - cx, py, hw, hh, r);
                if (d >= 0.7f) continue;
                const float c = std::clamp(0.5f - d, 0.0f, 1.0f);
                cov256 = unsigned(c * 256.0f + 0.5f);
                if (!cov256) continue;
            }
            const auto& xt = xtaps[lx - lx0];
            const uint32_t fx = xt.fx, ifx = 256u - fx;
            const uint32_t c00 = srow0[xt.x0], c10 = srow0[xt.x1];
            const uint32_t c01 = srow1[xt.x0], c11 = srow1[xt.x1];
            auto interp = [&](unsigned sh) -> uint32_t {
                const uint32_t t0 = ((c00 >> sh) & 255u) * ifx + ((c10 >> sh) & 255u) * fx;
                const uint32_t t1 = ((c01 >> sh) & 255u) * ifx + ((c11 >> sh) & 255u) * fx;
                return (t0 * ify + t1 * fy + 32768u) >> 16;
            };
            const uint32_t a = (interp(24) * cov256) >> 8;
            if (inInteriorRow && a != 255u) interiorOpaque = false;
            drow[lx] = (a << 24) | (interp(16) << 16) | (interp(8) << 8) | interp(0);
        }
    }
    out.allOpaque = interiorOpaque;
    return out;
}

const ScaledImageEntry& getCachedScaledImage(const Image& source, int w, int h, int radius, bool cover) {
    static std::vector<ScaledImageEntry> largeCache; // up to 3 entries > 500k px (~25 MB max)
    static std::vector<ScaledImageEntry> smallCache; // up to 64 entries <= 500k px (~17 MB max)
    static uint64_t useTick = 0;
    const uint64_t tick = ++useTick;
    const uint64_t sig = imageSignature(source);
    const ScaledImageKey key{source.pixels.data(), source.width, source.height, sig, w, h, radius, cover};
    const bool isLarge = (int64_t(w) * int64_t(h) > 500000);
    auto& pool = isLarge ? largeCache : smallCache;
    const size_t maxEntries = isLarge ? 3u : 64u;
    for (auto& e : pool) {
        if (e.key == key) { e.lastUse = tick; return e; }
    }
    ScaledImageEntry built = buildScaledImage(source, w, h, radius, cover, sig);
    built.lastUse = tick;
    if (pool.size() < maxEntries) {
        pool.push_back(std::move(built));
        return pool.back();
    }
    size_t victim = 0;
    for (size_t i = 1; i < pool.size(); ++i)
        if (pool[i].lastUse < pool[victim].lastUse) victim = i;
    pool[victim] = std::move(built);
    return pool[victim];
}

void blitCachedImage(std::vector<uint32_t>& dstPixels, const ScaledImageEntry& entry,
                     int x, int y, uint8_t opacity) {
    if (opacity == 0) return;
    const int w = entry.key.w, h = entry.key.h;
    const int lx0 = std::max(0, -x), lx1 = std::min(w, Canvas::Width - x);
    const int ly0 = std::max(0, -y), ly1 = std::min(h, Canvas::Height - y);
    if (lx0 >= lx1 || ly0 >= ly1) return;
    const int span = lx1 - lx0;
    const bool fullOpaque = (opacity == 255);
    const bool useRowMemcpy = fullOpaque && entry.allOpaque;
    for (int ly = ly0; ly < ly1; ++ly) {
        const uint32_t* srow = entry.argb.data() + size_t(ly) * w + lx0;
        uint32_t* drow = dstPixels.data() + size_t(y + ly) * Canvas::Width + (x + lx0);
        if (useRowMemcpy && ly >= entry.innerT && ly < entry.innerB) {
            std::memcpy(drow, srow, size_t(span) * sizeof(uint32_t));
            continue;
        }
        if (fullOpaque) {
            for (int i = 0; i < span; ++i) {
                const uint32_t sc = srow[i];
                const unsigned a = sc >> 24;
                if (a == 0) continue;
                if (a == 255u) { drow[i] = 0xff000000u | sc; continue; }
                const unsigned inv = 256u - a;
                const uint32_t prev = drow[i];
                const unsigned r = (((sc >> 16) & 255u) * a + ((prev >> 16) & 255u) * inv) >> 8;
                const unsigned g = (((sc >> 8) & 255u) * a + ((prev >> 8) & 255u) * inv) >> 8;
                const unsigned b = ((sc & 255u) * a + (prev & 255u) * inv) >> 8;
                drow[i] = 0xff000000u | (r << 16) | (g << 8) | b;
            }
        } else {
            const unsigned op = opacity;
            const unsigned opInv = 256u - op;
            if (entry.allOpaque && ly >= entry.innerT && ly < entry.innerB) {
                for (int i = 0; i < span; ++i) {
                    const uint32_t sc = srow[i];
                    const uint32_t prev = drow[i];
                    const unsigned r = (((sc >> 16) & 255u) * op + ((prev >> 16) & 255u) * opInv) >> 8;
                    const unsigned g = (((sc >> 8) & 255u) * op + ((prev >> 8) & 255u) * opInv) >> 8;
                    const unsigned b = ((sc & 255u) * op + (prev & 255u) * opInv) >> 8;
                    drow[i] = 0xff000000u | (r << 16) | (g << 8) | b;
                }
            } else {
                for (int i = 0; i < span; ++i) {
                    const uint32_t sc = srow[i];
                    const unsigned pa = sc >> 24;
                    if (pa == 0) continue;
                    const unsigned a = (pa * op) >> 8;
                    if (a == 0) continue;
                    const unsigned inv = 256u - a;
                    const uint32_t prev = drow[i];
                    const unsigned r = (((sc >> 16) & 255u) * a + ((prev >> 16) & 255u) * inv) >> 8;
                    const unsigned g = (((sc >> 8) & 255u) * a + ((prev >> 8) & 255u) * inv) >> 8;
                    const unsigned b = ((sc & 255u) * a + (prev & 255u) * inv) >> 8;
                    drow[i] = 0xff000000u | (r << 16) | (g << 8) | b;
                }
            }
        }
    }
}
} // namespace

void Canvas::image(const Image& source, int x, int y, int w, int h, uint8_t opacity, bool cover) {
    if (source.width <= 0 || source.height <= 0 || w <= 0 || h <= 0 || opacity == 0) return;
    if (size_t(source.width) * size_t(source.height) > source.pixels.size()) return;
    const auto& entry = getCachedScaledImage(source, w, h, -1, cover);
    blitCachedImage(pixels, entry, x, y, opacity);
}
void Canvas::imageRounded(const Image& source, int x, int y, int w, int h, int radius, uint8_t opacity, bool cover) {
    if (source.width <= 0 || source.height <= 0 || w <= 0 || h <= 0 || opacity == 0) return;
    if (size_t(source.width) * size_t(source.height) > source.pixels.size()) return;
    const int rad = std::max(0, radius);
    const auto& entry = getCachedScaledImage(source, w, h, rad, cover);
    blitCachedImage(pixels, entry, x, y, opacity);
}

void Canvas::background(double time, bool animate, BgLayout layout) {
    static SceneCache cache;
    if (!cache.valid || cache.layout != layout) cache.build(layout);

    // 1. Single fast memcpy of the pre-baked HD steel-slate + 3D SDF grooves base (~1 ms on PS4).
    std::memcpy(pixels.data(), cache.base.data(), size_t(Width) * Height * sizeof(uint32_t));
    if (!animate) time = 0.0;
    uint32_t* dst = pixels.data();

    // Precompute pulse head positions ONCE per pulse (reused static buffer).
    static std::vector<double> pulseHeads;
    pulseHeads.assign(cache.pulses.size(), 0.0);
    if (animate) {
        for (size_t i = 0; i < cache.pulses.size(); ++i) {
            const auto& p = cache.pulses[i];
            const double span = p.horiz ? double(std::abs(p.x1 - p.x0)) : double(std::abs(p.y1 - p.y0));
            const double loopLen = span + p.trail + 220.0;
            const double off = std::fmod(std::max(0.0, time) * p.speed + p.phase, loopLen);
            pulseHeads[i] = p.horiz
                ? (p.dirPos ? (double(p.x0) + off) : (double(p.x0) - off))
                : (p.dirPos ? (double(p.y0) + off) : (double(p.y0) - off));
        }
    }

    // 2. Integer-blit real Pillow GaussianBlur Sarmizegetusa Andesite Sun Disc rays & mystic aura.
    for (const auto& sun : cache.suns) {
        const float breath = evalFlicker(time, animate, sun.id, 0.75);
        addMask(dst, int(sun.cx) - 80, int(sun.cy) - 80, 160, 160, cache.disk160, kCyan,
                unsigned(sun.auraStr * (0.65f + 0.55f * breath) * 256.0f));
        addMask(dst, int(sun.cx) - 48, int(sun.cy) - 48, 96, 96, cache.disk96, kGold,
                unsigned(sun.auraStr * (0.75f + 0.55f * breath) * 256.0f));
        const float sweepDeg = animate ? float(std::fmod(time * 28.0 + double(sun.id) * 17.0, 360.0)) : 45.0f;
        for (const auto& r : sun.rays) {
            float da = std::fabs(r.midDeg - sweepDeg);
            if (da > 180.0f) da = 360.0f - da;
            const float lit = animate ? std::pow(std::clamp(float(1.0f - da / 78.0f), 0.0f, 1.0f), 1.35f) : 0.6f;
            const float bScale = 0.22f + lit * 0.85f;
            const uint32_t col = lit > 0.55f ? kGoldHi : (lit > 0.22f ? kGold : kCyan);
            addMask(dst, r.x, r.y, r.w, r.h, r.body.data(), col, unsigned(bScale * 256.0f));
            if (lit > 0.24f) {
                addMask(dst, r.x, r.y, r.w, r.h, r.rim.data(), kIce, unsigned(lit * 145.0f));
                addMask(dst, r.tipX - 24, r.tipY - 24, 48, 48, cache.disk48,
                        lit > 0.55f ? kGold : kCyan, unsigned(lit * 145.0f));
            }
        }
    }

    // 3. Integer-blit glowing static masks (arcs, lines, wolf-teeth with wave boost, meanders).
    for (const auto& ml : cache.layers) {
        const float f = evalFlicker(time, animate, ml.id, ml.speed);
        float inten = ml.peak * (0.42f + 0.58f * f);
        uint32_t hCol = ml.haloCol;
        if (ml.pulseIdx >= 0 && ml.pulseIdx < int(cache.pulses.size())) {
            const auto& p = cache.pulses[ml.pulseIdx];
            float boost = 0.0f;
            if (animate) {
                const double dist = p.dirPos ? (pulseHeads[ml.pulseIdx] - double(ml.xm)) : (double(ml.xm) - pulseHeads[ml.pulseIdx]);
                if (dist >= 0.0 && dist <= p.trail) {
                    const float u = float(1.0 - dist / p.trail);
                    boost = u * u;
                }
            }
            inten = 0.26f + f * 0.26f + boost * 0.90f;
            hCol = boost > 0.25f ? ml.auraCol : kGold;
        }
        const unsigned sc = unsigned(std::clamp(inten, 0.0f, 1.35f) * 256.0f);
        addMask(dst, ml.x, ml.y, ml.w, ml.h, ml.halo.data(), hCol, sc);
        addMask(dst, ml.x, ml.y, ml.w, ml.h, ml.core.data(), ml.coreCol, sc);
    }

    // 4. Integer-blit Getic spirals + orbiting luminous mystic head!
    for (const auto& sp : cache.spirals) {
        const float lit = evalFlicker(time, animate, sp.id, 0.9);
        addMask(dst, int(sp.cx) - 48, int(sp.cy) - 48, 96, 96, cache.disk96, sp.auraCol, unsigned((0.35f + lit * 0.45f) * 256.0f));
        addMask(dst, sp.x, sp.y, sp.w, sp.h, sp.coil.data(), kGold, unsigned((0.55f + lit * 0.45f) * 256.0f));
        if (animate && !sp.path.empty()) {
            const double u = std::fmod(time * 0.30 + double(hash01(sp.id * 23u)), 1.0);
            const size_t idx = std::min(sp.path.size() - 1, size_t(u * double(sp.path.size() - 1)));
            const auto pt = sp.path[idx];
            addMask(dst, pt.first - 24, pt.second - 24, 48, 48, cache.disk48, sp.auraCol, 220);
            addMask(dst, pt.first - 24, pt.second - 24, 48, 48, cache.disk48, kIce, 145);
        }
    }

    // 5. Integer-blit silky continuous Pillow GaussianBlur comet pulses flowing underneath cards & panels!
    if (animate) {
        for (size_t i = 0; i < cache.pulses.size(); ++i) {
            const auto& p = cache.pulses[i];
            const float modF = 0.78f + 0.28f * evalFlicker(time, true, p.flickId, 1.25);
            const unsigned sc = unsigned(std::clamp(p.peak * modF, 0.0f, 1.25f) * 256.0f);
            if (p.horiz) {
                const int minX = std::min(p.x0, p.x1), maxX = std::max(p.x0, p.x1);
                blitCometH(dst, int(pulseHeads[i]), p.y0, p.dirPos, cache.comet, p.coreCol, p.haloCol, sc, minX, maxX);
                if (pulseHeads[i] >= minX && pulseHeads[i] <= maxX)
                    addMask(dst, int(pulseHeads[i]) - 24, p.y0 - 24, 48, 48, cache.disk48, p.coreCol, (sc * 215u) >> 8);
            } else {
                const int minY = std::min(p.y0, p.y1), maxY = std::max(p.y0, p.y1);
                blitCometV(dst, p.x0, int(pulseHeads[i]), p.dirPos, cache.comet, p.coreCol, p.haloCol, sc, minY, maxY);
                if (pulseHeads[i] >= minY && pulseHeads[i] <= maxY)
                    addMask(dst, p.x0 - 24, int(pulseHeads[i]) - 24, 48, 48, cache.disk48, p.coreCol, (sc * 215u) >> 8);
            }
        }
    }

    // 6. Integer-blit flickering glowing jewel nodes!
    for (const auto& n : cache.nodes) {
        const float lit = evalFlicker(time, animate, n.id, n.speed);
        addMask(dst, n.x - 24, n.y - 24, 48, 48, cache.disk48, n.col, unsigned((0.36f + lit * 0.65f) * 256.0f));
        addMask(dst, n.x - 24, n.y - 24, 48, 48, cache.disk48, n.coreCol, unsigned(lit * 130.0f));
    }
}

void Canvas::writePpm(const std::string& path) const {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) throw std::runtime_error("Cannot write preview");
    std::fprintf(file, "P6\n%d %d\n255\n", Width, Height);
    for (uint32_t color : pixels) {
        unsigned char rgb[] = {static_cast<unsigned char>(color >> 16), static_cast<unsigned char>(color >> 8), static_cast<unsigned char>(color)};
        std::fwrite(rgb, 1, 3, file);
    }
    std::fclose(file);
}
}
