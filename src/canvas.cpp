#include "canvas.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#ifndef PSGI_HOST
#include <orbis/Sysmodule.h>
#endif

namespace psgi {
namespace {
uint32_t blend(uint32_t previous, uint32_t color, unsigned alpha) {
    if (alpha == 255) return 0xff000000 | color;
    uint32_t out = 0xff000000;
    for (unsigned shift : {0u, 8u, 16u})
        out |= ((((color >> shift) & 255) * alpha + ((previous >> shift) & 255) * (255 - alpha)) / 255) << shift;
    return out;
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
    if (w <= 0 || h <= 0 || x >= Width || y >= Height || x + w <= 0 || y + h <= 0) return;
    int right = std::min(Width, x + w), bottom = std::min(Height, y + h);
    for (int row = std::max(0, y); row < bottom; ++row) {
        auto* target = pixels.data() + row * Width;
        if (alpha == 255) std::fill(target + std::max(0, x), target + std::max(0, right), 0xff000000 | color);
        else for (int col = std::max(0, x); col < right; ++col) target[col] = blend(target[col], color, alpha);
    }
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
            // Fast solid span for interior rows
            const int sx = std::max(0, x), ex = std::min(Width, x + w);
            if (alpha == 255) std::fill(target + sx, target + ex, 0xff000000 | color);
            else for (int col = sx; col < ex; ++col) target[col] = blend(target[col], color, alpha);
            continue;
        }
        const float py = (row + 0.5f) - cy;
        for (int col = beginX; col < endX; ++col) {
            if (col >= innerL && col < innerR) {
                if (row >= y && row < y + h) {
                    if (alpha == 255) target[col] = 0xff000000 | color;
                    else target[col] = blend(target[col], color, alpha);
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
void Canvas::image(const Image& source, int x, int y, int w, int h, uint8_t opacity, bool cover) {
    if (source.width <= 0 || source.height <= 0 || w <= 0 || h <= 0) return;
    double scale = cover ? std::max(double(w) / source.width, double(h) / source.height) : std::min(double(w) / source.width, double(h) / source.height);
    int dw = std::max(1, int(source.width * scale)), dh = std::max(1, int(source.height * scale));
    int left = x + (w - dw) / 2, top = y + (h - dh) / 2;
    int beginX = std::max({0, x, left}), endX = std::min({Width, x + w, left + dw});
    int beginY = std::max({0, y, top}), endY = std::min({Height, y + h, top + dh});
    std::vector<int> indices(std::max(0, endX - beginX));
    for (int xx = beginX; xx < endX; ++xx) indices[xx - beginX] = (xx - left) * source.width / dw;
    for (int yy = beginY; yy < endY; ++yy) {
        const auto* input = source.pixels.data() + ((yy - top) * source.height / dh) * source.width;
        auto* output = pixels.data() + yy * Width;
        for (int xx = beginX; xx < endX; ++xx) {
            uint32_t color = input[indices[xx - beginX]];
            unsigned alpha = (color >> 24) * opacity / 255;
            output[xx] = blend(output[xx], color & 0xffffff, alpha);
        }
    }
}
void Canvas::imageRounded(const Image& source, int x, int y, int w, int h, int radius, uint8_t opacity, bool cover) {
    if (source.width <= 0 || source.height <= 0 || w <= 0 || h <= 0) return;
    const float r = std::min({std::max(0.0f, float(radius)), w * 0.5f, h * 0.5f});
    const double scale = cover ? std::max(double(w)/source.width, double(h)/source.height) :
                                 std::min(double(w)/source.width, double(h)/source.height);
    const int dw = std::max(1,int(source.width*scale)), dh = std::max(1,int(source.height*scale));
    const int left=x+(w-dw)/2, top=y+(h-dh)/2;
    const int beginX=std::max({0,x,left}), endX=std::min({Width,x+w,left+dw});
    const int beginY=std::max({0,y,top}), endY=std::min({Height,y+h,top+dh});
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const float hw = w * 0.5f, hh = h * 0.5f;
    const int ir = int(std::ceil(r)) + 1;
    for (int yy=beginY; yy<endY; ++yy) {
        const float py = (yy + 0.5f) - cy;
        const bool cornerY = (yy < y + ir || yy >= y + h - ir);
        const double srcY = std::clamp((yy - top + 0.5) * source.height / dh - 0.5, 0.0, double(source.height - 1));
        const int y0 = int(srcY), y1 = std::min(y0 + 1, source.height - 1);
        const float fy = float(srcY - y0);
        auto* out = pixels.data() + size_t(yy) * Width;
        for (int xx=beginX; xx<endX; ++xx) {
            float cov = 1.0f;
            if (cornerY && (xx < x + ir || xx >= x + w - ir)) {
                const float d = roundedBoxSdf((xx + 0.5f) - cx, py, hw, hh, r);
                if (d >= 0.7f) continue;
                cov = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.0f) continue;
            }
            const double srcX = std::clamp((xx - left + 0.5) * source.width / dw - 0.5, 0.0, double(source.width - 1));
            const int x0 = int(srcX), x1 = std::min(x0 + 1, source.width - 1);
            const float fx = float(srcX - x0);
            const uint32_t c00 = source.pixels[size_t(y0) * source.width + x0];
            const uint32_t c10 = source.pixels[size_t(y0) * source.width + x1];
            const uint32_t c01 = source.pixels[size_t(y1) * source.width + x0];
            const uint32_t c11 = source.pixels[size_t(y1) * source.width + x1];
            auto sampleCh = [&](int sh) -> uint32_t {
                const float t0 = ((c00 >> sh) & 255) * (1 - fx) + ((c10 >> sh) & 255) * fx;
                const float t1 = ((c01 >> sh) & 255) * (1 - fx) + ((c11 >> sh) & 255) * fx;
                return static_cast<uint32_t>(std::clamp(t0 * (1 - fy) + t1 * fy + 0.5f, 0.0f, 255.0f));
            };
            const uint32_t rgb = (sampleCh(16) << 16) | (sampleCh(8) << 8) | sampleCh(0);
            const unsigned alpha = static_cast<unsigned>(sampleCh(24) * (opacity / 255.0f) * cov + 0.5f);
            if (alpha) out[xx] = blend(out[xx], rgb, alpha);
        }
    }
}
void Canvas::background(double time, bool animate, BgLayout layout) {
    // Crisp, bright steel-slate base matching the interior of the Playarr diamond emblem
    // (#0e1d30 edges -> #213c5a lit center, zero dark fog overlay).
    const float fcx = Width * 0.50f, fcy = Height * 0.44f;
    const float invRx = 1.0f / (Width * 0.64f), invRy = 1.0f / (Height * 0.70f);
    for (int y = 0; y < Height; ++y) {
        const float dy = (float(y) - fcy) * invRy;
        const float dy2 = dy * dy;
        auto* row = pixels.data() + size_t(y) * Width;
        for (int x = 0; x < Width; ++x) {
            const float dx = (float(x) - fcx) * invRx;
            const float d2 = std::min(1.0f, dx * dx + dy2);
            const float lit = 1.0f - d2;
            const uint32_t r = uint32_t(14 + lit * 19.0f);
            const uint32_t g = uint32_t(29 + lit * 30.0f);
            const uint32_t b = uint32_t(48 + lit * 40.0f);
            row[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
    if (!animate) time = 0.0;

    constexpr uint32_t GROOVE = 0x040a11u;
    constexpr uint32_t SHADOW = 0x091320u;
    constexpr uint32_t STEEL  = 0x45739eu;
    constexpr uint32_t CYAN   = 0x38bdf8u;
    constexpr uint32_t SKY    = 0x7dd3fcu;
    constexpr uint32_t ICE    = 0xf0f9ffu;
    constexpr uint32_t GOLD   = 0xe0b254u;
    constexpr uint32_t GOLDHI = 0xfff3c8u;
    constexpr double   PI     = 3.14159265358979323846;

    // Clamped alpha blend helper (for dark bevels & crisp ink)
    auto blendPx = [&](int px, int py, uint32_t color, float alpha01) {
        if (px < 0 || px >= Width || py < 0 || py >= Height || alpha01 <= 0.002f) return;
        const unsigned a = unsigned(std::min(1.0f, alpha01) * 255.0f + 0.5f);
        if (!a) return;
        auto& dst = pixels[size_t(py) * Width + px];
        dst = blend(dst, color, a);
    };

    // Additive light blend helper (produces rich, saturated luminous neon/gold bloom without muddy darkening!)
    auto addPx = [&](int px, int py, uint32_t color, float alpha01) {
        if (px < 0 || px >= Width || py < 0 || py >= Height || alpha01 <= 0.002f) return;
        const float a = std::min(1.25f, alpha01);
        auto& dst = pixels[size_t(py) * Width + px];
        const unsigned dr = (dst >> 16) & 255u;
        const unsigned dg = (dst >> 8) & 255u;
        const unsigned db = dst & 255u;
        const unsigned sr = (color >> 16) & 255u;
        const unsigned sg = (color >> 8) & 255u;
        const unsigned sb = color & 255u;
        const unsigned r = std::min(255u, dr + unsigned(float(sr) * a));
        const unsigned g = std::min(255u, dg + unsigned(float(sg) * a));
        const unsigned b = std::min(255u, db + unsigned(float(sb) * a));
        dst = 0xff000000u | (r << 16) | (g << 8) | b;
    };

    // Deterministic pseudo-random organic flicker (smooth sanctuary shimmer + rare brief dips/surges).
    auto hash01 = [](uint32_t s) -> float {
        s ^= s >> 16; s *= 0x7feb352du; s ^= s >> 15; s *= 0x846ca68bu; s ^= s >> 16;
        return float(s & 0x00ffffffu) / float(0x01000000u);
    };
    auto flicker = [&](uint32_t id, double speed = 1.0) -> float {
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
    };

    // Exact SDF distance from point (px, py) to segment (x0,y0)-(x1,y1).
    auto segDist = [](float px, float py, float x0, float y0, float x1, float y1, float& tOut) -> float {
        const float vx = x1 - x0, vy = y1 - y0;
        const float len2 = vx * vx + vy * vy;
        float t = len2 > 1e-4f ? ((px - x0) * vx + (py - y0) * vy) / len2 : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        tOut = t;
        const float dx = px - (x0 + vx * t);
        const float dy = py - (y0 + vy * t);
        return std::sqrt(dx * dx + dy * dy);
    };

    // Anti-aliased thick 3D engraved straight groove (zero staircase / 8-bit pixels).
    auto grooveLine = [&](int x0, int y0, int x1, int y1, float halfW = 1.6f) {
        const int pad = int(std::ceil(halfW)) + 4;
        const int minX = std::max(0, std::min(x0, x1) - pad);
        const int maxX = std::min(Width - 1, std::max(x0, x1) + pad);
        const int minY = std::max(0, std::min(y0, y1) - pad);
        const int maxY = std::min(Height - 1, std::max(y0, y1) + pad);
        // Fast path for exact horizontal / vertical lines
        if (y0 == y1) {
            const float cy = float(y0);
            for (int y = minY; y <= maxY; ++y) {
                const float d = std::fabs((float(y) + 0.5f) - cy);
                const float core = std::clamp(halfW + 0.6f - d, 0.0f, 1.0f);
                const float sh   = std::clamp(float(1.2f - std::fabs((float(y) + 0.5f) - (cy - halfW - 1.0f))), 0.0f, 1.0f);
                const float hi   = std::clamp(float(1.2f - std::fabs((float(y) + 0.5f) - (cy + halfW + 1.0f))), 0.0f, 1.0f);
                for (int x = minX; x <= maxX; ++x) {
                    if (core > 0.0f) blendPx(x, y, GROOVE, core * 0.88f);
                    else if (sh > 0.0f) blendPx(x, y, SHADOW, sh * 0.55f);
                    else if (hi > 0.0f) blendPx(x, y, STEEL, hi * 0.52f);
                }
            }
            return;
        }
        if (x0 == x1) {
            const float cx = float(x0);
            for (int x = minX; x <= maxX; ++x) {
                const float d = std::fabs((float(x) + 0.5f) - cx);
                const float core = std::clamp(halfW + 0.6f - d, 0.0f, 1.0f);
                const float sh   = std::clamp(float(1.2f - std::fabs((float(x) + 0.5f) - (cx - halfW - 1.0f))), 0.0f, 1.0f);
                const float hi   = std::clamp(float(1.2f - std::fabs((float(x) + 0.5f) - (cx + halfW + 1.0f))), 0.0f, 1.0f);
                for (int y = minY; y <= maxY; ++y) {
                    if (core > 0.0f) blendPx(x, y, GROOVE, core * 0.88f);
                    else if (sh > 0.0f) blendPx(x, y, SHADOW, sh * 0.55f);
                    else if (hi > 0.0f) blendPx(x, y, STEEL, hi * 0.52f);
                }
            }
            return;
        }
        // Smooth SDF diagonal segment
        float t = 0.0f;
        const float fx0 = float(x0) + 0.5f, fy0 = float(y0) + 0.5f;
        const float fx1 = float(x1) + 0.5f, fy1 = float(y1) + 0.5f;
        for (int y = minY; y <= maxY; ++y) {
            const float py = float(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = float(x) + 0.5f;
                const float d = segDist(px, py, fx0, fy0, fx1, fy1, t);
                if (d < halfW + 0.6f) {
                    blendPx(x, y, GROOVE, std::clamp(halfW + 0.6f - d, 0.0f, 1.0f) * 0.86f);
                } else if (d < halfW + 2.1f) {
                    const float rim = 1.0f - (d - (halfW + 0.6f)) / 1.5f;
                    blendPx(x, y, (py > fy0) ? STEEL : SHADOW, rim * 0.44f);
                }
            }
        }
    };

    // Smooth thick SDF glowing neon/gold line (bright white/gold core + rich saturated mid + wide soft bloom!).
    auto glowSegment = [&](float x0, float y0, float x1, float y1, float halfW, float glowW,
                           uint32_t coreCol, uint32_t haloCol, float intensity, bool taperEnds = true) {
        if (intensity <= 0.01f) return;
        const int pad = int(std::ceil(glowW)) + 2;
        const int minX = std::max(0, int(std::floor(std::min(x0, x1))) - pad);
        const int maxX = std::min(Width - 1, int(std::ceil(std::max(x0, x1))) + pad);
        const int minY = std::max(0, int(std::floor(std::min(y0, y1))) - pad);
        const int maxY = std::min(Height - 1, int(std::ceil(std::max(y0, y1))) + pad);
        for (int y = minY; y <= maxY; ++y) {
            const float py = float(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = float(x) + 0.5f;
                float t = 0.0f;
                const float d = segDist(px, py, x0, y0, x1, y1, t);
                if (d >= glowW) continue;
                const float env = taperEnds ? float(std::pow(std::sin(PI * double(t)), 0.55)) : 1.0f;
                const float gNorm = 1.0f - d / glowW;
                const float halo = gNorm * gNorm * 0.62f * intensity * env;
                addPx(x, y, haloCol, halo);
                if (d < halfW + 1.0f) {
                    const float core = std::clamp(halfW + 0.7f - d, 0.0f, 1.0f) * intensity * env;
                    addPx(x, y, coreCol, core * 0.88f);
                }
            }
        }
    };

    // Smooth AA circular/curved groove arc using exact SDF radial distance.
    auto grooveArc = [&](float cx, float cy, float r, float a0Deg, float a1Deg, float halfW = 1.5f) {
        const float outer = r + halfW + 2.5f;
        const int minX = std::max(0, int(cx - outer));
        const int maxX = std::min(Width - 1, int(cx + outer));
        const int minY = std::max(0, int(cy - outer));
        const int maxY = std::min(Height - 1, int(cy + outer));
        float span = a1Deg - a0Deg;
        if (span < 0) span += 360.0f;
        const bool full = span >= 359.5f;
        auto normDeg = [](float d) {
            while (d < 0.0f) d += 360.0f;
            while (d >= 360.0f) d -= 360.0f;
            return d;
        };
        const float start = normDeg(a0Deg);
        for (int y = minY; y <= maxY; ++y) {
            const float dy = float(y) + 0.5f - cy;
            for (int x = minX; x <= maxX; ++x) {
                const float dx = float(x) + 0.5f - cx;
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float dr = std::fabs(dist - r);
                if (dr > halfW + 2.4f) continue;
                if (!full) {
                    float ang = normDeg(std::atan2(dy, dx) * float(180.0 / PI));
                    float rel = normDeg(ang - start);
                    if (rel > span + 1.5f) continue;
                }
                if (dr < halfW + 0.6f) {
                    blendPx(x, y, GROOVE, std::clamp(halfW + 0.6f - dr, 0.0f, 1.0f) * 0.86f);
                } else {
                    const float rim = 1.0f - (dr - (halfW + 0.6f)) / 1.8f;
                    blendPx(x, y, dist > r ? STEEL : SHADOW, rim * 0.48f);
                }
            }
        }
    };

    // Smooth thick SDF glowing arc bracket with rich neon/gold bloom!
    auto glowArc = [&](float cx, float cy, float r, float a0Deg, float a1Deg, uint32_t id,
                       uint32_t col, float peakIntensity, double speed = 1.0, float halfW = 1.8f, float glowW = 9.5f) {
        const float f = flicker(id, speed);
        const float intensity = peakIntensity * f;
        if (intensity < 0.02f) return;
        const float outer = r + glowW + 1.0f;
        const int minX = std::max(0, int(cx - outer));
        const int maxX = std::min(Width - 1, int(cx + outer));
        const int minY = std::max(0, int(cy - outer));
        const int maxY = std::min(Height - 1, int(cy + outer));
        float span = a1Deg - a0Deg;
        if (span < 0) span += 360.0f;
        auto normDeg = [](float d) {
            while (d < 0.0f) d += 360.0f;
            while (d >= 360.0f) d -= 360.0f;
            return d;
        };
        const float start = normDeg(a0Deg);
        const uint32_t coreCol = (col == GOLD) ? GOLDHI : ICE;
        for (int y = minY; y <= maxY; ++y) {
            const float dy = float(y) + 0.5f - cy;
            for (int x = minX; x <= maxX; ++x) {
                const float dx = float(x) + 0.5f - cx;
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float dr = std::fabs(dist - r);
                if (dr >= glowW) continue;
                float ang = normDeg(std::atan2(dy, dx) * float(180.0 / PI));
                float rel = normDeg(ang - start);
                if (rel > span) continue;
                const float u = rel / std::max(1.0f, span);
                const float env = float(std::pow(std::sin(PI * double(u)), 0.5));
                const float gn = 1.0f - dr / glowW;
                addPx(x, y, col, gn * gn * 0.65f * intensity * env);
                if (dr < halfW + 0.9f) {
                    const float core = std::clamp(halfW + 0.7f - dr, 0.0f, 1.0f) * intensity * env;
                    addPx(x, y, coreCol, core * 0.85f);
                }
            }
        }
    };

    // Flickering thick glowing straight inlay segment.
    auto glowLine = [&](int x0, int y0, int x1, int y1, uint32_t id, uint32_t col, float peakIntensity, double speed = 1.0) {
        const float f = flicker(id, speed);
        const uint32_t coreCol = (col == GOLD) ? GOLDHI : ICE;
        glowSegment(float(x0), float(y0), float(x1), float(y1), 1.8f, 10.0f, coreCol, col, peakIntensity * f, true);
    };

    // Soft mystic radial aura halo (casts warm Dacian gold or cool cyan aura behind runes/nodes).
    auto auraGlow = [&](int cx, int cy, int rad, uint32_t col, float intensity) {
        if (rad <= 0 || intensity <= 0.008f) return;
        const float invR = 1.0f / float(rad);
        const int r2 = rad * rad;
        for (int dy = -rad; dy <= rad; ++dy) {
            const int py = cy + dy;
            if (py < 0 || py >= Height) continue;
            const int dy2 = dy * dy;
            for (int dx = -rad; dx <= rad; ++dx) {
                const int d2 = dx * dx + dy2;
                if (d2 >= r2) continue;
                const int px = cx + dx;
                if (px < 0 || px >= Width) continue;
                const float fall = 1.0f - std::sqrt(float(d2)) * invR;
                addPx(px, py, col, fall * fall * intensity);
            }
        }
    };

    // Crisp anti-aliased engraved socket + bright luminous jewel with strong mystic aura!
    auto node = [&](int nx, int ny, float r, uint32_t id, uint32_t col, bool diamond = false, double speed = 1.0) {
        const float lit = flicker(id, speed);
        const float outer = r + 15.0f;
        const int pad = int(std::ceil(outer));
        const uint32_t coreCol = (col == GOLD) ? GOLDHI : ICE;
        for (int dy = -pad; dy <= pad; ++dy) {
            const int py = ny + dy;
            if (py < 0 || py >= Height) continue;
            for (int dx = -pad; dx <= pad; ++dx) {
                const int px = nx + dx;
                if (px < 0 || px >= Width) continue;
                const float d = diamond
                    ? float(std::abs(dx) + std::abs(dy)) * 0.88f
                    : std::sqrt(float(dx * dx + dy * dy));
                if (d >= outer) continue;
                // Wide luminous aura
                if (d > r + 0.5f) {
                    const float g = 1.0f - (d - (r + 0.5f)) / (outer - (r + 0.5f));
                    addPx(px, py, col, g * g * (0.28f + lit * 0.42f));
                }
                // Engraved bevel socket rim
                if (d >= r - 0.3f && d <= r + 1.8f) {
                    blendPx(px, py, GROOVE, 0.86f);
                } else if (d > r + 1.8f && d <= r + 2.9f) {
                    blendPx(px, py, STEEL, 0.45f);
                } else if (d < r - 0.1f) {
                    const float core = std::clamp(1.0f - d / std::max(1.0f, r), 0.0f, 1.0f);
                    blendPx(px, py, col, 0.65f + lit * 0.35f);
                    addPx(px, py, coreCol, (0.35f + lit * 0.72f) * (0.45f + 0.55f * core));
                }
            }
        }
    };

    // Bold, glowing, smooth SDF Geto-Dacian wolf-tooth chevrons (/\/\/\) illuminated in a vivid wave!
    auto wolfTeethFrieze = [&](int x0, int x1, int yBase, int teethW, int teethH, bool pointUp,
                               uint32_t idBase, double pulseHeadX, double pulseTrail, uint32_t auraCol) {
        const float dir = pointUp ? -1.0f : 1.0f;
        const float half = float(teethW) * 0.5f;
        const float hF = float(teethH);
        int idx = 0;
        for (int x = x0; x + teethW <= x1; x += teethW, ++idx) {
            const float xl = float(x), xm = float(x) + half, xr = float(x + teethW);
            const float yb = float(yBase), yp = float(yBase) + dir * hF;

            // Subtle filled glowing triangle inside the tooth when a wave sweeps past it!
            float boost = 0.0f;
            if (animate && pulseTrail > 0.0) {
                const double dist = pulseHeadX - double(xm);
                if (dist >= 0.0 && dist <= pulseTrail) {
                    const float u = float(1.0 - dist / pulseTrail);
                    boost = u * u;
                }
            }
            const float f = flicker(idBase + uint32_t(idx), 0.9);
            if (boost > 0.05f || f > 0.45f) {
                const float fillStr = std::min(0.45f, boost * 0.38f + (f - 0.3f) * 0.08f);
                const int yMin = int(std::min(yb, yp)), yMax = int(std::max(yb, yp));
                for (int py = yMin; py <= yMax; ++py) {
                    if (py < 0 || py >= Height) continue;
                    const float frac = std::fabs(float(py) - yp) / std::max(1.0f, hF);
                    const int ix0 = int(xm - half * frac);
                    const int ix1 = int(xm + half * frac);
                    for (int px = ix0; px <= ix1; ++px) {
                        addPx(px, py, boost > 0.3f ? auraCol : GOLD, fillStr * (1.0f - frac * 0.5f));
                    }
                }
            }

            // Crisp SDF engraved backing + thick smooth illuminated chevron edges
            grooveLine(int(xl), int(yb), int(xm), int(yp), 1.4f);
            grooveLine(int(xm), int(yp), int(xr), int(yb), 1.4f);
            const float inten = 0.28f + f * 0.26f + boost * 0.78f;
            const uint32_t cCol = boost > 0.4f ? GOLDHI : GOLD;
            const uint32_t hCol = boost > 0.25f ? auraCol : GOLD;
            glowSegment(xl, yb, xm, yp, 1.35f, 5.5f + boost * 5.0f, cCol, hCol, inten, false);
            glowSegment(xm, yp, xr, yb, 1.35f, 5.5f + boost * 5.0f, cCol, hCol, inten, false);
            if (boost > 0.25f) auraGlow(int(xm), int(yp), 16, auraCol, boost * 0.38f);
        }
    };

    // Bold, smooth SDF Dacian step-meander frieze (matching the golden Playarr logo frame motif).
    auto dacianMeander = [&](int xStart, int yBase, int count, int cell, bool dirUp, uint32_t idBase) {
        const int d = dirUp ? -1 : 1;
        const int h = cell * 3;
        for (int i = 0; i < count; ++i) {
            const int x0 = xStart + i * (cell * 4);
            const float f = flicker(idBase + uint32_t(i), 0.85);
            const float inten = 0.34f + f * 0.42f;
            const uint32_t cCol = f > 0.65f ? GOLDHI : GOLD;
            const int pts[5][2] = {
                {x0, yBase},
                {x0, yBase + d * h},
                {x0 + cell * 3, yBase + d * h},
                {x0 + cell * 3, yBase + d * cell},
                {x0 + cell, yBase + d * cell},
            };
            for (int s = 0; s < 4; ++s) grooveLine(pts[s][0], pts[s][1], pts[s + 1][0], pts[s + 1][1], 1.4f);
            for (int s = 0; s < 4; ++s) {
                glowSegment(float(pts[s][0]), float(pts[s][1]), float(pts[s + 1][0]), float(pts[s + 1][1]),
                            1.25f, 4.8f, cCol, GOLD, inten, false);
            }
            auraGlow(x0 + cell, yBase + d * cell, 11, CYAN, 0.14f + f * 0.22f);
        }
    };

    // Bold, smooth Getic spiral (inspired by golden royal bracelets) with glowing comet head & aura!
    auto dacianSpiral = [&](float cx, float cy, float rMax, float turns, float phaseRad, uint32_t id, uint32_t auraCol) {
        const int segs = 44;
        const double headU = animate ? std::fmod(time * 0.30 + double(hash01(id * 23u)), 1.0) : 0.65;
        const float coreLit = flicker(id + 9u, 1.0);
        auraGlow(int(cx), int(cy), int(rMax * 1.45f), auraCol, 0.18f + coreLit * 0.24f);
        for (int i = 0; i < segs; ++i) {
            const float u0 = float(i) / float(segs);
            const float u1 = float(i + 1) / float(segs);
            const float a0 = phaseRad + u0 * turns * float(2.0 * PI);
            const float a1 = phaseRad + u1 * turns * float(2.0 * PI);
            const float r0 = (0.16f + 0.84f * u0) * rMax;
            const float r1 = (0.16f + 0.84f * u1) * rMax;
            const float x0 = cx + std::cos(a0) * r0, y0 = cy + std::sin(a0) * r0;
            const float x1 = cx + std::cos(a1) * r1, y1 = cy + std::sin(a1) * r1;
            const float um = 0.5f * (u0 + u1);
            double d = animate ? std::fabs(double(um) - headU) : 0.5;
            if (d > 0.5) d = 1.0 - d;
            const float boost = (animate && d < 0.18) ? float(std::pow(1.0 - d / 0.18, 1.6)) : 0.0f;
            const float inten = 0.22f + um * 0.30f * coreLit + boost * 0.90f;
            const uint32_t cCol = boost > 0.35f ? ICE : GOLDHI;
            const uint32_t hCol = boost > 0.2f ? auraCol : GOLD;
            glowSegment(x0, y0, x1, y1, 1.3f + boost * 0.7f, 4.5f + boost * 5.0f, cCol, hCol, inten, false);
        }
        node(int(cx), int(cy), 4.0f, id + 3u, coreLit > 0.55f ? GOLD : CYAN, true, 1.1);
    };

    // Rich, glowing, FULL-PETAL Sarmizegetusa Andesite Sun Disc (ZERO thin 8-bit lines!).
    auto sarmizegetusaSun = [&](float cx, float cy, float rIn, float rOut, int rays, uint32_t id, float auraStr) {
        const float breath = flicker(id, 0.75);
        auraGlow(int(cx), int(cy), int(rOut * 1.48f), CYAN, auraStr * (0.48f + 0.52f * breath));
        auraGlow(int(cx), int(cy), int(rIn * 1.55f), GOLD, auraStr * 0.92f * (0.45f + 0.55f * breath));

        const float sweepDeg = animate ? float(std::fmod(time * 28.0 + double(id) * 17.0, 360.0)) : 45.0f;
        const float step = 360.0f / float(rays);

        // Filled illuminated solar petals using exact radial-angular coverage!
        const int outer = int(std::ceil(rOut)) + 16;
        const int minX = std::max(0, int(cx) - outer);
        const int maxX = std::min(Width - 1, int(cx) + outer);
        const int minY = std::max(0, int(cy) - outer);
        const int maxY = std::min(Height - 1, int(cy) + outer);
        for (int y = minY; y <= maxY; ++y) {
            const float dy = float(y) + 0.5f - cy;
            for (int x = minX; x <= maxX; ++x) {
                const float dx = float(x) + 0.5f - cx;
                const float dist = std::sqrt(dx * dx + dy * dy);
                if (dist < rIn - 3.0f || dist > rOut + 12.0f) continue;
                float ang = std::atan2(dy, dx) * float(180.0 / PI);
                if (ang < 0.0f) ang += 360.0f;
                const float rayIdx = std::floor(ang / step);
                const float aMid = (rayIdx + 0.5f) * step;
                const float local = std::fabs(ang - aMid); // 0 at ray center, step/2 at edge
                const float rFrac = (dist - rIn) / std::max(1.0f, rOut - rIn); // 0 inner, 1 outer tip
                if (rFrac < 0.0f || rFrac > 1.0f) continue;
                // Triangular petal width narrows smoothly to tip
                const float halfSpan = (step * 0.36f) * (1.0f - rFrac * 0.90f);
                const float edgeAA = std::clamp((halfSpan - local) * 0.55f + 0.5f, 0.0f, 1.0f);
                if (edgeAA <= 0.0f) continue;
                float da = std::fabs(aMid - sweepDeg);
                if (da > 180.0f) da = 360.0f - da;
                const float lit = animate ? std::pow(std::clamp(1.0f - da / 78.0f, 0.0f, 1.0f), 1.35f) : 0.6f;
                const float petalGlow = (0.16f + lit * 0.72f) * (0.45f + 0.55f * (1.0f - rFrac * 0.4f)) * edgeAA;
                const uint32_t pCol = lit > 0.55f ? GOLDHI : (lit > 0.2f ? GOLD : CYAN);
                addPx(x, y, pCol, petalGlow);
                // Bright glowing inner rim near the tip of each active ray
                if (local < halfSpan * 0.45f && lit > 0.25f) {
                    addPx(x, y, ICE, lit * 0.28f * edgeAA);
                }
            }
        }
        // Thick anti-aliased carved rings + bright sweeping outer arc glow
        grooveArc(cx, cy, rIn, 0, 360, 1.8f);
        grooveArc(cx, cy, rOut, 0, 360, 1.8f);
        glowArc(cx, cy, rIn, sweepDeg - 48.0f, sweepDeg + 48.0f, id + 1, GOLD, 0.95f, 0.85, 2.2f, 11.0f);
        glowArc(cx, cy, rOut, sweepDeg - 36.0f, sweepDeg + 36.0f, id + 2, CYAN, 0.85f, 0.95, 2.0f, 10.5f);
        for (int i = 0; i < rays; ++i) {
            const float aMid = (float(i) + 0.5f) * step;
            float da = std::fabs(aMid - sweepDeg);
            if (da > 180.0f) da = 360.0f - da;
            const float lit = animate ? std::pow(std::clamp(1.0f - da / 72.0f, 0.0f, 1.0f), 1.4f) : 0.45f;
            if (lit > 0.22f) {
                const float rm = aMid * float(PI / 180.0);
                auraGlow(int(cx + std::cos(rm) * rOut), int(cy + std::sin(rm) * rOut), 18,
                         lit > 0.58f ? GOLD : CYAN, lit * 0.48f);
            }
        }
    };

    // Bold, thick, luminous pulse traveling smoothly underneath translucent cards/panels!
    struct Pt { int x, y; };
    auto pulseAlong = [&](const Pt* pts, size_t n, double speed, double phase, double trailLen,
                          uint32_t coreCol, uint32_t haloCol, float peakIntensity, uint32_t flickId) {
        if (!animate || n < 2) return;
        double cum[12]{};
        double total = 0.0;
        for (size_t i = 1; i < n; ++i) {
            total += std::hypot(double(pts[i].x - pts[i - 1].x), double(pts[i].y - pts[i - 1].y));
            cum[i] = total;
        }
        if (total < 1.0) return;
        const double loopLen = total + trailLen + 220.0;
        const double head = std::fmod(std::max(0.0, time) * speed + phase, loopLen);
        const double tail = head - trailLen;
        const float modF = 0.78f + 0.28f * flicker(flickId, 1.25);

        for (size_t i = 1; i < n; ++i) {
            const double s0 = cum[i - 1], s1 = cum[i];
            if (s1 < tail || s0 > head) continue;
            const double segLen = s1 - s0;
            if (segLen < 0.5) continue;
            const double draw0 = std::max(s0, tail);
            const double draw1 = std::min(s1, head);
            const float u0 = float((draw0 - s0) / segLen);
            const float u1 = float((draw1 - s0) / segLen);
            const float x0 = float(pts[i - 1].x) + float(pts[i].x - pts[i - 1].x) * u0;
            const float y0 = float(pts[i - 1].y) + float(pts[i].y - pts[i - 1].y) * u0;
            const float x1 = float(pts[i - 1].x) + float(pts[i].x - pts[i - 1].x) * u1;
            const float y1 = float(pts[i - 1].y) + float(pts[i].y - pts[i - 1].y) * u1;
            // Continuous per-pixel SDF pulse trail (zero beaded/segmented dots; silky comet gradient!).
            const float dx = x1 - x0, dy = y1 - y0;
            const float subLen = std::hypot(dx, dy);
            if (subLen < 0.5f) continue;
            const float invSubLen = 1.0f / subLen;
            const float glowW = 13.5f, halfW = 2.4f;
            const int pad = int(std::ceil(glowW)) + 2;
            const int minX = std::max(0, int(std::floor(std::min(x0, x1))) - pad);
            const int maxX = std::min(Width - 1, int(std::ceil(std::max(x0, x1))) + pad);
            const int minY = std::max(0, int(std::floor(std::min(y0, y1))) - pad);
            const int maxY = std::min(Height - 1, int(std::ceil(std::max(y0, y1))) + pad);
            const float dLen = float(draw1 - draw0);
            for (int py = minY; py <= maxY; ++py) {
                const float fy = float(py) + 0.5f;
                for (int px = minX; px <= maxX; ++px) {
                    const float fx = float(px) + 0.5f;
                    const float proj = ((fx - x0) * dx + (fy - y0) * dy) * invSubLen;
                    const float t = std::clamp(proj * invSubLen, 0.0f, 1.0f);
                    const float cx = x0 + dx * t, cy = y0 + dy * t;
                    const float dist = std::hypot(fx - cx, fy - cy);
                    if (dist >= glowW) continue;
                    const double pos = draw0 + double(t * dLen);
                    const float f = std::clamp(float((pos - tail) / trailLen), 0.0f, 1.0f);
                    const float inten = (f * f) * (1.0f - std::max(0.0f, (f - 0.90f) * 5.0f)) * peakIntensity * modF;
                    const float gNorm = 1.0f - dist / glowW;
                    addPx(px, py, haloCol, gNorm * gNorm * 0.62f * inten);
                    if (dist < halfW + 1.0f) {
                        addPx(px, py, coreCol, std::clamp(halfW + 0.7f - dist, 0.0f, 1.0f) * inten * 0.90f);
                    }
                }
            }
            if (head >= s0 && head <= s1) {
                auraGlow(int(x1), int(y1), 26, haloCol, 0.45f * peakIntensity * modF);
                auraGlow(int(x1), int(y1), 10, coreCol, 0.72f * peakIntensity * modF);
            }
        }
    };

    // Bold curved bracket corners cradling a content box from outside/underneath.
    auto cradleBox = [&](int x, int y, int w, int h, int rad, uint32_t idBase, bool goldCorners) {
        const uint32_t cornerCol = goldCorners ? GOLD : CYAN;
        const int ox = x - 8, oy = y - 8, ow = w + 16, oh = h + 16;
        grooveArc(float(ox + rad),      float(oy + rad),      float(rad), 180.0f, 270.0f, 1.8f);
        grooveArc(float(ox + ow - rad), float(oy + rad),      float(rad), 270.0f, 360.0f, 1.8f);
        grooveArc(float(ox + rad),      float(oy + oh - rad), float(rad),  90.0f, 180.0f, 1.8f);
        grooveArc(float(ox + ow - rad), float(oy + oh - rad), float(rad),   0.0f,  90.0f, 1.8f);
        glowArc(float(ox + rad),      float(oy + rad),      float(rad), 182.0f, 268.0f, idBase + 1, cornerCol, 0.90f, 0.9, 2.2f, 10.5f);
        glowArc(float(ox + ow - rad), float(oy + rad),      float(rad), 272.0f, 358.0f, idBase + 2, CYAN,      0.85f, 1.1, 2.2f, 10.5f);
        glowArc(float(ox + rad),      float(oy + oh - rad), float(rad),  92.0f, 178.0f, idBase + 3, CYAN,      0.85f, 1.0, 2.2f, 10.5f);
        glowArc(float(ox + ow - rad), float(oy + oh - rad), float(rad),   2.0f,  88.0f, idBase + 4, cornerCol, 0.90f, 0.85, 2.2f, 10.5f);
    };

    // Shared straight top-header sanctuary rail + narrow sidebar menu cradles.
    auto drawAppHeaderAndSidebar = [&]() {
        grooveLine(0, 146, 1920, 146, 1.8f);
        grooveLine(0, 156, 1920, 156, 1.8f);
        grooveLine(0, 28, 1920, 28, 1.6f);
        // Header straight cradle around top-right status cluster (Linked / pkgs / HDD bar)
        grooveLine(1498, 36, 1498, 134, 1.6f);
        grooveArc(1508, 36, 10, 180, 270, 1.6f);
        grooveArc(1508, 134, 10, 90, 180, 1.6f);
        grooveLine(1508, 26, 1876, 26, 1.6f);
        grooveLine(1508, 134, 1876, 134, 1.6f);
        glowLine(180, 146, 560, 146, 11, CYAN, 0.72f, 1.1);
        glowLine(660, 156, 1240, 156, 12, SKY, 0.58f, 0.85);
        glowLine(1518, 26, 1850, 26, 13, GOLD, 0.72f, 0.9);
        node(1498, 82, 5.5f, 14, GOLD, true, 0.95);
        node(338, 151, 5.5f, 15, CYAN, true, 1.2);
        node(1868, 151, 4.5f, 16, SKY, false, 1.1);

        static const Pt hdrTop[] = {{0, 146}, {1920, 146}};
        static const Pt hdrBot[] = {{1920, 156}, {0, 156}};
        const double hdrPulseX = std::fmod(std::max(0.0, time) * 220.0 + 120.0, 1920.0 + 340.0 + 220.0);
        wolfTeethFrieze(400, 1460, 146, 30, 12, true, 900, hdrPulseX, 360.0, CYAN);
        dacianMeander(1524, 134, 5, 3, false, 940);
        pulseAlong(hdrTop, 2, 220.0, 120.0, 340.0, ICE, CYAN, 0.95f, 31);
        pulseAlong(hdrBot, 2, 190.0, 880.0, 280.0, GOLDHI, GOLD, 0.82f, 32);

        // Narrow tall sidebar sanctuary rails accompanying the menu buttons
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
            glowArc(54, float(by), 18, 128, 232, 40 + uint32_t(i), i == 0 ? GOLD : CYAN, 0.82f, 1.0, 2.0f, 8.5f);
            node(36, by, 4.5f, 50 + uint32_t(i), i == 0 ? GOLD : SKY, true, 1.15);
            node(338, by, 3.8f, 60 + uint32_t(i), CYAN, false, 1.25);
        }

        // Bold glowing Sarmizegetusa Andesite Sun Disc & paired Getic spirals in lower sidebar!
        sarmizegetusaSun(187.0f, 718.0f, 32.0f, 72.0f, 10, 950, 0.24f);
        grooveArc(187, 718, 90, 18, 162, 1.8f);
        grooveArc(187, 718, 90, 198, 342, 1.8f);
        glowArc(187, 718, 90, 28, 152, 71, CYAN, 0.85f, 0.85, 2.2f, 10.0f);
        glowArc(187, 718, 90, 208, 332, 72, GOLD, 0.82f, 0.72, 2.2f, 10.0f);
        dacianSpiral(104.0f, 872.0f, 26.0f, 2.0f, 0.2f, 960, CYAN);
        dacianSpiral(270.0f, 872.0f, 26.0f, 2.0f, 3.34f, 961, GOLD);
        node(187, 718, 6.0f, 73, GOLD, true, 0.85);

        static const Pt sbL[] = {{36, 156}, {36, 938}};
        static const Pt sbR[] = {{338, 938}, {338, 156}};
        pulseAlong(sbL, 2, 145.0, 40.0, 210.0, ICE, CYAN, 0.88f, 33);
        pulseAlong(sbR, 2, 165.0, 390.0, 220.0, SKY, CYAN, 0.82f, 34);
    };

    if (layout == BgLayout::Dashboard) {
        drawAppHeaderAndSidebar();

        cradleBox(366, 228, 1492, 298, 26, 100, true);
        grooveLine(338, 377, 1920, 377, 1.8f);
        grooveLine(338, 296, 1920, 296, 1.5f);
        grooveLine(338, 458, 1920, 458, 1.5f);
        static const Pt bMid[] = {{338, 377}, {1920, 377}};
        static const Pt bTop[] = {{1920, 296}, {338, 296}};
        pulseAlong(bMid, 2, 210.0, 0.0, 340.0, ICE, CYAN, 0.92f, 111);
        pulseAlong(bTop, 2, 170.0, 460.0, 270.0, GOLDHI, GOLD, 0.78f, 112);

        grooveLine(338, 550, 356, 550, 1.8f);
        grooveLine(498, 550, 1920, 550, 1.8f);
        const double midPulseX = 498.0 + std::fmod(std::max(0.0, time) * 195.0 + 310.0, (1920.0 - 498.0) + 300.0 + 220.0);
        wolfTeethFrieze(528, 1852, 550, 30, 11, false, 140, midPulseX, 320.0, GOLD);
        static const Pt midGap[] = {{498, 550}, {1920, 550}};
        pulseAlong(midGap, 2, 195.0, 310.0, 300.0, ICE, CYAN, 0.92f, 113);

        static const int gGapX[] = {734, 1111, 1488};
        for (int i = 0; i < 3; ++i) {
            const int gx = gGapX[i];
            grooveLine(gx, 550, gx, 944, 1.8f);
            node(gx, 550, 5.5f, 160 + uint32_t(i), i == 1 ? GOLD : CYAN, true, 1.0);
            node(gx, 751, 4.5f, 170 + uint32_t(i), SKY, false, 1.15);
            node(gx, 944, 4.5f, 180 + uint32_t(i), GOLD, true, 0.9);
            const Pt vp[2] = {{gx, 550}, {gx, 944}};
            pulseAlong(vp, 2, 115.0 + i * 18.0, i * 140.0, 150.0, ICE, CYAN, 0.85f, 190 + uint32_t(i));
        }
        grooveLine(338, 751, 1920, 751, 1.6f);
        static const Pt gHoriz[] = {{1920, 751}, {338, 751}};
        pulseAlong(gHoriz, 2, 180.0, 710.0, 310.0, SKY, CYAN, 0.84f, 195);
        for (int ci = 0; ci < 4; ++ci)
            cradleBox(366 + ci * 377, 576, 360, 350, 20, 220 + uint32_t(ci * 10), ci == 0 || ci == 3);

        grooveLine(0, 944, 1920, 944, 1.8f);
        dacianMeander(1620, 962, 5, 4, false, 294);
        glowLine(360, 944, 1520, 944, 290, GOLD, 0.56f, 0.75);
        return;
    }

    if (layout == BgLayout::Grid) {
        drawAppHeaderAndSidebar();

        grooveLine(650, 196, 1882, 196, 1.5f);
        glowLine(668, 196, 1480, 196, 301, SKY, 0.55f, 0.9);

        grooveLine(338, 398, 1920, 398, 1.8f);
        grooveLine(338, 570, 1920, 570, 1.8f);
        grooveLine(338, 742, 1920, 742, 1.8f);
        grooveLine(0, 938, 1920, 938, 1.8f);
        const double gapPulseX = 1920.0 - std::fmod(std::max(0.0, time) * 185.0 + 520.0, (1920.0 - 338.0) + 300.0 + 220.0);
        wolfTeethFrieze(400, 1840, 570, 32, 10, true, 320, gapPulseX, 320.0, GOLD);
        dacianSpiral(1884.0f, 312.0f, 20.0f, 2.0f, 0.6f, 430, GOLD);
        dacianSpiral(1884.0f, 822.0f, 20.0f, 2.0f, 3.7f, 431, CYAN);
        dacianMeander(1620, 962, 5, 4, false, 432);

        static const Pt r1[] = {{338, 398}, {1920, 398}};
        static const Pt rg[] = {{1920, 570}, {338, 570}};
        static const Pt r2[] = {{338, 742}, {1920, 742}};
        pulseAlong(r1, 2, 205.0, 90.0, 340.0, ICE, CYAN, 0.92f, 340);
        pulseAlong(rg, 2, 185.0, 520.0, 310.0, GOLDHI, GOLD, 0.80f, 341);
        pulseAlong(r2, 2, 220.0, 810.0, 340.0, SKY, CYAN, 0.88f, 342);

        static const int colGaps[] = {733, 1112, 1491};
        grooveLine(1874, 156, 1874, 938, 1.6f);
        for (int i = 0; i < 3; ++i) {
            const int gx = colGaps[i];
            grooveLine(gx, 218, gx, 938, 1.8f);
            grooveArc(float(gx), 570.0f, 18.0f,   0,  90, 1.6f);
            grooveArc(float(gx), 570.0f, 18.0f, 180, 270, 1.6f);
            glowArc(float(gx), 570.0f, 18.0f,   8,  82, 350 + uint32_t(i), CYAN, 0.85f, 1.0, 2.0f, 9.0f);
            glowArc(float(gx), 570.0f, 18.0f, 188, 262, 360 + uint32_t(i), GOLD, 0.78f, 0.9, 2.0f, 9.0f);
            node(gx, 570, 5.5f, 370 + uint32_t(i), i == 1 ? GOLD : CYAN, true, 1.1);
            node(gx, 222, 4.5f, 380 + uint32_t(i), SKY, false, 1.0);
            node(gx, 938, 4.5f, 390 + uint32_t(i), GOLD, true, 0.85);
            const Pt vp[2] = {{gx, 938}, {gx, 218}};
            pulseAlong(vp, 2, 130.0 + i * 20.0, i * 190.0, 190.0, ICE, CYAN, 0.86f, 400 + uint32_t(i));
        }

        cradleBox(366, 236, 1492, 668, 24, 410, true);
        return;
    }

    if (layout == BgLayout::Settings) {
        grooveLine(0, 112, 1920, 112, 1.8f);
        grooveLine(0, 104, 1920, 104, 1.5f);
        const double sHdrPulseX = std::fmod(std::max(0.0, time) * 215.0 + 40.0, 1920.0 + 340.0 + 220.0);
        wolfTeethFrieze(480, 1450, 112, 30, 11, true, 500, sHdrPulseX, 340.0, CYAN);
        dacianMeander(1500, 102, 5, 4, true, 512);
        glowLine(110, 112, 480, 112, 515, GOLD, 0.72f, 0.85);
        glowLine(1480, 112, 1824, 112, 516, CYAN, 0.76f, 1.05);
        static const Pt sh1[] = {{0, 112}, {1920, 112}};
        pulseAlong(sh1, 2, 215.0, 40.0, 340.0, ICE, CYAN, 0.94f, 519);

        dacianSpiral(28.0f, 165.0f, 20.0f, 2.0f, 0.4f, 620, GOLD);
        dacianSpiral(1892.0f, 165.0f, 20.0f, 2.0f, 3.54f, 621, GOLD);
        dacianSpiral(28.0f, 895.0f, 20.0f, 2.0f, 1.1f, 622, CYAN);
        dacianSpiral(1892.0f, 895.0f, 20.0f, 2.0f, 4.24f, 623, CYAN);

        grooveLine(58, 120, 58, 956, 1.8f);
        grooveLine(1862, 120, 1862, 956, 1.8f);
        grooveArc(82, 144, 24, 180, 270, 1.8f);
        grooveArc(1838, 144, 24, 270, 360, 1.8f);
        grooveArc(82, 932, 24, 90, 180, 1.8f);
        grooveArc(1838, 932, 24, 0, 90, 1.8f);
        glowArc(82, 144, 24, 186, 264, 520, GOLD, 0.85f, 0.9, 2.2f, 10.0f);
        glowArc(1838, 144, 24, 276, 354, 521, GOLD, 0.85f, 0.9, 2.2f, 10.0f);
        static const Pt svL[] = {{58, 120}, {58, 956}};
        static const Pt svR[] = {{1862, 956}, {1862, 120}};
        pulseAlong(svL, 2, 150.0, 220.0, 240.0, ICE, CYAN, 0.88f, 522);
        pulseAlong(svR, 2, 165.0, 610.0, 240.0, GOLDHI, GOLD, 0.80f, 523);

        grooveLine(58, 216, 1862, 216, 1.8f);
        static const int tabGaps[] = {523, 960, 1397};
        for (int i = 0; i < 3; ++i) {
            const int tx = tabGaps[i];
            grooveLine(tx, 112, tx, 216, 1.8f);
            node(tx, 165, 5.5f, 530 + uint32_t(i), i == 1 ? GOLD : CYAN, true, 1.0);
            node(tx, 216, 4.5f, 540 + uint32_t(i), SKY, false, 1.15);
        }

        for (int r = 0; r < 6; ++r) {
            const int rowMid = 276 + r * 106;
            const int rowGap = 329 + r * 106;
            grooveLine(58, rowMid, 1862, rowMid, 1.8f);
            grooveArc(82, float(rowMid), 18, 125, 235, 1.6f);
            grooveArc(1838, float(rowMid), 18, -55, 55, 1.6f);
            glowArc(82, float(rowMid), 18, 130, 230, 550 + uint32_t(r), r % 2 ? SKY : CYAN, 0.80f, 1.0, 2.0f, 8.5f);
            glowArc(1838, float(rowMid), 18, -50, 50, 560 + uint32_t(r), r % 2 ? GOLD : CYAN, 0.78f, 0.9, 2.0f, 8.5f);
            node(58, rowMid, 4.5f, 570 + uint32_t(r), r % 3 == 0 ? GOLD : CYAN, true, 1.05);
            node(1862, rowMid, 4.5f, 580 + uint32_t(r), r % 3 == 1 ? GOLD : SKY, true, 0.95);
            if (r < 5) {
                grooveLine(96, rowGap, 1824, rowGap, 1.3f);
                glowLine(360 + r * 140, rowGap, 760 + r * 140, rowGap, 590 + uint32_t(r), r % 2 ? GOLD : CYAN, 0.56f, 0.85);
            }
            const Pt rp[2] = {{(r % 2 == 0) ? 58 : 1862, rowMid}, {(r % 2 == 0) ? 1862 : 58, rowMid}};
            pulseAlong(rp, 2, 175.0 + r * 16.0, r * 260.0, 310.0,
                       r == 3 ? GOLDHI : ICE, r == 3 ? GOLD : CYAN, r == 3 ? 0.80f : 0.88f, 600 + uint32_t(r));
        }
        grooveLine(0, 962, 1920, 962, 1.8f);
        return;
    }

    if (layout == BgLayout::GamePage) {
        const float mcx = 257.0f, mcy = 327.0f;
        sarmizegetusaSun(mcx, mcy, 222.0f, 276.0f, 12, 700, 0.22f);
        grooveArc(mcx, mcy, 248.0f, 118, 242, 2.0f);
        grooveArc(mcx, mcy, 282.0f, 108, 252, 1.8f);
        grooveArc(mcx, mcy, 248.0f, -62,  62, 2.0f);
        grooveArc(mcx, mcy, 282.0f, -72,  72, 1.8f);
        glowArc(mcx, mcy, 248.0f, 128, 232, 701, CYAN, 0.92f, 0.9, 2.4f, 11.5f);
        glowArc(mcx, mcy, 248.0f, -52,  52, 702, GOLD, 0.86f, 0.8, 2.4f, 11.5f);
        glowArc(mcx, mcy, 282.0f, 140, 220, 703, SKY,  0.74f, 1.1, 2.0f, 9.5f);
        dacianSpiral(118.0f, 822.0f, 24.0f, 2.0f, 0.2f, 706, CYAN);
        dacianSpiral(396.0f, 822.0f, 24.0f, 2.0f, 3.34f, 707, GOLD);
        node(257, 52, 5.5f, 704, GOLD, true, 0.9);
        node(257, 766, 5.5f, 705, GOLD, true, 0.85);
        cradleBox(65, 75, 385, 665, 26, 710, true);

        grooveLine(475, 232, 1920, 232, 1.8f);
        grooveLine(475, 336, 1920, 336, 1.8f);
        const double gpPulseX = 475.0 + std::fmod(std::max(0.0, time) * 200.0 + 60.0, (1920.0 - 475.0) + 310.0 + 220.0);
        wolfTeethFrieze(520, 1810, 232, 30, 11, true, 720, gpPulseX, 320.0, CYAN);
        dacianMeander(1620, 962, 5, 4, false, 726);
        static const Pt gh[] = {{475, 232}, {1920, 232}};
        static const Pt gt[] = {{1920, 336}, {475, 336}};
        pulseAlong(gh, 2, 200.0, 60.0, 310.0, ICE, CYAN, 0.92f, 730);
        pulseAlong(gt, 2, 185.0, 480.0, 280.0, GOLDHI, GOLD, 0.78f, 731);

        grooveLine(475, 60, 475, 948, 1.8f);
        grooveLine(1270, 336, 1270, 948, 1.8f);
        node(475, 232, 5.5f, 740, GOLD, true, 0.95);
        node(475, 336, 4.5f, 741, CYAN, false, 1.2);
        node(475, 615, 5.5f, 742, CYAN, true, 1.0);
        node(1270, 336, 5.5f, 743, GOLD, true, 0.9);
        node(1270, 615, 5.5f, 744, CYAN, true, 1.15);
        node(1270, 886, 4.5f, 745, GOLD, true, 0.85);
        const Pt gv1[2] = {{475, 60}, {475, 948}};
        const Pt gv2[2] = {{1270, 948}, {1270, 336}};
        pulseAlong(gv1, 2, 145.0, 120.0, 220.0, ICE, CYAN, 0.88f, 746);
        pulseAlong(gv2, 2, 155.0, 380.0, 200.0, SKY, CYAN, 0.84f, 747);

        grooveLine(0, 520, 1920, 520, 1.8f);
        grooveLine(0, 695, 1920, 695, 1.8f);
        grooveLine(0, 948, 1920, 948, 1.8f);
        static const Pt gp1[] = {{0, 520}, {1920, 520}};
        static const Pt gp2[] = {{1920, 695}, {0, 695}};
        pulseAlong(gp1, 2, 210.0, 180.0, 340.0, ICE, CYAN, 0.92f, 748);
        pulseAlong(gp2, 2, 175.0, 690.0, 300.0, GOLDHI, GOLD, 0.78f, 749);

        cradleBox(500, 365, 750, 500, 26, 750, true);
        cradleBox(1290, 365, 550, 500, 26, 760, false);
        return;
    }

    // BgLayout::Generic (Splash, Playarr-Loader, empty modals)
    grooveLine(0, 160, 1920, 160, 1.8f);
    grooveLine(0, 920, 1920, 920, 1.8f);
    grooveLine(220, 160, 220, 920, 1.8f);
    grooveLine(1700, 160, 1700, 920, 1.8f);
    sarmizegetusaSun(960.0f, 480.0f, 218.0f, 280.0f, 12, 800, 0.24f);
    grooveArc(960.0f, 480.0f, 294.0f, 128, 232, 2.0f);
    grooveArc(960.0f, 480.0f, 294.0f, -52,  52, 2.0f);
    glowArc(960.0f, 480.0f, 294.0f, 138, 222, 801, CYAN, 0.90f, 0.9, 2.4f, 11.5f);
    glowArc(960.0f, 480.0f, 294.0f, -42,  42, 802, GOLD, 0.85f, 0.85, 2.4f, 11.5f);
    dacianSpiral(340.0f, 540.0f, 36.0f, 2.2f, 0.3f, 820, CYAN);
    dacianSpiral(1580.0f, 540.0f, 36.0f, 2.2f, 3.44f, 821, GOLD);
    node(220, 160, 5.5f, 803, GOLD, true, 0.9);
    node(1700, 160, 5.5f, 804, GOLD, true, 0.9);
    node(220, 920, 5.5f, 805, CYAN, true, 1.0);
    node(1700, 920, 5.5f, 806, CYAN, true, 1.0);
    static const Pt gl1[] = {{0, 160}, {1920, 160}};
    static const Pt gl2[] = {{1920, 920}, {0, 920}};
    pulseAlong(gl1, 2, 200.0, 0.0, 320.0, ICE, CYAN, 0.90f, 810);
    pulseAlong(gl2, 2, 180.0, 420.0, 280.0, GOLDHI, GOLD, 0.80f, 811);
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
