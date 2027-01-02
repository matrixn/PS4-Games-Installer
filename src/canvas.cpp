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
    // Crisp, slightly brighter steel-slate base matching the interior of the Playarr diamond emblem
    // (#0e1d30 edges -> #203956 lit center, ZERO dark fog overlay).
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
            const uint32_t r = uint32_t(14 + lit * 18.0f);
            const uint32_t g = uint32_t(29 + lit * 28.0f);
            const uint32_t b = uint32_t(48 + lit * 38.0f);
            row[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
    if (!animate) time = 0.0;

    constexpr uint32_t GROOVE = 0x050b12u;
    constexpr uint32_t SHADOW = 0x0a1420u;
    constexpr uint32_t STEEL  = 0x3b6791u;
    constexpr uint32_t CYAN   = 0x38bdf8u;
    constexpr uint32_t ICE    = 0xe0f2feu;
    constexpr uint32_t SKY    = 0x7dd3fcu;
    constexpr uint32_t GOLD   = 0xd4a857u;
    constexpr uint32_t GOLDHI = 0xfef0c7u;
    constexpr double   PI     = 3.14159265358979323846;

    auto put = [&](int px, int py, uint32_t color, unsigned alpha) {
        if (px < 0 || px >= Width || py < 0 || py >= Height || alpha == 0) return;
        auto& dst = pixels[size_t(py) * Width + px];
        dst = blend(dst, color, alpha);
    };

    // Deterministic pseudo-random organic flicker (smooth sanctuary shimmer + rare brief dips/surges).
    auto hash01 = [](uint32_t s) -> float {
        s ^= s >> 16; s *= 0x7feb352du; s ^= s >> 15; s *= 0x846ca68bu; s ^= s >> 16;
        return float(s & 0x00ffffffu) / float(0x01000000u);
    };
    auto flicker = [&](uint32_t id, double speed = 1.0) -> float {
        if (!animate) return 0.58f;
        const float p1 = hash01(id * 37u + 11u) * 6.28318f;
        const float p2 = hash01(id * 71u + 29u) * 6.28318f;
        const double t = time * speed;
        // Slow organic breathing carrier
        const double breath = 0.55 + 0.45 * std::sin(t * 1.15 + p1) * std::cos(t * 0.43 + p2);
        // Discrete soft random flicker stepped at ~7 Hz with smooth crossfade
        const double cellPos = t * (4.8 + hash01(id * 19u + 7u) * 3.8) + p1;
        const uint32_t cell = uint32_t(std::max(0.0, std::floor(cellPos)));
        const float frac = float(cellPos - double(cell));
        const float sm = frac * frac * (3.0f - 2.0f * frac);
        const float r0 = hash01(id * 131u + cell * 17u);
        const float r1 = hash01(id * 131u + (cell + 1u) * 17u);
        const float rnd = r0 + (r1 - r0) * sm;
        // Rare subtle mystic dip or bright spark
        float spark = 0.85f;
        if (rnd < 0.16f) spark = 0.25f + (rnd / 0.16f) * 0.45f;
        else if (rnd > 0.88f) spark = 1.0f + ((rnd - 0.88f) / 0.12f) * 0.30f;
        return std::clamp(float(breath * spark), 0.12f, 1.0f);
    };

    // Engraved 3D dark steel straight groove + subtle metallic bevel.
    auto grooveLine = [&](int x0, int y0, int x1, int y1, int th = 2) {
        const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        if (steps <= 0) return;
        const bool h = std::abs(x1 - x0) >= std::abs(y1 - y0);
        for (int i = 0; i <= steps; ++i) {
            const int x = x0 + (x1 - x0) * i / steps;
            const int y = y0 + (y1 - y0) * i / steps;
            for (int t = 0; t < th; ++t) {
                if (h) put(x, y + t, GROOVE, 220);
                else   put(x + t, y, GROOVE, 220);
            }
            if (h) {
                put(x, y - 1, SHADOW, 125);
                put(x, y + th, STEEL, 118);
            } else {
                put(x - 1, y, SHADOW, 125);
                put(x + th, y, STEEL, 118);
            }
        }
    };

    // Engraved 3D curved arc / sanctuary bracket (echoing the curved arcs inside the logo diamond).
    auto grooveArc = [&](float cx, float cy, float r, float a0Deg, float a1Deg, int th = 2) {
        const float spanRad = std::fabs(a1Deg - a0Deg) * float(PI / 180.0);
        const int steps = std::max(12, int(r * spanRad * 1.15f));
        for (int i = 0; i <= steps; ++i) {
            const float a = (a0Deg + (a1Deg - a0Deg) * (float(i) / float(steps))) * float(PI / 180.0);
            const float ca = std::cos(a), sa = std::sin(a);
            for (int t = 0; t < th; ++t) {
                const float rr = r + float(t);
                put(int(cx + ca * rr), int(cy + sa * rr), GROOVE, 215);
            }
            put(int(cx + ca * (r - 1.2f)), int(cy + sa * (r - 1.2f)), SHADOW, 110);
            put(int(cx + ca * (r + float(th) + 0.6f)), int(cy + sa * (r + float(th) + 0.6f)), STEEL, 115);
        }
    };

    // Flickering glowing segment inlaid into a groove (with soft tapered ends).
    auto glowLine = [&](int x0, int y0, int x1, int y1, uint32_t id, uint32_t col, unsigned maxA, double speed = 1.0) {
        const float f = flicker(id, speed);
        const unsigned baseA = unsigned(f * float(maxA));
        if (baseA < 6) return;
        const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        if (steps <= 0) return;
        const bool h = std::abs(x1 - x0) >= std::abs(y1 - y0);
        for (int i = 0; i <= steps; ++i) {
            const float env = float(std::sin(PI * double(i) / double(steps)));
            const unsigned a = unsigned(float(baseA) * std::pow(env, 0.65f));
            if (a < 4) continue;
            const int x = x0 + (x1 - x0) * i / steps;
            const int y = y0 + (y1 - y0) * i / steps;
            if (h) {
                put(x, y,     col, a);
                put(x, y + 1, col, a);
                put(x, y - 1, col, a / 2);
                put(x, y + 2, col, a / 2);
                put(x, y - 2, col, a / 4);
                put(x, y + 3, col, a / 4);
            } else {
                put(x, y,     col, a);
                put(x + 1, y, col, a);
                put(x - 1, y, col, a / 2);
                put(x + 2, y, col, a / 2);
                put(x - 2, y, col, a / 4);
                put(x + 3, y, col, a / 4);
            }
        }
    };

    // Flickering glowing curved arc bracket (matching the logo's curved neon accents).
    auto glowArc = [&](float cx, float cy, float r, float a0Deg, float a1Deg, uint32_t id, uint32_t col, unsigned maxA, double speed = 1.0) {
        const float f = flicker(id, speed);
        const unsigned baseA = unsigned(f * float(maxA));
        if (baseA < 6) return;
        const float spanRad = std::fabs(a1Deg - a0Deg) * float(PI / 180.0);
        const int steps = std::max(14, int(r * spanRad * 1.15f));
        for (int i = 0; i <= steps; ++i) {
            const float u = float(i) / float(steps);
            const float env = float(std::sin(PI * u));
            const unsigned a = unsigned(float(baseA) * std::pow(env, 0.7f));
            if (a < 4) continue;
            const float ang = (a0Deg + (a1Deg - a0Deg) * u) * float(PI / 180.0);
            const float ca = std::cos(ang), sa = std::sin(ang);
            put(int(cx + ca * r),          int(cy + sa * r),          col, a);
            put(int(cx + ca * (r + 1.0f)), int(cy + sa * (r + 1.0f)), col, a);
            put(int(cx + ca * (r - 1.2f)), int(cy + sa * (r - 1.2f)), col, a / 2);
            put(int(cx + ca * (r + 2.2f)), int(cy + sa * (r + 2.2f)), col, a / 2);
        }
    };

    // Engraved socket + flickering neon/gold diamond or round jewel at key intersections.
    auto node = [&](int nx, int ny, int r, uint32_t id, uint32_t col, bool diamond = false, double speed = 1.0) {
        const float lit = flicker(id, speed);
        const unsigned coreA = unsigned(45 + lit * 205);
        for (int dy = -r - 6; dy <= r + 6; ++dy) {
            for (int dx = -r - 6; dx <= r + 6; ++dx) {
                const float d = diamond
                    ? float(std::abs(dx) + std::abs(dy))
                    : std::sqrt(float(dx * dx + dy * dy));
                if (d < float(r) - 0.5f) {
                    put(nx + dx, ny + dy, lit > 0.78f ? (col == GOLD ? GOLDHI : ICE) : col, coreA);
                } else if (d <= float(r) + 1.4f) {
                    put(nx + dx, ny + dy, GROOVE, 225);
                } else if (d <= float(r) + 2.4f) {
                    put(nx + dx, ny + dy, STEEL, 100);
                } else if (d < float(r) + 6.0f && lit > 0.14f) {
                    const float g = 1.0f - (d - (float(r) + 2.0f)) / 4.2f;
                    if (g > 0.0f) put(nx + dx, ny + dy, col, unsigned(g * g * lit * 110.0f));
                }
            }
        }
    };

    // Soft mystic radial aura halo (casts warm Dacian gold or cool cyan aura behind runes/nodes).
    auto auraGlow = [&](int cx, int cy, int rad, uint32_t col, unsigned maxA) {
        if (rad <= 0 || maxA < 3) return;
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
                const unsigned a = unsigned(fall * fall * float(maxA));
                if (a) pixels[size_t(py) * Width + px] = blend(pixels[size_t(py) * Width + px], col, a);
            }
        }
    };

    // Geto-Dacian wolf-tooth chevron frieze (/\/\/\) engraved in slate and animated as pulses pass.
    auto wolfTeethFrieze = [&](int x0, int x1, int yBase, int teethW, int teethH, bool pointUp,
                               uint32_t idBase, double pulseHeadX, double pulseTrail, uint32_t auraCol) {
        const int dir = pointUp ? -1 : 1;
        const int half = teethW / 2;
        int idx = 0;
        for (int x = x0; x + teethW <= x1; x += teethW, ++idx) {
            const int xm = x + half;
            const int xr = x + teethW;
            const int yp = yBase + dir * teethH;
            // Engraved groove baseline teeth
            grooveLine(x, yBase, xm, yp, 1);
            grooveLine(xm, yp, xr, yBase, 1);
            // Proximity boost when an illuminated pulse sweeps past this chevron
            float boost = 0.0f;
            if (animate && pulseTrail > 0.0) {
                const double dist = pulseHeadX - double(xm);
                if (dist >= 0.0 && dist <= pulseTrail) {
                    const float u = float(1.0 - dist / pulseTrail);
                    boost = u * u;
                }
            }
            const float f = flicker(idBase + uint32_t(idx), 0.9);
            const unsigned ga = unsigned(std::clamp((48.0f + f * 62.0f + boost * 155.0f), 0.0f, 240.0f));
            const uint32_t lineCol = boost > 0.45f ? GOLDHI : GOLD;
            // Crisp illuminated tooth edges
            for (int i = 0; i <= half; ++i) {
                const int yy = yBase + dir * (teethH * i / std::max(1, half));
                put(x + i, yy, lineCol, ga);
                put(xr - i, yy, lineCol, ga);
                if (boost > 0.25f) {
                    put(x + i, yy - dir, auraCol, unsigned(boost * 72.0f));
                    put(xr - i, yy - dir, auraCol, unsigned(boost * 72.0f));
                }
            }
            if (boost > 0.35f) auraGlow(xm, yp, 12, auraCol, unsigned(boost * 48.0f));
        }
    };

    // Authentic Dacian step-meander frieze (matching the motif on the golden Playarr logo frame).
    auto dacianMeander = [&](int xStart, int yBase, int count, int cell, bool dirUp, uint32_t idBase) {
        const int d = dirUp ? -1 : 1;
        const int h = cell * 3;
        for (int i = 0; i < count; ++i) {
            const int x0 = xStart + i * (cell * 4);
            // Carved angular step groove
            grooveLine(x0, yBase, x0, yBase + d * h, 1);
            grooveLine(x0, yBase + d * h, x0 + cell * 3, yBase + d * h, 1);
            grooveLine(x0 + cell * 3, yBase + d * h, x0 + cell * 3, yBase + d * cell, 1);
            grooveLine(x0 + cell * 3, yBase + d * cell, x0 + cell, yBase + d * cell, 1);
            const float f = flicker(idBase + uint32_t(i), 0.8);
            const unsigned ga = unsigned(55 + f * 125);
            const uint32_t gc = f > 0.72f ? GOLDHI : GOLD;
            // Subtle gilded edge + tiny cyan spark at the inner hook
            for (int k = 0; k <= h; ++k) put(x0, yBase + d * k, gc, ga);
            for (int k = 0; k <= cell * 3; ++k) put(x0 + k, yBase + d * h, gc, ga);
            for (int k = cell; k <= h; ++k) put(x0 + cell * 3, yBase + d * k, gc, ga);
            for (int k = cell; k <= cell * 3; ++k) put(x0 + k, yBase + d * cell, gc, ga);
            if (f > 0.58f) auraGlow(x0 + cell, yBase + d * cell, 9, CYAN, unsigned((f - 0.5f) * 85.0f));
        }
    };

    // Authentic Dacian spiral (royal Sarmizegetusa bracelets & Getic helmet volutes) with flowing aura bead.
    auto dacianSpiral = [&](float cx, float cy, float rMax, float turns, float phaseRad, uint32_t id, uint32_t auraCol) {
        const int steps = std::max(48, int(rMax * turns * 2.8f));
        const double headU = animate ? std::fmod(time * 0.28 + double(hash01(id * 23u)), 1.0) : 0.65;
        for (int i = 0; i <= steps; ++i) {
            const float u = float(i) / float(steps);
            const float ang = phaseRad + u * turns * float(2.0 * PI);
            const float rr = (0.14f + 0.86f * u) * rMax;
            const int px = int(cx + std::cos(ang) * rr);
            const int py = int(cy + std::sin(ang) * rr);
            put(px, py, GROOVE, 200);
            put(px + 1, py + 1, STEEL, 95);
            // Outer half catches soft antique gold glint
            const float f = flicker(id, 0.85);
            if (u > 0.35f) put(px, py, GOLD, unsigned((u - 0.30f) * (70.0f + f * 95.0f)));
            // Sweeping illuminated mystic point along the spiral coil
            if (animate) {
                double d = std::fabs(double(u) - headU);
                if (d > 0.5) d = 1.0 - d;
                if (d < 0.14) {
                    const float p = float(1.0 - d / 0.14);
                    put(px, py, p > 0.6f ? ICE : auraCol, unsigned(p * 235.0f));
                    put(px + 1, py, auraCol, unsigned(p * 175.0f));
                    put(px, py + 1, auraCol, unsigned(p * 175.0f));
                }
            }
        }
        const float coreLit = flicker(id + 9u, 1.05);
        auraGlow(int(cx), int(cy), int(rMax * 0.95f), auraCol, unsigned(16 + coreLit * 28));
        node(int(cx), int(cy), 3, id + 3u, coreLit > 0.6f ? GOLD : CYAN, true, 1.1);
    };

    // Sarmizegetusa Regia Andesite Sun Disc / Solar Rosette with rotating mystic aura sweep.
    auto sarmizegetusaSun = [&](float cx, float cy, float rIn, float rOut, int rays, uint32_t id, unsigned auraStrength) {
        grooveArc(cx, cy, rIn, 0, 360, 2);
        grooveArc(cx, cy, rOut, 0, 360, 2);
        const float breath = flicker(id, 0.72);
        auraGlow(int(cx), int(cy), int(rOut * 1.25f), CYAN, unsigned(auraStrength * (0.45f + 0.55f * breath)));
        auraGlow(int(cx), int(cy), int(rIn * 1.45f), GOLD, unsigned((auraStrength * 0.7f) * (0.35f + 0.65f * breath)));
        const float sweepDeg = animate ? float(std::fmod(time * 22.0 + double(id) * 17.0, 360.0)) : 45.0f;
        for (int i = 0; i < rays; ++i) {
            const float step = 360.0f / float(rays);
            const float aMid = (float(i) + 0.5f) * step;
            const float aL = float(i) * step + step * 0.14f;
            const float aR = float(i + 1) * step - step * 0.14f;
            const float rm = aMid * float(PI / 180.0);
            const float rl = aL * float(PI / 180.0);
            const float rr = aR * float(PI / 180.0);
            const int xl = int(cx + std::cos(rl) * rIn), yl = int(cy + std::sin(rl) * rIn);
            const int xm = int(cx + std::cos(rm) * rOut), ym = int(cy + std::sin(rm) * rOut);
            const int xr = int(cx + std::cos(rr) * rIn), yr = int(cy + std::sin(rr) * rIn);
            grooveLine(xl, yl, xm, ym, 1);
            grooveLine(xr, yr, xm, ym, 1);
            // Distance from sweeping mystic pulse lights each solar ray sequentially
            float da = std::fabs(aMid - sweepDeg);
            if (da > 180.0f) da = 360.0f - da;
            const float lit = animate ? std::pow(std::clamp(1.0f - da / 65.0f, 0.0f, 1.0f), 1.7f) : 0.4f;
            const unsigned ga = unsigned(55 + lit * 185);
            const uint32_t col = lit > 0.55f ? GOLDHI : GOLD;
            const int segSteps = std::max(8, int(rOut - rIn));
            for (int k = 0; k <= segSteps; ++k) {
                const float u = float(k) / float(segSteps);
                put(xl + int((xm - xl) * u), yl + int((ym - yl) * u), col, ga);
                put(xr + int((xm - xr) * u), yr + int((ym - yr) * u), col, ga);
            }
            if (lit > 0.25f) auraGlow(xm, ym, 10, lit > 0.65f ? GOLD : CYAN, unsigned(lit * 78.0f));
        }
    };

    // Flowing neon/gold pulse traveling smoothly under panels along straight/curved polylines.
    struct Pt { int x, y; };
    auto pulseAlong = [&](const Pt* pts, size_t n, double speed, double phase, double trailLen,
                          uint32_t coreCol, uint32_t haloCol, unsigned peakA, uint32_t flickId) {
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
        const float modF = 0.68f + 0.32f * flicker(flickId, 1.35);

        for (size_t i = 1; i < n; ++i) {
            const double s0 = cum[i - 1], s1 = cum[i];
            if (s1 < tail || s0 > head) continue;
            const int x0 = pts[i - 1].x, y0 = pts[i - 1].y;
            const int x1 = pts[i].x, y1 = pts[i].y;
            const double segLen = s1 - s0;
            if (segLen < 0.5) continue;
            const int steps = int(segLen);
            const bool h = std::abs(x1 - x0) >= std::abs(y1 - y0);
            for (int k = 0; k <= steps; ++k) {
                const double pos = s0 + double(k);
                if (pos < tail || pos > head) continue;
                const float f = float((pos - tail) / trailLen);
                const float intensity = (f * f) * (1.0f - std::max(0.0f, (f - 0.88f) * 5.0f)) * modF;
                const unsigned aH = unsigned(std::clamp(intensity * peakA * 0.52f, 0.0f, 255.0f));
                const unsigned aC = unsigned(std::clamp(intensity * peakA, 0.0f, 255.0f));
                const int px = x0 + (x1 - x0) * k / steps;
                const int py = y0 + (y1 - y0) * k / steps;
                if (h) {
                    put(px, py - 2, haloCol, aH / 2);
                    put(px, py - 1, haloCol, aH);
                    put(px, py,     coreCol, aC);
                    put(px, py + 1, coreCol, aC);
                    put(px, py + 2, haloCol, aH);
                    put(px, py + 3, haloCol, aH / 2);
                } else {
                    put(px - 2, py, haloCol, aH / 2);
                    put(px - 1, py, haloCol, aH);
                    put(px,     py, coreCol, aC);
                    put(px + 1, py, coreCol, aC);
                    put(px + 2, py, haloCol, aH);
                    put(px + 3, py, haloCol, aH / 2);
                }
            }
        }
    };

    // Sculpted curved bracket corners cradling a content box from outside/underneath.
    auto cradleBox = [&](int x, int y, int w, int h, int rad, uint32_t idBase, bool goldCorners) {
        const uint32_t cornerCol = goldCorners ? GOLD : CYAN;
        const int ox = x - 8, oy = y - 8, ow = w + 16, oh = h + 16;
        grooveArc(float(ox + rad),      float(oy + rad),      float(rad), 180.0f, 270.0f, 2);
        grooveArc(float(ox + ow - rad), float(oy + rad),      float(rad), 270.0f, 360.0f, 2);
        grooveArc(float(ox + rad),      float(oy + oh - rad), float(rad),  90.0f, 180.0f, 2);
        grooveArc(float(ox + ow - rad), float(oy + oh - rad), float(rad),   0.0f,  90.0f, 2);
        glowArc(float(ox + rad),      float(oy + rad),      float(rad), 185.0f, 265.0f, idBase + 1, cornerCol, 155, 0.9);
        glowArc(float(ox + ow - rad), float(oy + rad),      float(rad), 275.0f, 355.0f, idBase + 2, CYAN,      145, 1.1);
        glowArc(float(ox + rad),      float(oy + oh - rad), float(rad),  95.0f, 175.0f, idBase + 3, CYAN,      145, 1.0);
        glowArc(float(ox + ow - rad), float(oy + oh - rad), float(rad),   5.0f,  85.0f, idBase + 4, cornerCol, 155, 0.85);
    };

    // Shared straight top-header sanctuary rail for Dashboard & Grid (accompanies header cleanly).
    auto drawAppHeaderAndSidebar = [&]() {
        // Straight engraved header rails aligned directly with the header seam (y=151)
        grooveLine(0, 146, 1920, 146, 2);
        grooveLine(0, 156, 1920, 156, 2);
        grooveLine(0, 28, 1920, 28, 2);
        // Header straight cradle around top-right status cluster (Linked / pkgs / HDD bar)
        grooveLine(1498, 36, 1498, 134, 2);
        grooveArc(1498, 36, 10, 180, 270, 2);
        grooveArc(1498, 134, 10, 90, 180, 2);
        grooveLine(1498, 26, 1876, 26, 2);
        grooveLine(1498, 134, 1876, 134, 2);
        glowLine(180, 146, 560, 146, 11, CYAN, 165, 1.1);
        glowLine(660, 156, 1240, 156, 12, SKY, 125, 0.85);
        glowLine(1510, 26, 1850, 26, 13, GOLD, 130, 0.9);
        node(1498, 82, 5, 14, GOLD, true, 0.95);
        node(338, 151, 5, 15, CYAN, true, 1.2);
        node(1868, 151, 4, 16, SKY, false, 1.1);

        // Straight flowing header pulses + wolf-tooth chevron frieze activated by the passing light!
        static const Pt hdrTop[] = {{0, 146}, {1920, 146}};
        static const Pt hdrBot[] = {{1920, 156}, {0, 156}};
        const double hdrPulseX = std::fmod(std::max(0.0, time) * 220.0 + 120.0, 1920.0 + 320.0 + 220.0);
        wolfTeethFrieze(400, 1460, 146, 26, 9, true, 900, hdrPulseX, 340.0, CYAN);
        dacianMeander(1524, 134, 5, 3, false, 940);
        pulseAlong(hdrTop, 2, 220.0, 120.0, 320.0, ICE, CYAN, 205, 31);
        pulseAlong(hdrBot, 2, 190.0, 880.0, 260.0, GOLDHI, GOLD, 145, 32);

        // Narrow tall sidebar sanctuary rails accompanying the menu buttons (x=56..318)
        grooveLine(36, 156, 36, 938, 2);
        grooveLine(338, 156, 338, 938, 2);
        grooveLine(36, 938, 338, 938, 2);
        static const int btnY[] = {196, 253, 310, 367, 424};
        for (int i = 0; i < 5; ++i) {
            const int by = btnY[i];
            // Delicate left/right button cradles flanking each sidebar button
            grooveArc(54, float(by), 18, 122, 238, 2);
            grooveArc(320, float(by), 18, -58, 58, 2);
            grooveLine(36, by, 52, by, 2);
            grooveLine(322, by, 338, by, 2);
            glowArc(54, float(by), 18, 128, 232, 40 + uint32_t(i), i == 0 ? GOLD : CYAN, 150, 1.0);
            node(36, by, 4, 50 + uint32_t(i), i == 0 ? GOLD : SKY, true, 1.15);
            node(338, by, 3, 60 + uint32_t(i), CYAN, false, 1.25);
        }
        // Sarmizegetusa Andesite Sun Disc & paired Getic spirals in the empty lower sidebar!
        sarmizegetusaSun(187.0f, 718.0f, 32.0f, 66.0f, 10, 950, 34);
        grooveArc(187, 718, 84, 20, 160, 2);
        grooveArc(187, 718, 84, 200, 340, 2);
        glowArc(187, 718, 84, 30, 150, 71, CYAN, 135, 0.85);
        glowArc(187, 718, 84, 210, 330, 72, GOLD, 120, 0.72);
        dacianSpiral(108.0f, 868.0f, 24.0f, 2.0f, 0.2f, 960, CYAN);
        dacianSpiral(266.0f, 868.0f, 24.0f, 2.0f, 3.34f, 961, GOLD);
        node(187, 718, 5, 73, GOLD, true, 0.85);

        static const Pt sbL[] = {{36, 156}, {36, 938}};
        static const Pt sbR[] = {{338, 938}, {338, 156}};
        pulseAlong(sbL, 2, 145.0, 40.0, 180.0, ICE, CYAN, 185, 33);
        pulseAlong(sbR, 2, 165.0, 390.0, 190.0, SKY, CYAN, 170, 34);
    };

    if (layout == BgLayout::Dashboard) {
        drawAppHeaderAndSidebar();

        // Featured banner cradle (366, 228, 1492, 298) + horizontal pulse flowing UNDERNEATH it
        cradleBox(366, 228, 1492, 298, 26, 100, true);
        grooveLine(338, 377, 1920, 377, 2);
        grooveLine(338, 296, 1920, 296, 2);
        grooveLine(338, 458, 1920, 458, 2);
        static const Pt bMid[] = {{338, 377}, {1920, 377}};
        static const Pt bTop[] = {{1920, 296}, {338, 296}};
        pulseAlong(bMid, 2, 210.0, 0.0, 300.0, ICE, CYAN, 200, 111);
        pulseAlong(bTop, 2, 170.0, 460.0, 240.0, GOLDHI, GOLD, 145, 112);

        // Connector rail in the gap between Featured banner and 4 Top Genres cards (y=550),
        // cleanly parting around the "TOP GENRES" label (x=358..496), with animated wolf-tooth frieze.
        grooveLine(338, 550, 356, 550, 2);
        grooveLine(498, 550, 1920, 550, 2);
        const double midPulseX = 498.0 + std::fmod(std::max(0.0, time) * 195.0 + 310.0, (1920.0 - 498.0) + 280.0 + 220.0);
        wolfTeethFrieze(528, 1852, 550, 28, 8, false, 140, midPulseX, 300.0, GOLD);
        static const Pt midGap[] = {{498, 550}, {1920, 550}};
        pulseAlong(midGap, 2, 195.0, 310.0, 280.0, ICE, CYAN, 195, 113);

        // 4 Top Genres cards: exact vertical channels in gaps + horizontal flow underneath
        static const int gGapX[] = {734, 1111, 1488};
        for (int i = 0; i < 3; ++i) {
            const int gx = gGapX[i];
            grooveLine(gx, 550, gx, 944, 2);
            node(gx, 550, 5, 160 + uint32_t(i), i == 1 ? GOLD : CYAN, true, 1.0);
            node(gx, 751, 4, 170 + uint32_t(i), SKY, false, 1.15);
            node(gx, 944, 4, 180 + uint32_t(i), GOLD, true, 0.9);
            const Pt vp[2] = {{gx, 550}, {gx, 944}};
            pulseAlong(vp, 2, 115.0 + i * 18.0, i * 140.0, 130.0, ICE, CYAN, 175, 190 + uint32_t(i));
        }
        grooveLine(338, 751, 1920, 751, 2);
        static const Pt gHoriz[] = {{1920, 751}, {338, 751}};
        pulseAlong(gHoriz, 2, 180.0, 710.0, 280.0, SKY, CYAN, 170, 195);
        for (int ci = 0; ci < 4; ++ci)
            cradleBox(366 + ci * 377, 576, 360, 350, 20, 220 + uint32_t(ci * 10), ci == 0 || ci == 3);

        // Footer straight guide rail + subtle Dacian meander corner accents
        grooveLine(0, 944, 1920, 944, 2);
        dacianMeander(1620, 962, 5, 4, false, 294);
        glowLine(360, 944, 1520, 944, 290, GOLD, 95, 0.75);
        return;
    }

    if (layout == BgLayout::Grid) {
        drawAppHeaderAndSidebar();

        // Filter bar guide line flanking Installed/Available controls
        grooveLine(650, 196, 1882, 196, 2);
        glowLine(668, 196, 1480, 196, 301, SKY, 110, 0.9);

        // Horizontal etched tracks flowing UNDER Row 1 (y=398), exact gap (y=570), and UNDER Row 2 (y=742)
        grooveLine(338, 398, 1920, 398, 2);
        grooveLine(338, 570, 1920, 570, 2);
        grooveLine(338, 742, 1920, 742, 2);
        grooveLine(0, 938, 1920, 938, 2);
        const double gapPulseX = 1920.0 - std::fmod(std::max(0.0, time) * 185.0 + 520.0, (1920.0 - 338.0) + 290.0 + 220.0);
        wolfTeethFrieze(400, 1840, 570, 30, 7, true, 320, gapPulseX, 290.0, GOLD);
        dacianSpiral(1884.0f, 312.0f, 18.0f, 2.0f, 0.6f, 430, GOLD);
        dacianSpiral(1884.0f, 822.0f, 18.0f, 2.0f, 3.7f, 431, CYAN);
        dacianMeander(1620, 962, 5, 4, false, 432);

        static const Pt r1[] = {{338, 398}, {1920, 398}};
        static const Pt rg[] = {{1920, 570}, {338, 570}};
        static const Pt r2[] = {{338, 742}, {1920, 742}};
        pulseAlong(r1, 2, 205.0, 90.0, 320.0, ICE, CYAN, 205, 340);
        pulseAlong(rg, 2, 185.0, 520.0, 290.0, GOLDHI, GOLD, 155, 341);
        pulseAlong(r2, 2, 220.0, 810.0, 320.0, SKY, CYAN, 195, 342);

        // Vertical etched channels cleanly inside the 3 exact gaps between the 4 card columns
        static const int colGaps[] = {733, 1112, 1491};
        grooveLine(1874, 156, 1874, 938, 2);
        for (int i = 0; i < 3; ++i) {
            const int gx = colGaps[i];
            grooveLine(gx, 218, gx, 938, 2);
            // Curved Sarmizegetusa socket cross-brackets at the intersections between the 4 cards!
            grooveArc(float(gx), 570.0f, 16.0f,   0,  90, 2);
            grooveArc(float(gx), 570.0f, 16.0f, 180, 270, 2);
            glowArc(float(gx), 570.0f, 16.0f,  10,  80, 350 + uint32_t(i), CYAN, 145, 1.0);
            glowArc(float(gx), 570.0f, 16.0f, 190, 260, 360 + uint32_t(i), GOLD, 120, 0.9);
            node(gx, 570, 5, 370 + uint32_t(i), i == 1 ? GOLD : CYAN, true, 1.1);
            node(gx, 222, 4, 380 + uint32_t(i), SKY, false, 1.0);
            node(gx, 938, 4, 390 + uint32_t(i), GOLD, true, 0.85);
            const Pt vp[2] = {{gx, 938}, {gx, 218}};
            pulseAlong(vp, 2, 130.0 + i * 20.0, i * 190.0, 170.0, ICE, CYAN, 180, 400 + uint32_t(i));
        }

        // Subtle outer corner brackets cradling the whole 4x2 grid frame
        cradleBox(366, 236, 1492, 668, 24, 410, true);
        return;
    }

    if (layout == BgLayout::Settings) {
        // Straight full-width header rail framing Settings title & Auto-saved badge
        grooveLine(0, 112, 1920, 112, 2);
        grooveLine(0, 104, 1920, 104, 2);
        const double sHdrPulseX = std::fmod(std::max(0.0, time) * 215.0 + 40.0, 1920.0 + 320.0 + 220.0);
        wolfTeethFrieze(480, 1450, 112, 26, 8, true, 500, sHdrPulseX, 320.0, CYAN);
        dacianMeander(1500, 102, 5, 4, true, 512);
        glowLine(110, 112, 480, 112, 515, GOLD, 145, 0.85);
        glowLine(1480, 112, 1824, 112, 516, CYAN, 155, 1.05);
        static const Pt sh1[] = {{0, 112}, {1920, 112}};
        pulseAlong(sh1, 2, 215.0, 40.0, 320.0, ICE, CYAN, 200, 519);
        // Subtle Getic spirals flanking the Settings workspace top corners
        dacianSpiral(28.0f, 165.0f, 18.0f, 2.0f, 0.4f, 620, GOLD);
        dacianSpiral(1892.0f, 165.0f, 18.0f, 2.0f, 3.54f, 621, GOLD);
        dacianSpiral(28.0f, 895.0f, 18.0f, 2.0f, 1.1f, 622, CYAN);
        dacianSpiral(1892.0f, 895.0f, 18.0f, 2.0f, 4.24f, 623, CYAN);

        // Tall vertical sanctuary brackets embracing the full-screen workspace (no sidebar)
        grooveLine(58, 120, 58, 956, 2);
        grooveLine(1862, 120, 1862, 956, 2);
        grooveArc(82, 144, 24, 180, 270, 2);
        grooveArc(1838, 144, 24, 270, 360, 2);
        grooveArc(82, 932, 24, 90, 180, 2);
        grooveArc(1838, 932, 24, 0, 90, 2);
        glowArc(82, 144, 24, 188, 262, 520, GOLD, 145, 0.9);
        glowArc(1838, 144, 24, 278, 352, 521, GOLD, 145, 0.9);
        static const Pt svL[] = {{58, 120}, {58, 956}};
        static const Pt svR[] = {{1862, 956}, {1862, 120}};
        pulseAlong(svL, 2, 150.0, 220.0, 220.0, ICE, CYAN, 185, 522);
        pulseAlong(svR, 2, 165.0, 610.0, 220.0, GOLDHI, GOLD, 145, 523);

        // Tab-row connectors cleanly inside exact gaps between the 4 horizontal tabs
        grooveLine(58, 216, 1862, 216, 2);
        static const int tabGaps[] = {523, 960, 1397};
        for (int i = 0; i < 3; ++i) {
            const int tx = tabGaps[i];
            grooveLine(tx, 112, tx, 216, 2);
            node(tx, 165, 5, 530 + uint32_t(i), i == 1 ? GOLD : CYAN, true, 1.0);
            node(tx, 216, 4, 540 + uint32_t(i), SKY, false, 1.15);
        }

        // Horizontal etched channels flowing UNDER every setting row & in the row gaps!
        for (int r = 0; r < 6; ++r) {
            const int rowMid = 276 + r * 106;
            const int rowGap = 329 + r * 106;
            grooveLine(58, rowMid, 1862, rowMid, 2);
            grooveArc(82, float(rowMid), 18, 125, 235, 2);
            grooveArc(1838, float(rowMid), 18, -55, 55, 2);
            glowArc(82, float(rowMid), 18, 132, 228, 550 + uint32_t(r), r % 2 ? SKY : CYAN, 145, 1.0);
            glowArc(1838, float(rowMid), 18, -48, 48, 560 + uint32_t(r), r % 2 ? GOLD : CYAN, 135, 0.9);
            node(58, rowMid, 4, 570 + uint32_t(r), r % 3 == 0 ? GOLD : CYAN, true, 1.05);
            node(1862, rowMid, 4, 580 + uint32_t(r), r % 3 == 1 ? GOLD : SKY, true, 0.95);
            if (r < 5) {
                grooveLine(96, rowGap, 1824, rowGap, 1);
                glowLine(360 + r * 140, rowGap, 760 + r * 140, rowGap, 590 + uint32_t(r), r % 2 ? GOLD : CYAN, 100, 0.85);
            }
            const Pt rp[2] = {{(r % 2 == 0) ? 58 : 1862, rowMid}, {(r % 2 == 0) ? 1862 : 58, rowMid}};
            pulseAlong(rp, 2, 175.0 + r * 16.0, r * 260.0, 290.0,
                       r == 3 ? GOLDHI : ICE, r == 3 ? GOLD : CYAN, r == 3 ? 150 : 185, 600 + uint32_t(r));
        }
        grooveLine(0, 962, 1920, 962, 2);
        return;
    }

    if (layout == BgLayout::GamePage) {
        // Sanctuary curved medallion + Sarmizegetusa solar rays cradling the left cover poster (257, 327)!
        const float mcx = 257.0f, mcy = 327.0f;
        sarmizegetusaSun(mcx, mcy, 224.0f, 266.0f, 12, 700, 26);
        grooveArc(mcx, mcy, 248.0f, 118, 242, 3);
        grooveArc(mcx, mcy, 276.0f, 108, 252, 2);
        grooveArc(mcx, mcy, 248.0f, -62,  62, 3);
        grooveArc(mcx, mcy, 276.0f, -72,  72, 2);
        glowArc(mcx, mcy, 248.0f, 130, 230, 701, CYAN, 175, 0.9);
        glowArc(mcx, mcy, 248.0f, -50,  50, 702, GOLD, 150, 0.8);
        glowArc(mcx, mcy, 276.0f, 145, 215, 703, SKY,  130, 1.1);
        dacianSpiral(118.0f, 822.0f, 22.0f, 2.0f, 0.2f, 706, CYAN);
        dacianSpiral(396.0f, 822.0f, 22.0f, 2.0f, 3.34f, 707, GOLD);
        node(257, 52, 5, 704, GOLD, true, 0.9);
        node(257, 766, 5, 705, GOLD, true, 0.85);
        cradleBox(65, 75, 385, 665, 26, 710, true);

        // Straight header & tab rail aligning directly with GamePage title & tabs (y=232, y=336)
        grooveLine(475, 232, 1920, 232, 2);
        grooveLine(475, 336, 1920, 336, 2);
        const double gpPulseX = 475.0 + std::fmod(std::max(0.0, time) * 200.0 + 60.0, (1920.0 - 475.0) + 290.0 + 220.0);
        wolfTeethFrieze(520, 1810, 232, 28, 8, true, 720, gpPulseX, 300.0, CYAN);
        dacianMeander(1620, 962, 5, 4, false, 726);
        static const Pt gh[] = {{475, 232}, {1920, 232}};
        static const Pt gt[] = {{1920, 336}, {475, 336}};
        pulseAlong(gh, 2, 200.0, 60.0, 290.0, ICE, CYAN, 195, 730);
        pulseAlong(gt, 2, 185.0, 480.0, 260.0, GOLDHI, GOLD, 150, 731);

        // Vertical sanctuary spines sitting cleanly in the exact gaps between Cover | Synopsis | Selected Package
        grooveLine(475, 60, 475, 948, 2);
        grooveLine(1270, 336, 1270, 948, 2);
        node(475, 232, 5, 740, GOLD, true, 0.95);
        node(475, 336, 4, 741, CYAN, false, 1.2);
        node(475, 615, 5, 742, CYAN, true, 1.0);
        node(1270, 336, 5, 743, GOLD, true, 0.9);
        node(1270, 615, 5, 744, CYAN, true, 1.15);
        node(1270, 886, 4, 745, GOLD, true, 0.85);
        const Pt gv1[2] = {{475, 60}, {475, 948}};
        const Pt gv2[2] = {{1270, 948}, {1270, 336}};
        pulseAlong(gv1, 2, 145.0, 120.0, 200.0, ICE, CYAN, 185, 746);
        pulseAlong(gv2, 2, 155.0, 380.0, 180.0, SKY, CYAN, 175, 747);

        // Horizontal rails flowing UNDER the Synopsis & Selected Package panels
        grooveLine(0, 520, 1920, 520, 2);
        grooveLine(0, 695, 1920, 695, 2);
        grooveLine(0, 948, 1920, 948, 2);
        static const Pt gp1[] = {{0, 520}, {1920, 520}};
        static const Pt gp2[] = {{1920, 695}, {0, 695}};
        pulseAlong(gp1, 2, 210.0, 180.0, 320.0, ICE, CYAN, 200, 748);
        pulseAlong(gp2, 2, 175.0, 690.0, 280.0, GOLDHI, GOLD, 145, 749);

        cradleBox(500, 365, 750, 500, 26, 750, true);
        cradleBox(1290, 365, 550, 500, 26, 760, false);
        return;
    }

    // BgLayout::Generic (Splash, Playarr-Loader, empty modals)
    grooveLine(0, 160, 1920, 160, 2);
    grooveLine(0, 920, 1920, 920, 2);
    grooveLine(220, 160, 220, 920, 2);
    grooveLine(1700, 160, 1700, 920, 2);
    sarmizegetusaSun(960.0f, 480.0f, 218.0f, 268.0f, 12, 800, 28);
    grooveArc(960.0f, 480.0f, 286.0f, 128, 232, 3);
    grooveArc(960.0f, 480.0f, 286.0f, -52,  52, 3);
    glowArc(960.0f, 480.0f, 286.0f, 140, 220, 801, CYAN, 165, 0.9);
    glowArc(960.0f, 480.0f, 286.0f, -40,  40, 802, GOLD, 145, 0.85);
    dacianSpiral(340.0f, 540.0f, 34.0f, 2.2f, 0.3f, 820, CYAN);
    dacianSpiral(1580.0f, 540.0f, 34.0f, 2.2f, 3.44f, 821, GOLD);
    node(220, 160, 5, 803, GOLD, true, 0.9);
    node(1700, 160, 5, 804, GOLD, true, 0.9);
    node(220, 920, 5, 805, CYAN, true, 1.0);
    node(1700, 920, 5, 806, CYAN, true, 1.0);
    static const Pt gl1[] = {{0, 160}, {1920, 160}};
    static const Pt gl2[] = {{1920, 920}, {0, 920}};
    pulseAlong(gl1, 2, 200.0, 0.0, 300.0, ICE, CYAN, 190, 810);
    pulseAlong(gl2, 2, 180.0, 420.0, 260.0, GOLDHI, GOLD, 145, 811);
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
