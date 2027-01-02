#include "canvas.hpp"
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

void Canvas::background(double time, bool animate, BgLayout /*layout*/) {
    static std::vector<uint32_t> baseOcean;
    if (baseOcean.empty()) {
        baseOcean.resize(size_t(Width) * Height);
        for (int y = 0; y < Height; ++y) {
            const double f = double(y) / Height;
            const uint32_t color = 0xff000000u
                | (uint32_t(9 + 5 * f) << 16)
                | (uint32_t(51 - 25 * f) << 8)
                | uint32_t(94 - 35 * f);
            std::fill(baseOcean.begin() + size_t(y) * Width, baseOcean.begin() + size_t(y + 1) * Width, color);
        }
    }
    std::memcpy(pixels.data(), baseOcean.data(), size_t(Width) * Height * sizeof(uint32_t));
    if (!animate) time = 0;

    // Pre-bake each classic ocean bubble's fill + ring alpha mask once for crisp, fast integer blitting on PS4.
    struct BubbleSprite { int dim = 0; float radius = 0.0f; std::vector<uint8_t> fillA; std::vector<uint8_t> ringA; };
    static BubbleSprite sprites[18];
    if (sprites[0].dim == 0) {
        for (int i = 0; i < 18; ++i) {
            const float radius = float(18 + (i * 47 % 95));
            const int half = int(std::ceil(radius)) + 2;
            const int dim = half * 2;
            auto& sp = sprites[i];
            sp.dim = dim; sp.radius = radius;
            sp.fillA.assign(size_t(dim) * dim, 0);
            sp.ringA.assign(size_t(dim) * dim, 0);
            for (int yy = 0; yy < dim; ++yy) {
                const float dy = (yy + 0.5f) - float(half);
                for (int xx = 0; xx < dim; ++xx) {
                    const float dx = (xx + 0.5f) - float(half);
                    const float d = std::sqrt(dx * dx + dy * dy) - radius;
                    if (d > 1.0f) continue;
                    const float fillCov = std::clamp(0.5f - d, 0.0f, 1.0f);
                    const float ringCov = std::clamp(1.0f - float(std::fabs(d + 0.5f)), 0.0f, 1.0f);
                    sp.fillA[size_t(yy) * dim + xx] = uint8_t(fillCov * 9.0f + 0.5f);
                    sp.ringA[size_t(yy) * dim + xx] = uint8_t(ringCov * 15.0f + 0.5f);
                }
            }
        }
    }
    for (int i = 0; i < 18; ++i) {
        const auto& sp = sprites[i];
        const float cx = float(std::fmod(i * 397.0 + std::sin(time * .13 + i) * 80 + 150, Width + 200)) - 50.0f;
        const float cy = Height + sp.radius - float(std::fmod(i * 173.0 + time * (8 + i % 7), Height + sp.radius * 2));
        const int half = sp.dim / 2;
        const int ox = int(cx) - half, oy = int(cy) - half;
        const int x0 = std::max(0, ox), x1 = std::min(Width, ox + sp.dim);
        const int y0 = std::max(0, oy), y1 = std::min(Height, oy + sp.dim);
        if (x0 >= x1 || y0 >= y1) continue;
        for (int yy = y0; yy < y1; ++yy) {
            const size_t rowOff = size_t(yy - oy) * sp.dim + size_t(x0 - ox);
            const uint8_t* frow = sp.fillA.data() + rowOff;
            const uint8_t* rrow = sp.ringA.data() + rowOff;
            uint32_t* out = pixels.data() + size_t(yy) * Width + x0;
            const int span = x1 - x0;
            for (int k = 0; k < span; ++k) {
                uint32_t px = out[k];
                if (frow[k]) px = blend(px, 0x8accf3u, frow[k]);
                if (rrow[k]) px = blend(px, 0xb9e6ffu, rrow[k]);
                out[k] = px;
            }
        }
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
