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
void Canvas::background(double time, bool animate) {
    // Brighter, crisp steel-slate base matching the interior of the Playarr diamond emblem
    // (#102033 edges -> #1d3550 lit center, zero dark fog overlay).
    const float fcx = Width * 0.50f, fcy = Height * 0.46f;
    const float invRx = 1.0f / (Width * 0.62f), invRy = 1.0f / (Height * 0.68f);
    for (int y = 0; y < Height; ++y) {
        const float dy = (float(y) - fcy) * invRy;
        const float dy2 = dy * dy;
        auto* row = pixels.data() + size_t(y) * Width;
        for (int x = 0; x < Width; ++x) {
            const float dx = (float(x) - fcx) * invRx;
            const float d2 = std::min(1.0f, dx * dx + dy2);
            const float lit = 1.0f - d2;
            const uint32_t r = uint32_t(14 + lit * 16.0f);
            const uint32_t g = uint32_t(28 + lit * 26.0f);
            const uint32_t b = uint32_t(46 + lit * 34.0f);
            row[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
    if (!animate) time = 0.0;

    auto putAdd = [&](int px, int py, uint32_t color, unsigned alpha) {
        if (px < 0 || px >= Width || py < 0 || py >= Height || alpha == 0) return;
        auto& dst = pixels[size_t(py) * Width + px];
        dst = blend(dst, color, alpha);
    };

    // Etched 3D dark steel groove + bevel highlight (like the engraved circuits inside the logo diamond).
    auto drawGroove = [&](int x0, int y0, int x1, int y1, int thickness = 3) {
        const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        if (steps <= 0) return;
        const bool mostlyHoriz = std::abs(x1 - x0) >= std::abs(y1 - y0);
        for (int i = 0; i <= steps; ++i) {
            const int x = x0 + (x1 - x0) * i / steps;
            const int y = y0 + (y1 - y0) * i / steps;
            // Inner deep black groove
            for (int t = 0; t < thickness; ++t) {
                if (mostlyHoriz) putAdd(x, y + t, 0x050b12u, 225);
                else putAdd(x + t, y, 0x050b12u, 225);
            }
            // Subtle bevel shadow above/left + crisp lit steel edge below/right
            if (mostlyHoriz) {
                putAdd(x, y - 1, 0x09131fu, 120);
                putAdd(x, y + thickness, 0x355c82u, 115);
            } else {
                putAdd(x - 1, y, 0x09131fu, 120);
                putAdd(x + thickness, y, 0x355c82u, 115);
            }
        }
    };

    // Draw a glowing neon-blue pulse traveling smoothly along a polyline of groove segments.
    struct Pt { int x, y; };
    auto drawPulseAlong = [&](const Pt* pts, size_t n, double speed, double phase, double trailLen, uint32_t coreCol, uint32_t haloCol, unsigned peakAlpha) {
        if (n < 2) return;
        double cum[12]{};
        double total = 0.0;
        for (size_t i = 1; i < n; ++i) {
            total += std::hypot(double(pts[i].x - pts[i - 1].x), double(pts[i].y - pts[i - 1].y));
            cum[i] = total;
        }
        if (total < 1.0) return;
        const double loopLen = total + trailLen + 180.0;
        const double head = std::fmod(std::max(0.0, time) * speed + phase, loopLen);
        const double tail = head - trailLen;

        for (size_t i = 1; i < n; ++i) {
            const double s0 = cum[i - 1], s1 = cum[i];
            if (s1 < tail || s0 > head) continue;
            const int x0 = pts[i - 1].x, y0 = pts[i - 1].y;
            const int x1 = pts[i].x, y1 = pts[i].y;
            const double segLen = s1 - s0;
            if (segLen < 0.5) continue;
            const int steps = int(segLen);
            const bool mostlyHoriz = std::abs(x1 - x0) >= std::abs(y1 - y0);
            for (int k = 0; k <= steps; ++k) {
                const double pos = s0 + double(k);
                if (pos < tail || pos > head) continue;
                const float f = float((pos - tail) / trailLen); // 0=tail, 1=bright head
                // Smooth fade-out at tail & slight rolloff at tip so loops look silky
                const float intensity = (f * f) * (1.0f - std::max(0.0f, (f - 0.90f) * 5.0f));
                const unsigned aHalo = unsigned(std::clamp(intensity * peakAlpha * 0.55f, 0.0f, 255.0f));
                const unsigned aCore = unsigned(std::clamp(intensity * peakAlpha, 0.0f, 255.0f));
                const int px = x0 + (x1 - x0) * k / steps;
                const int py = y0 + (y1 - y0) * k / steps;
                if (mostlyHoriz) {
                    putAdd(px, py - 2, haloCol, aHalo / 2);
                    putAdd(px, py - 1, haloCol, aHalo);
                    putAdd(px, py,     coreCol, aCore);
                    putAdd(px, py + 1, coreCol, aCore);
                    putAdd(px, py + 2, haloCol, aHalo);
                    putAdd(px, py + 3, haloCol, aHalo / 2);
                } else {
                    putAdd(px - 2, py, haloCol, aHalo / 2);
                    putAdd(px - 1, py, haloCol, aHalo);
                    putAdd(px,     py, coreCol, aCore);
                    putAdd(px + 1, py, coreCol, aCore);
                    putAdd(px + 2, py, haloCol, aHalo);
                    putAdd(px + 3, py, haloCol, aHalo / 2);
                }
            }
        }
    };

    // Etched tech nodes / sockets at key junctions (randomly igniting with soft neon blue glow).
    auto drawNode = [&](int nx, int ny, int r, double freq, double phase, uint32_t col) {
        // Dark engraved socket ring
        for (int dy = -r - 2; dy <= r + 2; ++dy) {
            for (int dx = -r - 2; dx <= r + 2; ++dx) {
                const float d = std::sqrt(float(dx * dx + dy * dy));
                if (d >= r - 0.5f && d <= r + 1.5f) putAdd(nx + dx, ny + dy, 0x050b12u, 220);
                else if (d > r + 1.5f && d <= r + 2.5f) putAdd(nx + dx, ny + dy, 0x355c82u, 95);
            }
        }
        // Organic pseudo-random flicker/ignition using compound incommensurate sine waves
        const double wave = 0.5 + 0.5 * std::sin(time * freq + phase) * std::sin(time * (freq * 0.41) + phase * 1.73);
        const float lit = animate ? float(std::pow(std::clamp((wave - 0.52) / 0.48, 0.0, 1.0), 1.6)) : 0.45f;
        const unsigned coreA = unsigned(35 + lit * 210);
        for (int dy = -r - 6; dy <= r + 6; ++dy) {
            for (int dx = -r - 6; dx <= r + 6; ++dx) {
                const float d = std::sqrt(float(dx * dx + dy * dy));
                if (d < r - 0.5f) putAdd(nx + dx, ny + dy, col, coreA);
                else if (lit > 0.08f && d < r + 6.0f) {
                    const float g = 1.0f - (d - (r - 0.5f)) / 6.5f;
                    putAdd(nx + dx, ny + dy, col, unsigned(g * g * lit * 115.0f));
                }
            }
        }
    };

    // 1. Etched mechanical circuit paths mirroring the logo diamond's dark-grooves + glowing-cyan style.
    static const Pt p1[] = {{0, 110}, {240, 110}, {320, 190}, {690, 190}, {790, 90}, {1220, 90}, {1310, 180}, {1920, 180}};
    static const Pt p2[] = {{0, 290}, {180, 290}, {260, 370}, {260, 620}, {340, 700}, {640, 700}, {760, 820}, {1240, 820}, {1340, 720}, {1920, 720}};
    static const Pt p3[] = {{1920, 310}, {1680, 310}, {1580, 410}, {1280, 410}, {1160, 290}, {880, 290}, {760, 410}, {460, 410}, {360, 510}, {0, 510}};
    static const Pt p4[] = {{0, 860}, {290, 860}, {390, 760}, {600, 760}, {680, 680}, {960, 680}, {1080, 560}, {1520, 560}, {1620, 660}, {1920, 660}};
    static const Pt p5[] = {{0, 990}, {480, 990}, {590, 880}, {1360, 880}, {1480, 1000}, {1920, 1000}};
    static const Pt p6[] = {{420, 0}, {420, 130}, {520, 230}, {520, 470}, {410, 580}, {410, 1080}};
    static const Pt p7[] = {{1490, 0}, {1490, 210}, {1390, 310}, {1390, 590}, {1500, 700}, {1500, 1080}};
    static const Pt p8[] = {{960, 0}, {960, 160}, {1060, 260}, {1060, 490}, {940, 610}, {940, 890}, {1040, 990}, {1040, 1080}};
    static const Pt p9[] = {{160, 0}, {160, 220}, {70, 310}, {70, 730}, {160, 820}, {160, 1080}};
    static const Pt p10[] = {{1750, 0}, {1750, 240}, {1840, 330}, {1840, 790}, {1760, 870}, {1760, 1080}};

    // Diagonal framing diamond accents (echoing the rotated square emblem in the logo)
    static const Pt d1[] = {{620, 540}, {960, 200}, {1300, 540}, {960, 880}, {620, 540}};
    static const Pt d2[] = {{730, 540}, {960, 310}, {1190, 540}, {960, 770}, {730, 540}};

    auto groovePath = [&](const Pt* pts, size_t n, int th = 3) {
        for (size_t i = 1; i < n; ++i) drawGroove(pts[i - 1].x, pts[i - 1].y, pts[i].x, pts[i].y, th);
    };
    groovePath(p1, 8); groovePath(p2, 10); groovePath(p3, 10); groovePath(p4, 10); groovePath(p5, 6);
    groovePath(p6, 6, 2); groovePath(p7, 6, 2); groovePath(p8, 8, 2); groovePath(p9, 6, 2); groovePath(p10, 6, 2);
    groovePath(d1, 5, 3); groovePath(d2, 5, 2);

    // 2. Subtle ambient randomly-lit blue groove segments (static/breathing energy pockets)
    auto glowSegment = [&](int x0, int y0, int x1, int y1, double freq, double phase, uint32_t col, unsigned maxA) {
        const double w = 0.5 + 0.5 * std::sin(time * freq + phase) * std::cos(time * freq * 0.37 + phase * 1.3);
        const float lit = animate ? float(std::pow(std::clamp((w - 0.38) / 0.62, 0.0, 1.0), 1.4)) : 0.45f;
        const unsigned a = unsigned(lit * maxA);
        if (a < 4) return;
        const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        const bool h = std::abs(x1 - x0) >= std::abs(y1 - y0);
        for (int i = 0; i <= steps; ++i) {
            const float env = float(std::sin(3.14159265 * double(i) / std::max(1, steps)));
            const unsigned pa = unsigned(a * env);
            const int px = x0 + (x1 - x0) * i / std::max(1, steps);
            const int py = y0 + (y1 - y0) * i / std::max(1, steps);
            putAdd(px, py, col, pa);
            if (h) { putAdd(px, py + 1, col, pa); putAdd(px, py - 1, col, pa / 2); putAdd(px, py + 2, col, pa / 2); }
            else   { putAdd(px + 1, py, col, pa); putAdd(px - 1, py, col, pa / 2); putAdd(px + 2, py, col, pa / 2); }
        }
    };
    glowSegment(320, 190, 690, 190, 1.15, 0.2, 0x38bdf8u, 150);
    glowSegment(1280, 410, 1580, 410, 0.92, 1.9, 0x7dd3fcu, 145);
    glowSegment(760, 820, 1240, 820, 1.33, 3.1, 0x38bdf8u, 155);
    glowSegment(1080, 560, 1520, 560, 0.81, 4.4, 0xd4a857u, 115); // subtle Dacian gold spark
    glowSegment(460, 410, 760, 410, 1.24, 2.5, 0x7dd3fcu, 130);
    glowSegment(1310, 180, 1780, 180, 1.07, 5.2, 0x38bdf8u, 140);
    glowSegment(160, 510, 360, 510, 1.48, 0.9, 0x38bdf8u, 135);
    glowSegment(620, 540, 960, 200, 0.76, 1.4, 0x7dd3fcu, 115);
    glowSegment(1300, 540, 960, 880, 0.84, 3.8, 0xd4a857u, 95);

    // 3. Looping neon light-blue pulses traveling along the dark etched grooves!
    if (animate) {
        drawPulseAlong(p1, 8,  210.0, 0.0,   320.0, 0xe0f2feu, 0x38bdf8u, 225);
        drawPulseAlong(p2, 10, 185.0, 620.0, 340.0, 0xbae6fdu, 0x0ea5e9u, 215);
        drawPulseAlong(p3, 10, 225.0, 310.0, 300.0, 0xe0f2feu, 0x38bdf8u, 220);
        drawPulseAlong(p4, 10, 195.0, 980.0, 360.0, 0xbae6fdu, 0x38bdf8u, 210);
        drawPulseAlong(p5, 6,  240.0, 150.0, 280.0, 0xfef0c7u, 0xd4a857u, 165); // occasional warm gold pulse
        drawPulseAlong(p6, 6,  160.0, 240.0, 220.0, 0xe0f2feu, 0x38bdf8u, 195);
        drawPulseAlong(p7, 6,  175.0, 540.0, 240.0, 0xbae6fdu, 0x38bdf8u, 200);
        drawPulseAlong(p8, 8,  150.0, 400.0, 230.0, 0xe0f2feu, 0x38bdf8u, 185);
        drawPulseAlong(p9, 6,  140.0, 700.0, 210.0, 0x7dd3fcu, 0x0ea5e9u, 175);
        drawPulseAlong(p10, 6, 165.0, 120.0, 210.0, 0x7dd3fcu, 0x0ea5e9u, 175);
        drawPulseAlong(d1, 5,  135.0, 0.0,   260.0, 0xe0f2feu, 0x38bdf8u, 200);
        drawPulseAlong(d2, 5,  115.0, 450.0, 200.0, 0xfef0c7u, 0xd4a857u, 155);
    }

    // 4. Junction nodes that randomly ignite with electric blue (and subtle gold corners on diamond)
    drawNode(320, 190, 5, 1.5, 0.3, 0x38bdf8u);
    drawNode(690, 190, 5, 1.2, 2.1, 0x7dd3fcu);
    drawNode(1310, 180, 5, 1.7, 4.0, 0x38bdf8u);
    drawNode(260, 370, 4, 1.3, 1.1, 0x7dd3fcu);
    drawNode(340, 700, 5, 1.9, 3.3, 0x38bdf8u);
    drawNode(760, 820, 5, 1.1, 5.2, 0x38bdf8u);
    drawNode(1240, 820, 5, 1.6, 0.7, 0x7dd3fcu);
    drawNode(1280, 410, 5, 1.4, 2.8, 0x38bdf8u);
    drawNode(1580, 410, 4, 1.8, 4.5, 0x7dd3fcu);
    drawNode(1080, 560, 5, 1.25, 1.8, 0xd4a857u);
    drawNode(960, 200, 6, 1.05, 0.0, 0xd4a857u);
    drawNode(960, 880, 6, 1.15, 2.6, 0xd4a857u);
    drawNode(620, 540, 5, 1.35, 1.2, 0x38bdf8u);
    drawNode(1300, 540, 5, 1.35, 3.9, 0x38bdf8u);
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
