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
    // Deep obsidian-slate gradient extracted from the Playarr Sarmizegetusa Draco logo.
    for (int y = 0; y < Height; ++y) {
        const double f = double(y) / Height;
        const uint32_t r = uint32_t(6 + 6 * f);
        const uint32_t g = uint32_t(12 + 12 * f - 4 * f * f);
        const uint32_t b = uint32_t(20 + 18 * f - 6 * f * f);
        std::fill(pixels.begin() + size_t(y) * Width, pixels.begin() + size_t(y + 1) * Width, (r << 16) | (g << 8) | b | 0xff000000u);
    }
    if (!animate) time = 0;

    // Subtle Sarmizegetusa solar sanctuary concentric rings & electric circuit pulses.
    const float cx = Width * 0.56f;
    const float cy = Height * 0.46f;
    auto putGlow = [&](int px, int py, uint32_t color, unsigned alpha) {
        if (px < 0 || px >= Width || py < 0 || py >= Height || alpha == 0) return;
        auto& dst = pixels[size_t(py) * Width + px];
        dst = blend(dst, color, alpha);
    };

    // Faint concentric sanctuary rings with animated electric cyan & Dacian gold pulses traveling along them.
    static constexpr float kRadii[] = {240.0f, 360.0f, 495.0f, 640.0f, 800.0f};
    constexpr double kTwoPi = 6.283185307179586;
    for (size_t ri = 0; ri < 5; ++ri) {
        const float radius = kRadii[ri];
        const int steps = int(radius * 4.5f);
        const double speed = (ri % 2 == 0 ? 0.19 : -0.14) * (1.0 + ri * 0.08);
        const double pulseA = std::fmod(time * speed + ri * 1.37 + 100.0, kTwoPi);
        const double pulseB = std::fmod(time * (-speed * 0.85) + ri * 2.41 + 100.0, kTwoPi);
        const uint32_t pCol = (ri % 2 == 0) ? 0x38bdf8u : 0xd4a857u;
        for (int s = 0; s < steps; ++s) {
            const double ang = (double(s) / steps) * kTwoPi;
            // Subtle segmented gaps matching the sanctuary stone arcs.
            const bool gap = (ri == 1 || ri == 3) && (std::sin(ang * 12.0) < -0.68);
            if (gap) continue;
            const int px = int(cx + std::cos(ang) * radius);
            const int py = int(cy + std::sin(ang) * radius);
            if (px < 0 || px >= Width || py < 0 || py >= Height) continue;
            putGlow(px, py, 0x22364eu, 26);
            if (animate) {
                auto arcDist = [&](double target) {
                    double d = std::fabs(ang - target);
                    if (d > kTwoPi * 0.5) d = kTwoPi - d;
                    return d;
                };
                const double da = arcDist(pulseA);
                const double db = arcDist(pulseB);
                if (da < 0.28) {
                    const float k = float(1.0 - da / 0.28);
                    const unsigned a = unsigned(k * k * 92.0f);
                    putGlow(px, py, pCol, a);
                    if (k > 0.55f) {
                        putGlow(px + 1, py, pCol, a / 2);
                        putGlow(px, py + 1, pCol, a / 2);
                    }
                }
                if (db < 0.22) {
                    const float k = float(1.0 - db / 0.22);
                    const unsigned a = unsigned(k * k * 64.0f);
                    putGlow(px, py, (ri % 2 == 0) ? 0xd4a857u : 0x38bdf8u, a);
                }
            }
        }
    }

    // Horizontal subtle electric pulse rails across the slate canvas.
    static constexpr int kRails[] = {152, 340, 560, 790, 964};
    for (size_t i = 0; i < 5; ++i) {
        const int y = kRails[i];
        const bool isAccentRail = (i == 0 || i == 4);
        if (!isAccentRail) {
            for (int x = 0; x < Width; x += 2) putGlow(x, y, 0x1c2f47u, 18);
        }
        if (!animate) continue;
        const double period = double(Width + 520);
        const double dir = (i % 2 == 0) ? 1.0 : -1.0;
        const double speed = 95.0 + double(i * 23);
        const double raw = std::fmod(time * speed + i * 470.0, period);
        const int head = dir > 0 ? int(raw) - 260 : Width + 260 - int(raw);
        const uint32_t col = (i % 3 == 1) ? 0xd4a857u : 0x38bdf8u;
        for (int off = -110; off <= 110; ++off) {
            const int x = head + off;
            if (x < 0 || x >= Width) continue;
            const float fade = 1.0f - std::fabs(float(off)) / 110.0f;
            const unsigned a = unsigned(fade * fade * (isAccentRail ? 110.0f : 56.0f));
            putGlow(x, y, col, a);
            if (fade > 0.72f) {
                putGlow(x, y - 1, col, a / 3);
                putGlow(x, y + 1, col, a / 3);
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
