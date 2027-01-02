#include "render.hpp"
#include "account.hpp"
#include "i18n.hpp"
#include "metadata.hpp"
#include "playarr_logo_embed.hpp"
#include "revision.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <map>

namespace psgi {
namespace {
constexpr uint32_t White = 0xf4f7fa, Muted = 0x8fa3b8, Accent = 0x38bdf8, Gold = 0xd4a857, Blue = 0x183d63, Panel = 0x0d1624;
const char* Copyright = "Based on PS4 Games Installer by e1z0 (c) 2026 Vintage2000.org";
// Cached rounded-diamond 4-color conic gradient ring (pure integer LUT loop, <0.1 ms per frame on PS4).
// Dacian Gold (#d4a857) -> Light Blue (#38bdf8) -> Dark Gray (#233042) -> Crisp White (#fafcff) -> Gold.
void drawLogoRing(Canvas& c, float cx, float cy, float diagRadius, float cornerR, float thickness, double time) {
    struct RingPx { int32_t offset; uint8_t angIdx; uint8_t alpha; };
    struct RingCache {
        float cx = -1, cy = -1, diag = -1, corner = -1, thick = -1;
        std::vector<RingPx> pixels;
    };
    static RingCache caches[2];
    static int nextSlot = 0;
    RingCache* rc = nullptr;
    for (auto& slot : caches) {
        if (slot.cx == cx && slot.cy == cy && slot.diag == diagRadius && slot.corner == cornerR && slot.thick == thickness) {
            rc = &slot; break;
        }
    }
    constexpr float kTwoPi = 6.283185307f;
    if (!rc) {
        rc = &caches[nextSlot++ & 1];
        rc->cx = cx; rc->cy = cy; rc->diag = diagRadius; rc->corner = cornerR; rc->thick = thickness;
        rc->pixels.clear();
        constexpr float kInvSqrt2 = 0.70710678f;
        const float halfSide = diagRadius * kInvSqrt2;
        const float outer = diagRadius + thickness * 0.5f + 16.0f;
        const int minX = std::max(0, int(std::floor(cx - outer)));
        const int maxX = std::min(Canvas::Width - 1, int(std::ceil(cx + outer)));
        const int minY = std::max(0, int(std::floor(cy - outer)));
        const int maxY = std::min(Canvas::Height - 1, int(std::ceil(cy + outer)));
        const float halfT = thickness * 0.5f;
        for (int py = minY; py <= maxY; ++py) {
            const float dy = (float(py) + 0.5f) - cy;
            for (int px = minX; px <= maxX; ++px) {
                const float dx = (float(px) + 0.5f) - cx;
                const float rx = (dx + dy) * kInvSqrt2;
                const float ry = (dy - dx) * kInvSqrt2;
                const float qx = std::fabs(rx) - halfSide + cornerR;
                const float qy = std::fabs(ry) - halfSide + cornerR;
                const float sdf = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f))
                                + std::min(std::max(qx, qy), 0.0f) - cornerR;
                const float dr = std::fabs(sdf);
                if (dr > halfT + 15.0f) continue;
                const float ringA = std::clamp(float(halfT + 0.7f - dr), 0.0f, 1.0f);
                float haloA = 0.0f;
                if (dr > halfT) {
                    const float g = 1.0f - std::min(1.0f, (dr - halfT) / 14.5f);
                    haloA = g * g * 0.68f;
                }
                const float a = std::min(1.0f, ringA * 0.98f + haloA);
                if (a < 0.01f) continue;
                float ang = std::atan2(dy, dx);
                if (ang < 0.0f) ang += kTwoPi;
                const uint8_t ai = uint8_t(int(ang * (256.0f / kTwoPi)) & 255);
                rc->pixels.push_back({py * Canvas::Width + px, ai, uint8_t(a * 255.0f + 0.5f)});
            }
        }
    }
    // Build 256-entry RGB LUT once per frame (0 transcendental math inside pixel loop!)
    static uint32_t lut[256];
    static bool lutInit = false;
    if (!lutInit) {
        const float stops[4][3] = {
            {212.0f, 168.0f,  87.0f}, // Gold (#d4a857)
            { 56.0f, 189.0f, 248.0f}, // Light Blue (#38bdf8)
            { 35.0f,  48.0f,  66.0f}, // Dark Gray (#233042)
            {250.0f, 252.0f, 255.0f}, // Crisp White (#fafcff)
        };
        for (int i = 0; i < 256; ++i) {
            const float u = (float(i) / 256.0f) * 4.0f;
            const int i0 = int(std::floor(u)) & 3;
            const int i1 = (i0 + 1) & 3;
            const float f = u - std::floor(u);
            const float s = f * f * (3.0f - 2.0f * f);
            const uint32_t r = uint32_t(stops[i0][0] + (stops[i1][0] - stops[i0][0]) * s + 0.5f);
            const uint32_t g = uint32_t(stops[i0][1] + (stops[i1][1] - stops[i0][1]) * s + 0.5f);
            const uint32_t b = uint32_t(stops[i0][2] + (stops[i1][2] - stops[i0][2]) * s + 0.5f);
            lut[i] = (r << 16) | (g << 8) | b;
        }
        lutInit = true;
    }
    const uint8_t rotIdx = uint8_t(int(std::fmod(time * 1.15, kTwoPi) * (256.0 / double(kTwoPi))) & 255);
    uint32_t* pxBase = c.pixels.data();
    for (const auto& p : rc->pixels) {
        const uint32_t col = lut[(p.angIdx - rotIdx) & 255];
        const unsigned a = p.alpha;
        const unsigned ia = 255u - a;
        const uint32_t dst = pxBase[p.offset];
        const uint32_t r = ((((col >> 16) & 255u) * a + ((dst >> 16) & 255u) * ia) >> 8);
        const uint32_t g = ((((col >> 8) & 255u) * a + ((dst >> 8) & 255u) * ia) >> 8);
        const uint32_t b = (((col & 255u) * a + (dst & 255u) * ia) >> 8);
        pxBase[p.offset] = 0xff000000u | (r << 16) | (g << 8) | b;
    }
}
void leftAccentBar(Canvas& c, int x, int y, int h, uint32_t color, uint8_t alpha = 245) {
    const int inset = std::min(16, std::max(6, h / 5));
    const int bh = std::max(8, h - inset * 2);
    // Soft electric glow halo mirroring the Playarr button lighting.
    c.rounded(x - 3, y + inset - 3, 14, bh + 6, 7, color, uint8_t(alpha / 8));
    c.rounded(x - 1, y + inset - 1, 10, bh + 2, 5, color, uint8_t(alpha / 4));
    c.rounded(x + 2, y + inset, 4, bh, 2, color, alpha);
}
void scrollIndicator(Canvas& c, size_t total, size_t start, size_t count, int x, int top, int height) {
    if (!count || total <= count || height < 60) return;
    const size_t shown = std::min(count, total - std::min(start, total));
    const int trackTop = top + 18, trackHeight = height - 36;
    c.rounded(x + 3, trackTop, 8, trackHeight, 4, 0x34546c);
    const int thumbHeight = std::max(18, int(double(trackHeight) * shown / total));
    const int offset = std::min(trackHeight - thumbHeight, int(double(trackHeight) * start / total));
    c.rounded(x + 2, trackTop + offset, 10, thumbHeight, 5, Accent);
    const auto up = start ? Accent : Muted, down = start + shown < total ? Accent : Muted;
    for (int i = 0; i < 6; ++i) {
        c.rectangle(x + 6 - i, top + 3 + i, 2, 2, up);
        c.rectangle(x + 6 + i, top + 3 + i, 2, 2, up);
        c.rectangle(x + i + 1, top + height - 10 + i, 2, 2, down);
        c.rectangle(x + 11 - i, top + height - 10 + i, 2, 2, down);
    }
}

void buttonIcon(Canvas& c, Button button, int x, int baseline, int width) {
    const int top = baseline - 27;
    c.rounded(x, top, width, 36, 8, 0x46647e);
    c.rounded(x + 1, top + 1, width - 2, 34, 7, 0x16344f);
    auto line = [&](int ax, int ay, int bx, int by, uint32_t color) {
        const int steps = std::max(std::abs(bx - ax), std::abs(by - ay));
        for (int i = 0; i <= steps; ++i)
            c.rectangle(x + ax + (bx - ax) * i / steps, top + ay + (by - ay) * i / steps, 2, 2, color);
    };
    switch (button) {
        case Button::Cross:
            line(10, 10, 24, 24, 0x8cbfff); line(10, 24, 24, 10, 0x8cbfff); break;
        case Button::Square:
            line(9, 9, 25, 9, 0xf4a5d7); line(25, 9, 25, 25, 0xf4a5d7);
            line(25, 25, 9, 25, 0xf4a5d7); line(9, 25, 9, 9, 0xf4a5d7); break;
        case Button::Triangle:
            line(17, 8, 27, 25, 0x7ae5b5); line(27, 25, 7, 25, 0x7ae5b5);
            line(7, 25, 17, 8, 0x7ae5b5); break;
        case Button::Circle:
            for (int i = 0; i < 64; ++i) {
                double angle = i * 6.283185307 / 64;
                c.rectangle(x + 17 + int(std::round(9 * std::cos(angle))),
                            top + 17 + int(std::round(9 * std::sin(angle))), 2, 2, 0xff9b9f);
            }
            break;
        default: {
            const std::string label = button == Button::Options ? "OPTIONS" : button == Button::TouchPad ? "TOUCH" : button == Button::R2 ? "R2" : button == Button::L2 ? "L2 / R2" : (button == Button::Left || button == Button::Right) ? "< / >" : "L1 / R1";
            c.text(label, x + (width - c.textWidth(label, 13)) / 2, top + 23, 13, White);
            break;
        }
    }
}
void hints(Canvas& c, int x, int baseline,
           std::initializer_list<std::pair<Button, std::string>> items, int size = 23) {
    for (const auto& item : items) {
        const int width = item.first == Button::Options || item.first == Button::L1 || item.first == Button::L2 || item.first == Button::TouchPad ? 80 : item.first == Button::R2 ? 48 : 36;
        buttonIcon(c, item.first, x, baseline, width);
        c.text(item.second, x + width + 10, baseline, size, White);
        x += width + 10 + c.textWidth(item.second, size) + 32;
    }
}
std::shared_ptr<Image> softened(const Image& input) {
    auto image = std::make_shared<Image>(input);
    std::vector<uint32_t> scratch(input.pixels.size());
    constexpr int radius = 7;
    for (int pass = 0; pass < 2; ++pass) {
        const int outer = pass == 0 ? input.height : input.width;
        const int inner = pass == 0 ? input.width : input.height;
        auto index = [&](int row, int col) { return pass == 0 ? row * input.width + col : col * input.width + row; };
        for (int row = 0; row < outer; ++row) {
            int red = 0, green = 0, blue = 0;
            auto add = [&](int col, int factor) {
                uint32_t color = image->pixels[index(row, std::clamp(col, 0, inner-1))];
                red += int((color >> 16) & 255) * factor;
                green += int((color >> 8) & 255) * factor;
                blue += int(color & 255) * factor;
            };
            for (int i = -radius; i <= radius; ++i) add(i, 1);
            for (int col = 0; col < inner; ++col) {
                scratch[index(row, col)] = 0xff000000 | uint32_t(red / 15) << 16 | uint32_t(green / 15) << 8 | uint32_t(blue / 15);
                add(col - radius, -1); add(col + radius + 1, 1);
            }
        }
        image->pixels.swap(scratch);
    }
    return image;
}
std::string state(const Entry& e) { const auto text = packageStatus(e); return text == "Available" ? "" : text; }
void stars(Canvas& c, unsigned rating, int x, int y, int size) {
    if (!rating || size < 4 || size > 64) return;
    static std::map<int, std::vector<uint8_t>> maskCache;
    auto& mask = maskCache[size];
    if (mask.empty()) {
        mask.assign(size_t(size) * size, 0);
        std::array<std::pair<double, double>, 10> points;
        for (size_t i = 0; i < points.size(); ++i) {
            const double angle = -1.57079632679 + i * .628318530718;
            const double radius = size * (i % 2 ? .22 : .49);
            points[i] = {size * .5 + std::cos(angle) * radius,
                         size * .5 + std::sin(angle) * radius};
        }
        for (int row = 0; row < size; ++row) {
            std::array<double, 10> crossings{}; size_t count = 0;
            for (size_t i = 0; i < points.size(); ++i) {
                const auto a = points[i], b = points[(i + 1) % points.size()]; const double scan = row + .5;
                if ((a.second <= scan && b.second > scan) || (b.second <= scan && a.second > scan))
                    crossings[count++] = a.first + (scan - a.second) * (b.first - a.first) / (b.second - a.second);
            }
            std::sort(crossings.begin(), crossings.begin() + count);
            for (size_t i = 0; i + 1 < count; i += 2) {
                const int left = std::max(0, int(std::ceil(crossings[i])));
                const int right = std::min(size - 1, int(std::floor(crossings[i + 1])));
                for (int col = left; col <= right; ++col) mask[size_t(row) * size + col] = 1;
            }
        }
    }
    for (unsigned star = 0; star < 5; ++star) {
        const uint32_t col = 0xff000000u | (star < rating ? 0xe5b962u : 0x2b3e54u);
        const int sx = x + int(star) * (size + 4);
        if (sx >= Canvas::Width || sx + size <= 0 || y >= Canvas::Height || y + size <= 0) continue;
        const int x0 = std::max(0, sx), x1 = std::min(Canvas::Width, sx + size);
        const int y0 = std::max(0, y), y1 = std::min(Canvas::Height, y + size);
        for (int row = y0; row < y1; ++row) {
            const uint8_t* mrow = mask.data() + size_t(row - y) * size + (x0 - sx);
            uint32_t* drow = c.pixels.data() + size_t(row) * Canvas::Width + x0;
            const int span = x1 - x0;
            for (int i = 0; i < span; ++i) if (mrow[i]) drow[i] = col;
        }
    }
}
Entry coverArtwork(const Entry& source, bool thumbnail = false) {
    Entry result = source;
    const auto& remote = thumbnail && !source.igdb.coverThumbnail.empty() ? source.igdb.coverThumbnail : source.igdb.cover;
    if (!remote.empty()) { result.localIcon.clear(); result.coverUrl = remote; }
    return result;
}
Entry backdropArtwork(const Entry& source) {
    Entry result = source;
    if (!source.igdb.backdrop.empty()) { result.localIcon.clear(); result.coverUrl = source.igdb.backdrop; }
    else { result.localIcon.clear(); result.coverUrl.clear(); }
    return result;
}
void wrapped(Canvas& c, const std::string& value, int x, int y, int width, int size, int lines, uint32_t color) {
    std::string remaining = value;
    for (auto& ch : remaining) if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
    for (int line = 0; line < lines && !remaining.empty(); ++line) {
        size_t end = std::min<size_t>(remaining.size(), 200);
        while (end && end < remaining.size() && (static_cast<unsigned char>(remaining[end]) & 0xc0) == 0x80) --end;
        while (end && c.textWidth(remaining.substr(0, end), size) > width) {
            --end;
            while (end && (static_cast<unsigned char>(remaining[end]) & 0xc0) == 0x80) --end;
        }
        if (!end) break;
        if (end < remaining.size()) {
            auto split = remaining.rfind(' ', end);
            if (split != std::string::npos && split > end / 2) end = split;
        }
        c.text(remaining.substr(0, end), x, y + line * (size + 10), size, color, width);
        remaining.erase(0, end);
        while (!remaining.empty() && remaining.front() == ' ') remaining.erase(remaining.begin());
    }
}
std::string shortSize(uint64_t bytes) {
    auto value = formatSize(bytes);
    size_t p = value.find(".0 ");
    if (p != std::string::npos) value.erase(p, 2);
    return value;
}
}
static std::shared_ptr<Image> loadEmbeddedPlayarrLogo() {
    try {
        std::string bytes(reinterpret_cast<const char*>(kEmbeddedPlayarrLogo), kEmbeddedPlayarrLogoSize);
        return decodeImage(bytes, 256);
    } catch (...) {
        return nullptr;
    }
}
Renderer::Renderer(const std::string& assets) : stylePreview(loadImage(assets + "/game-page-styles.png", 1920)) {
    // Always prioritize the embedded Sarmizegetusa Draco logo so hot-updated Playarr.self
    // builds display the current branding even when running over an older PKG's /app0/assets/.
    playarrIcon = loadEmbeddedPlayarrLogo();
    if (!playarrIcon) {
        try { playarrIcon = loadImage(assets + "/playarr-icon.png", 512); } catch (...) {}
    }
    placeholder = playarrIcon;
    if (!placeholder) placeholder = loadImage(assets + "/icon.png");
    for (size_t i = 0; i < themePreviews.size(); ++i)
        try { themePreviews[i] = loadImage(assets + "/theme-preview-" + std::to_string(i) + ".png", 960); }
        catch (const std::exception&) {}
}
void Renderer::panel(Canvas& c, int x, int y, int w, int h, const std::string& title) {
    c.rectangle(0, 0, Canvas::Width, Canvas::Height, 0x020b17, 170);
    c.rounded(x + 6, y + 10, w, h, 20, 0x00040d, 90);
    c.rounded(x, y, w, h, 20, Panel, 250);
    c.text(title, x + 40, y + 68, 36, White, w - 80);
}
void Renderer::menu(Canvas& c, const std::vector<std::string>& rows, size_t selected,
                    int x, int y, int w, int rowHeight, size_t count) {
    if (rows.empty() || !count) return;
    selected = std::min(selected, rows.size() - 1);
    const size_t start = count == SIZE_MAX ? 0 : selected / count * count;
    const bool overflow = rows.size() > count;
    const int contentWidth = w - (overflow ? 28 : 0);
    for (size_t i = start; i < rows.size() && i - start < count; ++i) {
        int top = y + int(i - start) * rowHeight;
        if (i == selected) {
            c.rounded(x, top - 32, contentWidth, rowHeight - 4, 10, 0x162942, 235);
            leftAccentBar(c, x, top - 32, rowHeight - 4, Accent);
        }
        c.text(rows[i], x + 20, top, 27, i == selected ? White : Muted, contentWidth - 40);
    }
    if (overflow) scrollIndicator(c, rows.size(), start, count, x + w - 16, y - 32, int(count) * rowHeight - 4);
}
void Renderer::drawNotification(Canvas& c, const Ui& ui, double time) {
    if (ui.status != lastStatus) {
        lastStatus = ui.status;
        if (!lastStatus.empty()) { notificationText = lastStatus; notificationStarted = time; }
    }
    if (ui.screen == Screen::Splash || ui.screen == Screen::Wizard || notificationText.empty() || time < notificationStarted || time - notificationStarted >= 5.0) return;
    constexpr int width = 620, height = 124, margin = 55;
    const auto position = ui.settings.notificationPosition;
    int x = 1920 - margin - width;
    if (position == NotificationPosition::TopLeft || position == NotificationPosition::BottomLeft) x = margin;
    if (position == NotificationPosition::TopCenter || position == NotificationPosition::BottomCenter) x = (1920-width)/2;
    const bool bottom = position == NotificationPosition::BottomLeft || position == NotificationPosition::BottomRight || position == NotificationPosition::BottomCenter;
    const int y = bottom ? 1080-margin-height : margin;
    c.rounded(x+4, y+6, width, height, 14, 0x00040d, 140);
    c.rounded(x, y, width, height, 14, 0x0d1624, 248);
    leftAccentBar(c, x, y, height, Accent);
    c.text("Playarr", x+24, y+33, 18, Accent, width-48);
    wrapped(c, notificationText, x+24, y+69, width-48, 21, 2, White);
}
void Renderer::drawQueueBar(Canvas& c, const Ui& ui) {
    if (ui.screen == Screen::Splash || ui.screen == Screen::Wizard) return;
    const QueueItem* active = nullptr;
    size_t activeCount = 0;
    for (const auto& job : ui.downloads) {
        if (!queueActive(job.stage)) continue;
        ++activeCount;
        if (!active) active = &job;
        else if (job.stage == QueueStage::Downloading && active->stage != QueueStage::Downloading) active = &job;
        else if (job.stage == QueueStage::Installing && active->stage != QueueStage::Downloading && active->stage != QueueStage::Installing) active = &job;
    }
    if (!active) return;
    const double pct = active->total ? std::clamp(double(active->transferred) / double(active->total), 0.0, 1.0) : 0.0;
    // Ultra-slim full-width progress bar along the top edge.
    c.rectangle(0, 0, Canvas::Width, 4, 0x0b1a2c, 220);
    if (pct > 0.0) c.rectangle(0, 0, std::max(8, int(Canvas::Width * pct)), 4, Accent, 255);
    // Compact status pill in top-center free zone (clear of icon, title, and GamePage header).
    constexpr int pw = 880, ph = 30, px = (Canvas::Width - pw) / 2, py = 10;
    c.rounded(px, py, pw, ph, 10, 0x081728, 236);
    if (pct > 0.0) c.rounded(px, py, std::max(12, int(pw * pct)), ph, 10, Blue, 120);
    std::string label = queueStageName(active->stage) + ": " + active->entry.name;
    if (active->total) label += "  " + std::to_string(unsigned(pct * 100.0 + 0.5)) + "%";
    if (active->bytesPerSecond && (active->stage == QueueStage::Downloading || active->stage == QueueStage::Installing))
        label += "  •  " + formatSize(active->bytesPerSecond) + "/s";
    if (activeCount > 1) label += "  (+" + std::to_string(activeCount - 1) + ")";
    c.text(label, px + 18, py + 21, 15, White, pw - 36);
}
void Renderer::draw(Canvas& c, Ui& ui, ArtworkCache& artwork, double time) {
    const auto _tDraw0 = std::chrono::steady_clock::now();
    double _bgMs = 0.0;
    struct Overlay {
        Renderer* renderer; Canvas& canvas; Ui& ui; double time;
        std::chrono::steady_clock::time_point t0; double* bgMs;
        ~Overlay() {
            renderer->drawQueueBar(canvas, ui);
            renderer->drawNotification(canvas, ui, time);
            const double totalMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const double uiMs = std::max(0.0, totalMs - *bgMs);
            ui.profBgMs = ui.profBgMs > 0.01f ? float(ui.profBgMs * 0.85 + (*bgMs) * 0.15) : float(*bgMs);
            ui.profUiMs = ui.profUiMs > 0.01f ? float(ui.profUiMs * 0.85 + uiMs * 0.15) : float(uiMs);
        }
    } overlay{this, c, ui, time, _tDraw0, &_bgMs};
    if (ui.screen == Screen::Settings)
        c.background(time, ui.draft.animations, BgLayout::Settings);
    else if (ui.screen == Screen::GamePage)
        c.background(time, ui.settings.animations, BgLayout::GamePage);
    else if (ui.screen == Screen::Splash)
        c.background(time, ui.settings.animations, BgLayout::Generic);
    else if (ui.homeDashboard)
        c.background(time, ui.settings.animations, BgLayout::Dashboard);
    else
        c.background(time, ui.settings.animations, BgLayout::Grid);
    _bgMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - _tDraw0).count();
    const Entry* selected = ui.current();
    const auto focus=selected ? selected->titleId+"|"+selected->url : "";
    if(focus!=textFocus){textFocus=focus;textFocusChanged=time;}
    const auto textTime=std::max(0.0,time-textFocusChanged);
    if (ui.screen == Screen::Splash) {
        c.image(*(playarrIcon ? playarrIcon : placeholder), 830, 232, 260, 260);
        c.centered("Loading Playarr", 560, 48, White);
        for (int i = 0; i < 3; ++i) c.rounded(925 + i * 28, 608, 10, 10, 5, Accent,
            uint8_t(100 + 150 * (.5 + .5 * std::sin(time * 3 - i))));
        return;
    }
    if (ui.screen == Screen::Wizard) {
        const bool ro = (ui.draft.language == "ro");
        auto tx = [&](const char* en, const char* roTxt) -> const char* { return ro ? roTxt : en; };

        // Clean top header with hero Playarr Draco emblem & spinning rounded diamond ring
        drawLogoRing(c, 130.0f, 76.0f, 52.0f, 16.5f, 4.4f, ui.draft.animations ? time : 0.0);
        c.image(*(playarrIcon ? playarrIcon : placeholder), 84, 30, 92, 92);
        c.boldText("Playarr", 198, 82, 40, White, 300);
        c.text(tx("Setup Wizard", "Asistent configurare"), 198, 112, 18, Gold, 320);

        // 3-step pill stepper centered in header
        const char* stepNames[3] = {
            tx("1  Welcome", "1  Bun venit"),
            tx("2  Server", "2  Server"),
            tx("3  Link Console", "3  Asociere consola")
        };
        const int stepW = 240, stepGap = 20;
        int sx = (Canvas::Width - (stepW * 3 + stepGap * 2)) / 2;
        for (size_t i = 0; i < 3; ++i) {
            const bool active = (i == ui.wizardStep);
            const bool done = (i < ui.wizardStep);
            const uint32_t bg = active ? 0x14385c : (done ? 0x0e3429 : 0x0b1a2b);
            const uint32_t fg = active ? White : (done ? 0x6ee7b7 : Muted);
            c.rounded(sx, 54, stepW, 44, 22, bg, 238);
            if (active) leftAccentBar(c, sx, 54, 44, Gold);
            const int tw = c.textWidth(stepNames[i], 18);
            c.boldText(stepNames[i], sx + (stepW - tw) / 2, 83, 18, fg, stepW - 24);
            sx += stepW + stepGap;
        }
        c.text(PSGI_VERSION, 1780, 82, 18, Muted, 100);
        c.rectangle(84, 146, 1752, 1, 0x638aad, 65);

        // Main glass wizard container
        constexpr int px = 140, py = 178, pw = 1640, ph = 720;
        c.rounded(px, py, pw, ph, 22, 0x091626, 228);

        auto drawPillBtn = [&](int x, int y, int w, int h, const std::string& label, bool focused, bool primary, bool subtle = false) {
            const uint32_t bg = primary ? (focused ? Gold : 0x9b7a3c) : (subtle ? (focused ? 0x1b3550 : 0x0d1f33) : (focused ? 0x16446e : 0x0e243b));
            const uint32_t ink = primary ? 0x091320u : (focused ? White : 0xc5d6e6);
            c.rounded(x, y, w, h, h / 2, bg, 245);
            if (focused && !primary) leftAccentBar(c, x, y, h, Accent);
            const int lw = c.textWidth(label, 20);
            c.boldText(label, x + (w - lw) / 2, y + h / 2 + 7, 20, ink, w - 24);
        };

        if (ui.wizardStep == 0) {
            // STEP 1: Welcome
            c.boldText(tx("Welcome to Playarr for PS4", "Bine ai venit in Playarr pentru PS4"), px + 60, py + 76, 40, White, 1100);
            c.text(tx("Let's get your console connected in a couple of quick steps.", "Hai sa iti conectam consola in cativa pasi simpli."), px + 60, py + 114, 22, Muted, 1050);

            // Language pill toggle (top-right inside card)
            const bool langFocus = (ui.wizardFocus == 0);
            const int lx = px + pw - 360, ly = py + 48;
            c.rounded(lx, ly, 300, 50, 25, langFocus ? 0x16446e : 0x0c1e31, 245);
            if (langFocus) leftAccentBar(c, lx, ly, 50, Accent);
            const std::string langLabel = ro ? "<  Limba: Romana  >" : "<  Language: English  >";
            const int lw = c.textWidth(langLabel, 19);
            c.boldText(langLabel, lx + (300 - lw) / 2, ly + 32, 19, langFocus ? White : Accent, 276);

            // 3 concise summary cards
            struct InfoCard { const char* kicker; const char* title; const char* body1; const char* body2; uint32_t bar; };
            const InfoCard cards[3] = {
                {
                    tx("CLIENT APP", "APLICATIE CLIENT"),
                    tx("Browse & Install", "Rasfoire & Instalare"),
                    tx("Fast native PS4 library for installed games,", "Biblioteca nativa rapida pentru jocurile"),
                    tx("updates, DLC, covers, ratings and trailers.", "instalate, update-uri, DLC, coperte si trailere."),
                    Accent
                },
                {
                    tx("PLAYARR SERVER", "SERVER PLAYARR"),
                    tx("Self-Hosted or Cloud", "Self-Hosted sau Cloud"),
                    tx("Connect your NAS/PC, Feral Hosting or TorBox", "Conecteaza NAS/PC, Feral Hosting sau TorBox"),
                    tx("with automatic IGDB metadata and HLS video.", "cu metadate IGDB si streaming video HLS."),
                    Gold
                },
                {
                    tx("QUICK SETUP", "CONFIGURARE RAPIDA"),
                    tx("Only 2 Things Next", "Doar 2 pasi rapizi"),
                    tx("Step 2: Enter or scan your Server URL & test.", "Pasul 2: Introdu / scaneaza URL-ul si testeaza."),
                    tx("Step 3: Optionally link this PS4 account.", "Pasul 3: Optional, asociaza consola cu contul."),
                    0x34d399u
                }
            };
            const int cw = 480, ch = 260, cgap = 40;
            for (int i = 0; i < 3; ++i) {
                const int cx = px + 60 + i * (cw + cgap);
                const int cy = py + 170;
                c.rounded(cx, cy, cw, ch, 16, 0x061524, 232);
                leftAccentBar(c, cx, cy + 20, ch - 40, cards[i].bar, 210);
                c.boldText(cards[i].kicker, cx + 30, cy + 48, 15, cards[i].bar, cw - 48);
                c.boldText(cards[i].title, cx + 30, cy + 92, 27, White, cw - 48);
                c.text(cards[i].body1, cx + 30, cy + 148, 19, 0xd0dfee, cw - 48);
                c.text(cards[i].body2, cx + 30, cy + 180, 19, Muted, cw - 48);
            }

            // Subtle disclaimer at bottom of welcome card
            c.rounded(px + 60, py + 476, pw - 120, 74, 12, 0x0b1a29, 200);
            c.text(tx("Disclaimer: Independent open-source homebrew tool. Provided as-is without warranties.",
                      "Disclaimer: Aplicatie homebrew open-source independenta, oferita ca atare fara garantii."),
                   px + 86, py + 508, 16, Muted, pw - 172);
            c.text(tx("The author is not responsible for banned consoles, account actions, or misuse of this application.",
                      "Autorul nu este raspunzator pentru console banate, sanctiuni ale contului sau utilizarea necorespunzatoare."),
                   px + 86, py + 534, 16, 0x6f849c, pw - 172);

            // Bottom wizard bar
            drawPillBtn(px + 60, py + 610, 190, 56, tx("Cancel", "Anuleaza"), ui.wizardFocus == 3, false, true);
            drawPillBtn(px + pw - 490, py + 610, 190, 56, tx("Skip", "Sari peste"), ui.wizardFocus == 2, false);
            drawPillBtn(px + pw - 270, py + 610, 210, 56, tx("Next  >", "Urmatorul  >"), ui.wizardFocus == 1, true);
        } else if (ui.wizardStep == 1) {
            // STEP 2: Server URL & Test Connection
            c.boldText(tx("Connect to a Playarr Server", "Conectare la serverul Playarr"), px + 60, py + 72, 36, White, 1200);
            c.text(tx("Enter your server URL (bare domain or /feeds/games). Never use localhost on PS4.",
                      "Introdu adresa serverului (domeniu sau /feeds/games). Nu folosi localhost pe PS4."),
                   px + 60, py + 108, 20, Muted, 1300);

            const std::string curUrl = ui.draft.sources.empty() ? "" : ui.draft.sources[0].url;
            const bool fUrl = (ui.wizardFocus == 0);
            c.rounded(px + 60, py + 148, pw - 120, 92, 16, fUrl ? 0x0e2a47 : 0x061524, 240);
            if (fUrl) leftAccentBar(c, px + 60, py + 162, 64, Accent);
            c.boldText(tx("SERVER / GAMES JSON URL  (Press X to edit)", "URL SERVER / GAMES JSON  (Apasa X pentru editare)"),
                       px + 92, py + 178, 15, fUrl ? Accent : Gold, pw - 200);
            c.text(curUrl.empty() ? tx("Not configured yet — press X or choose a button below", "Neconfigurat — apasa X sau alege o optiune de mai jos") : curUrl,
                   px + 92, py + 216, 23, curUrl.empty() ? Muted : White, pw - 210);

            // Action row: Test Connection + Scan Local Network
            drawPillBtn(px + 60, py + 266, 300, 56, ui.sourceTesting ? tx("Testing...", "Se testeaza...") : tx("Test Connection", "Testeaza conexiunea"), ui.wizardFocus == 1, false);
            drawPillBtn(px + 382, py + 266, 340, 56, tx("Scan Local Network", "Cauta in reteaua locala"), ui.wizardFocus == 2, false);

            // Test status readout inline beside buttons
            const bool ok = ui.sourceReport.success;
            const std::string statusLine = !ui.wizardNotice.empty() ? ui.wizardNotice
                : (ok ? ui.sourceReport.message : tx("Tip: bare URLs auto-append /feeds/games automatically.", "Sfat: adresele simple primesc automat /feeds/games."));
            const uint32_t stCol = ok ? 0x6ee7b7 : (isLocalhostUrl(curUrl) ? 0xfca5a5 : (ui.wizardNotice.empty() ? Muted : Accent));
            c.text(statusLine, px + 748, py + 301, 18, stCol, pw - 820);

            // Public Test Server quick-fill card
            const bool fPub = (ui.wizardFocus == 3);
            c.rounded(px + 60, py + 362, pw - 120, 122, 16, fPub ? 0x102d4a : 0x061524, 232);
            if (fPub) leftAccentBar(c, px + 60, py + 380, 86, Gold);
            c.boldText(tx("PUBLIC TEST / DEMO SERVER", "SERVER PUBLIC DE TEST"), px + 92, py + 398, 15, Gold, 800);
            c.text(Ui::kPublicTestServerUrl, px + 92, py + 434, 22, White, 1100);
            c.text(tx("Use this hosted server to test Playarr immediately without setting up Docker.",
                      "Foloseste acest server pentru a testa Playarr instant, fara sa configurezi Docker."),
                   px + 92, py + 464, 17, Muted, 1100);
            drawPillBtn(px + pw - 290, py + 396, 200, 52, tx("Use Server", "Foloseste"), fPub, fPub);

            // Bottom wizard bar
            drawPillBtn(px + 60, py + 610, 170, 56, tx("<  Back", "<  Inapoi"), ui.wizardFocus == 4, false);
            drawPillBtn(px + 250, py + 610, 170, 56, tx("Cancel", "Anuleaza"), ui.wizardFocus == 7, false, true);
            drawPillBtn(px + pw - 490, py + 610, 190, 56, tx("Skip", "Sari peste"), ui.wizardFocus == 5, false);
            drawPillBtn(px + pw - 270, py + 610, 210, 56, tx("Next  >", "Urmatorul  >"), ui.wizardFocus == 6, true);
        } else {
            // STEP 3: Link Console (optional)
            const std::string curUrl = ui.draft.sources.empty() ? "" : ui.draft.sources[0].url;
            const bool hasUrl = !curUrl.empty() && !isLocalhostUrl(curUrl);
            c.boldText(tx("Link This PS4 Console (Optional)", "Asociaza aceasta consola PS4 (Optional)"), px + 60, py + 72, 36, White, 1200);
            c.text(tx("Linking connects your console to your account on the selected Playarr server.",
                      "Asocierea conecteaza consola la contul tau de pe serverul Playarr selectat."),
                   px + 60, py + 108, 20, Muted, 1300);

            // Left column: 3 short benefits
            c.rounded(px + 60, py + 148, 520, 390, 16, 0x061524, 232);
            leftAccentBar(c, px + 60, py + 170, 346, Gold, 200);
            c.boldText(tx("WHY LINK?", "DE CE SA ASOCIEZI?"), px + 92, py + 194, 16, Gold, 440);
            c.boldText(tx("• Sync Installed Games", "• Sincronizare jocuri instalate"), px + 92, py + 244, 22, White, 450);
            c.text(tx("See your PS4 library on the web dashboard.", "Vezi biblioteca PS4 in panoul web."), px + 110, py + 276, 17, Muted, 430);
            c.boldText(tx("• Online Status & Stats", "• Status online si statistici"), px + 92, py + 332, 22, White, 450);
            c.text(tx("Track linked badge, activity and history.", "Status Linked in header si istoric."), px + 110, py + 364, 17, Muted, 430);
            c.boldText(tx("• Multi-Server Ready", "• Pentru orice server Playarr"), px + 92, py + 420, 22, White, 450);
            c.text(tx("Works with self-hosted or our public server.", "Merge cu self-hosted sau serverul public."), px + 110, py + 452, 17, Muted, 430);

            // Right column: pairing code card or no-server guidance
            const int rx = px + 620, rw = pw - 680;
            c.rounded(rx, py + 148, rw, 390, 16, 0x061524, 240);
            if (ui.consoleLinked) {
                leftAccentBar(c, rx, py + 170, 346, 0x22c55e);
                c.boldText(tx("CONSOLE LINKED", "CONSOLA ASOCIATA"), rx + 42, py + 240, 18, 0x86efac, rw - 84);
                const std::string who = !ui.consoleLinkedEmail.empty() ? ui.consoleLinkedEmail : tx("Playarr account", "Cont Playarr");
                c.boldText(who, rx + 42, py + 300, 34, White, rw - 84);
                c.text(tx("Your PS4 is connected and ready to sync. Press Finish to start browsing!",
                          "Consola este conectata si gata de sincronizare. Apasa Finalizeaza!"),
                       rx + 42, py + 360, 20, Muted, rw - 84);
                drawPillBtn(rx + 42, py + 440, 260, 52, tx("Sync Now", "Sincronizeaza"), ui.wizardFocus == 0, false);
            } else if (!hasUrl) {
                leftAccentBar(c, rx, py + 170, 346, 0xf59e0b);
                c.boldText(tx("NO SERVER CONFIGURED", "NICIUN SERVER CONFIGURAT"), rx + 42, py + 240, 18, 0xfde68a, rw - 84);
                c.boldText(tx("Skip for now or go back", "Sari acum sau mergi inapoi"), rx + 42, py + 298, 32, White, rw - 84);
                c.text(tx("Linking needs a valid Playarr server URL to generate your pairing code.",
                          "Asocierea necesita un URL Playarr valid pentru a genera codul de pairing."),
                       rx + 42, py + 350, 19, Muted, rw - 84);
                c.text(tx("You can press Finish to explore the interface and link later in Settings > Account.",
                          "Poti apasa Finalizeaza pentru a explora interfata si sa asociezi mai tarziu din Setari."),
                       rx + 42, py + 388, 19, Muted, rw - 84);
                drawPillBtn(rx + 42, py + 448, 290, 52, tx("<  Configure Server", "<  Configureaza Server"), ui.wizardFocus == 0, true);
            } else {
                const int64_t nowSec = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                const bool hasExp = ui.consolePairingExpiresAt > 0;
                const int64_t remaining = hasExp ? (ui.consolePairingExpiresAt - nowSec) : 0;
                const bool expired = !ui.consolePairingBusy && !ui.consolePairingCode.empty() && hasExp && remaining <= 0;
                leftAccentBar(c, rx, py + 170, 346, expired ? 0xf59e0b : Accent);

                const std::string activateUrl = !ui.consolePairingUrl.empty() ? ui.consolePairingUrl : (serverOriginFromFeedUrl(curUrl) + "/activate");
                c.boldText(tx("OPEN THIS ADDRESS & ENTER THE CODE:", "DESCHIDE ADRESA SI INTRODU CODUL:"), rx + 42, py + 202, 16, Gold, rw - 84);
                c.boldText(activateUrl, rx + 42, py + 236, 22, 0x93c5fd, rw - 84);

                if (ui.consolePairingBusy || ui.consolePairingCode.empty()) {
                    c.boldText(tx("Generating pairing code...", "Se genereaza codul..."), rx + 42, py + 322, 34, White, rw - 84);
                } else {
                    c.boldText(ui.consolePairingCode, rx + 42, py + 340, 76, expired ? 0x64748b : White, rw - 84);
                }
                const std::string note = !ui.wizardNotice.empty() ? ui.wizardNotice
                    : (!ui.consolePairingNotice.empty() ? ui.consolePairingNotice : tx("Press Check / Confirm after entering the code.", "Apasa Verifica dupa ce introduci codul."));
                c.text(note, rx + 42, py + 392, 18, expired ? 0xfde68a : Accent, rw - 84);

                drawPillBtn(rx + 42, py + 448, 280, 52, tx("Check / Confirm", "Verifica / Confirma"), ui.wizardFocus == 0, false);
                drawPillBtn(rx + 342, py + 448, 250, 52, tx("New Code", "Cod nou"), ui.wizardFocus == 1, false);
            }

            // Bottom wizard bar
            if (!hasUrl) {
                drawPillBtn(px + 60, py + 610, 170, 56, tx("<  Back", "<  Inapoi"), ui.wizardFocus == 0, false);
                drawPillBtn(px + 250, py + 610, 170, 56, tx("Cancel", "Anuleaza"), ui.wizardFocus == 3, false, true);
                drawPillBtn(px + pw - 490, py + 610, 190, 56, tx("Skip", "Sari peste"), ui.wizardFocus == 1, false);
                drawPillBtn(px + pw - 270, py + 610, 210, 56, tx("Finish", "Finalizeaza"), ui.wizardFocus == 2, true);
            } else {
                drawPillBtn(px + 60, py + 610, 170, 56, tx("<  Back", "<  Inapoi"), ui.wizardFocus == 2, false);
                drawPillBtn(px + 250, py + 610, 170, 56, tx("Cancel", "Anuleaza"), ui.wizardFocus == 5, false, true);
                drawPillBtn(px + pw - 490, py + 610, 190, 56, tx("Skip", "Sari peste"), ui.wizardFocus == 3, false);
                drawPillBtn(px + pw - 270, py + 610, 210, 56, tx("Finish", "Finalizeaza"), ui.wizardFocus == 4, true);
            }
        }

        hints(c, px, 962, {
            {Button::Cross, tx("Select", "Alege")},
            {Button::Options, tx("Skip step", "Sari pasul")},
            {Button::Triangle, tx("Cancel", "Anuleaza")},
            {Button::Circle, ui.wizardStep == 0 ? tx("Cancel", "Anuleaza") : tx("Back", "Inapoi")}
        }, 21);
        return;
    }
    if (ui.screen == Screen::Settings) {

        auto drawToggle = [&](int x, int y, bool on, bool focused) {
            constexpr int tw = 74, th = 36;
            c.text(on ? "ON" : "OFF", x - 52, y + 25, 16, on ? Accent : Muted, 46);
            c.rounded(x, y, tw, th, th / 2, on ? 0x164c78 : 0x101d2d, 235);
            if (on) c.rounded(x, y, tw, th, th / 2, Accent, focused ? 165 : 125);
            const int knobX = on ? (x + tw - 31) : (x + 5);
            c.rounded(knobX, y + 5, 26, 26, 13, on ? 0xf6ecd3 : 0xa5bacf, 255);
        };

        // Top header bar (full-screen, no sidebar) — large clean transparent Playarr emblem + smoothly rounded spinning diamond ring.
        drawLogoRing(c, 128.0f, 56.0f, 52.0f, 16.5f, 4.4f, ui.draft.animations ? time : 0.0);
        c.image(*(playarrIcon ? playarrIcon : placeholder), 82, 10, 92, 92);
        c.boldText("Settings", 198, 78, 38, White, 420);
        c.rounded(398, 50, 92, 28, 14, 0x0d1c2e, 200);
        c.text(PSGI_VERSION, 398 + (92 - c.textWidth(PSGI_VERSION, 15)) / 2, 70, 15, Gold, 84);

        const std::string badgeText = ui.settingsNotice.empty() ? "Auto-saved" : ui.settingsNotice;
        const int badgeW = std::min(720, c.textWidth(badgeText, 18) + 52);
        const int badgeX = 1824 - badgeW;
        c.rounded(badgeX, 50, badgeW, 40, 20, 0x0c1928, 205);
        c.rounded(badgeX + 18, 65, 10, 10, 5, Accent, 255);
        c.text(badgeText, badgeX + 38, 76, 18, ui.settingsNotice.empty() ? Muted : White, badgeW - 50);
        // Always-visible TV-readable FPS pill (cleanly left of Auto-saved badge, clear of header rail)
        {
            const std::string fpsTxt = ui.fps > 0.5f ? (std::to_string(int(ui.fps + 0.5f)) + " FPS") : "-- FPS";
            const uint32_t fpsCol = ui.fps >= 45.0f ? 0x34d399u : (ui.fps >= 25.0f ? Accent : (ui.fps >= 15.0f ? Gold : 0xf87171u));
            const int fw = c.textWidth(fpsTxt, 16) + 36;
            const int fx = badgeX - fw - 12, fy = 55;
            c.rounded(fx, fy, fw, 30, 15, 0x0a1728, 235);
            c.rounded(fx + 12, fy + 11, 8, 8, 4, ui.fps > 0.5f ? fpsCol : Muted, 255);
            c.boldText(fpsTxt, fx + 26, fy + 21, 16, ui.fps > 0.5f ? fpsCol : Muted, fw - 30);
        }

        // Modern horizontal category tabs (L1 / R1) with subtle glass transparency.
        const char* tabTitles[] = {"Connection", "Display", "Storage", "Account"};
        const char* tabSubs[]   = {"Server URL, scan & profiles", "Theme, language & popups", "Install mode & cleanup", "Pairing, Archive & updates"};
        constexpr int tabGap = 18, tabStartX = 96, tabTotalW = 1728, tabCount = 4;
        const int tabW = (tabTotalW - tabGap * (tabCount - 1)) / tabCount;
        for (int i = 0; i < tabCount; ++i) {
            const int tx = tabStartX + i * (tabW + tabGap);
            const bool active = (static_cast<size_t>(i) == ui.settingsTab);
            c.rounded(tx, 128, tabW, 74, 16, active ? 0x152b45 : 0x0a1523, active ? 212 : 178);
            if (active) leftAccentBar(c, tx, 128, 74, Accent);
            c.boldText(tabTitles[i], tx + 24, 160, 23, active ? White : Muted, tabW - 48);
            c.text(tabSubs[i], tx + 24, 186, 15, active ? Gold : 0x708aa3, tabW - 48);
        }

        // Full-width setting row cards with crisp subtle transparency so the etched background shines through.
        const auto indices = ui.settingIndices();
        const char* positions[] = {"Top right", "Top left", "Bottom right", "Bottom left", "Top center", "Bottom center"};
        const int startY = 230, rowH = 92, rowGap = 14;
        for (size_t i = 0; i < indices.size(); ++i) {
            const auto sid = indices[i];
            const bool focused = (i == ui.settingsIndex);
            const int ry = startY + int(i) * (rowH + rowGap);
            constexpr int rx = 96, rw = 1728;

            c.rounded(rx, ry, rw, rowH, 16, focused ? 0x142b47 : 0x0a1524, focused ? 214 : 182);
            if (focused) leftAccentBar(c, rx, ry, rowH, Accent);

            std::string title, desc, actionLabel, cycleValue, urlValue;
            bool isToggle = false, toggleOn = false, isCycle = false, isUrl = false, isDangerAction = false;
            switch (sid) {
                case 0:
                    title = "Search Local Network";
                    desc = "Automatically scan your LAN for running Playarr servers on ports 3000, 8080, 8081, 8090, 8091.";
                    actionLabel = "Scan  >"; break;
                case 1:
                    title = "Games JSON URL";
                    desc = "Direct address to your Playarr catalog feed. Press X to open the virtual keyboard and edit.";
                    isUrl = true;
                    urlValue = ui.draft.sources.empty() ? "" : ui.draft.sources[0].url; break;
                case 2:
                    title = "Additional Catalog Sources";
                    desc = "Add or remove extra HTTP/HTTPS package feeds (updates, DLC, homebrew, or secondary servers).";
                    actionLabel = "Manage  >"; break;
                case 7:
                    title = "Background Animation";
                    desc = "Enable subtle floating ocean bubbles and smooth UI animations.";
                    isToggle = true; toggleOn = ui.draft.animations; break;
                case 8:
                    title = "Refresh on Startup";
                    desc = "Automatically fetch the latest game list from your Playarr server every time the app opens.";
                    isToggle = true; toggleOn = ui.draft.refreshOnStart; break;
                case 9:
                    title = "Test Connection";
                    desc = "Verify network reachability, HTTPS certificates, and catalog JSON parsing for the active server.";
                    actionLabel = "Test  >"; break;
                case 10:
                    title = "Clear Artwork Cache";
                    desc = "Remove cached covers and screenshots from disk so fresh artwork downloads on next browse.";
                    actionLabel = "Clear  >"; break;
                case 12:
                    title = "Installation Destination";
                    desc = "Choose between PS4 internal storage and Extended Storage (USB) for new game installs.";
                    actionLabel = "Choose  >"; break;
                case 13:
                    title = "Connection Setup Helper";
                    desc = "Guided diagnostics to inspect feed structure, headers, and common server configuration issues.";
                    actionLabel = "Open  >"; break;
                case 15:
                    title = "Storage Cleanup";
                    desc = "Inspect staging files, artwork cache size, and remove unused temporary download leftovers.";
                    actionLabel = "Scan  >"; break;
                case 16:
                    title = "Export Diagnostics to USB";
                    desc = "Save logs and system status snapshots to a connected USB drive for troubleshooting.";
                    actionLabel = "Export  >"; break;
                case 17:
                    title = "Server Profiles";
                    desc = "Switch between multiple saved Playarr servers without retyping your feed URLs.";
                    actionLabel = "Manage  >"; break;
                case 18:
                    title = "Archive.org Account";
                    desc = "Sign in to access restricted or authenticated packages hosted on Internet Archive.";
                    actionLabel = "Open  >"; break;
                case 19:
                    title = "Installation Mode";
                    desc = "Choose Direct Network Install (BGFT), Local Staging, or Automatic selection per protocol.";
                    isCycle = true; cycleValue = installModeName(ui.draft.installMode); break;
                case 20:
                    title = "Game Page Style";
                    desc = "Pick your preferred layout (all unified on the Dacian Gold & Electric Slate palette).";
                    actionLabel = "Preview  >"; break;
                case 21:
                    title = "Notification Position";
                    desc = "Choose where status and auto-update toast popups appear on screen.";
                    isCycle = true; cycleValue = positions[static_cast<unsigned>(ui.draft.notificationPosition)]; break;
                case 22:
                    title = "Language";
                    desc = "Switch the Playarr interface language between English and Romanian.";
                    isCycle = true; cycleValue = ui.draft.language == "ro" ? "Romana" : "English"; break;
                case 23:
                    title = "Debug Mode";
                    desc = "Show extra diagnostic output and verbose logging for troubleshooting playback and network.";
                    isToggle = true; toggleOn = ui.draft.debugMode; break;
                case 24:
                    title = "Link Console / Account";
                    if (ui.consoleLinked) {
                        const std::string who = !ui.consoleLinkedEmail.empty() ? ui.consoleLinkedEmail : (!ui.consoleLinkedName.empty() ? ui.consoleLinkedName : "Playarr account");
                        desc = "Linked to " + who + ". Press X to unlink this PS4 (Square to sync now).";
                        actionLabel = "Unlink  >";
                        isDangerAction = true;
                    } else if (!ui.consolePairingCode.empty()) {
                        desc = "Pairing code: " + ui.consolePairingCode + " — open /activate, then press X again to confirm.";
                        actionLabel = "Confirm  >";
                    } else {
                        desc = "Generate a pairing code to connect this PS4 to your Playarr account via /activate.";
                        actionLabel = "Link  >";
                    }
                    break;
                case 25:
                    title = "Check for Playarr Update";
                    desc = "Query GitHub Releases directly (with server fallback). Updates install automatically on restart.";
                    actionLabel = "Check  >"; break;
                case 26:
                    title = "Run Setup Wizard";
                    desc = "Re-open the 3-step Welcome, Server URL, and Link Console wizard without losing your settings.";
                    actionLabel = "Open  >"; break;
                case 27:
                    title = "Reset All Settings";
                    desc = "Clear config.json and unlink this PS4, then restart the Setup Wizard (useful for fresh testing).";
                    actionLabel = "Reset  >";
                    isDangerAction = true; break;
                case 28:
                    title = "Source Speed Test";
                    desc = ui.speedTestSummaryText();
                    actionLabel = ui.speedTesting ? "Testing..." : "Run Test  >"; break;
                default:
                    title = "Setting"; desc = ""; break;
            }

            const int leftMaxW = isUrl ? 760 : 1220;
            const int titleW = c.textWidth(title, 24);
            c.boldText(title, rx + 32, ry + 39, 24, focused ? White : 0xe2eefb, leftMaxW);
            if (sid == 24 && ui.consoleLinked) {
                const int badgeX = rx + 32 + titleW + 16;
                const int badgeY = ry + 18;
                c.rounded(badgeX, badgeY, 114, 28, 14, 0x0e3a2b, 245);
                c.rounded(badgeX + 14, badgeY + 9, 10, 10, 5, 0x22c55e, 255);
                c.text("Linked", badgeX + 32, badgeY + 20, 16, 0x86efac, 76);
            }
            c.text(desc, rx + 32, ry + 69, 16, focused ? 0xc2d8ee : Muted, leftMaxW);

            const int rightEdge = rx + rw - 30;
            if (isToggle) {
                drawToggle(rightEdge - 74, ry + 28, toggleOn, focused);
            } else if (isCycle) {
                constexpr int pw = 290, ph = 46;
                const int px = rightEdge - pw, py = ry + 23;
                c.rounded(px, py, pw, ph, ph / 2, focused ? 0x0d2b47 : 0x091c30, 245);
                c.text("<", px + 18, py + 31, 22, focused ? Accent : Muted);
                c.text(">", px + pw - 30, py + 31, 22, focused ? Accent : Muted);
                const int vw = c.textWidth(cycleValue, 20);
                c.text(cycleValue, px + (pw - vw) / 2, py + 30, 20, White, pw - 74);
            } else if (isUrl) {
                constexpr int editW = 104, boxGap = 12, boxW = 660, boxH = 48;
                const int editX = rightEdge - editW;
                const int boxX = editX - boxGap - boxW;
                const int boxY = ry + 22;
                c.rounded(boxX, boxY, boxW, boxH, 12, focused ? 0x071d33 : 0x061729, 245);
                const std::string shown = urlValue.empty() ? "Not set — press X to enter URL" : urlValue;
                c.text(shown, boxX + 18, boxY + 31, 18, urlValue.empty() ? Muted : White, boxW - 36);

                c.rounded(editX, boxY, editW, boxH, 12, focused ? Gold : 0x162b42, 245);
                const int ew = c.textWidth("Edit", 19);
                c.text("Edit", editX + (editW - ew) / 2, boxY + 31, 19, focused ? 0x091320u : White);
            } else {
                constexpr int bw = 184, bh = 46;
                const int bx = rightEdge - bw, by = ry + 23;
                const uint32_t btnBg = isDangerAction ? (focused ? 0xb91c1c : 0x5c1a22) : (focused ? Gold : 0x142a42);
                const uint32_t btnInk = (!isDangerAction && focused) ? 0x091320u : White;
                c.rounded(bx, by, bw, bh, bh / 2, btnBg, 245);
                if (!isDangerAction && focused) c.rounded(bx - 2, by - 2, bw + 4, bh + 4, bh / 2 + 2, Accent, 55);
                const int lw = c.textWidth(actionLabel, 19);
                c.text(actionLabel, bx + (bw - lw) / 2, by + 30, 19, btnInk, bw - 28);
            }
        }

        // Bottom hint bar.
        c.rectangle(96, 962, 1728, 1, 0x638aad, 65);
        const bool onLinkedRow = ui.settingsTab == 3 && ui.consoleLinked && ui.settingsIndex < indices.size() && indices[ui.settingsIndex] == 24;
        if (onLinkedRow) {
            hints(c, 96, 1020, {
                {Button::L1, "Tabs"},
                {Button::Cross, "Unlink"},
                {Button::Square, "Sync now"},
                {Button::Circle, "Back"}
            }, 21);
        } else {
            hints(c, 96, 1020, {
                {Button::L1, "Tabs"},
                {Button::Cross, "Edit / Toggle"},
                {Button::Left, "Change value"},
                {Button::Circle, "Back"}
            }, 21);
        }
        c.text("Changes save automatically", 1545, 1018, 19, Muted, 280);
        return;
    }
    if (ui.screen == Screen::GamePage) {
        const auto style = ui.settings.gamePageStyle;
        const auto& game = ui.gameEntry;
        auto poster = artwork.request(coverArtwork(game), true, true);
        if (!poster) poster = artwork.request(game, true, true);
        auto backgroundEntry = backdropArtwork(game);
        if (backgroundEntry.coverUrl.empty()) backgroundEntry = coverArtwork(game);
        auto background = artwork.request(backgroundEntry, true, true);
        const auto key = artworkKey(backgroundEntry);
        if (key != backgroundKey || (background && background != backgroundSource)) {
            backgroundKey = key; backgroundSource = background;
            currentBackground = background ? softened(*background) : nullptr;
        }
        const Image& cover = *(poster ? poster : placeholder);
        // Unified mature Playarr palette (Dacian Gold + Electric Cyan on Obsidian Slate);
        // no longer adapts randomly to each game's cover colors.
        const ThemeAccent theme{Gold, 0x070c14u, Accent};
        const bool glass = style == GamePageStyle::Cinematic;
        const bool library = style == GamePageStyle::Library;
        const bool focusStyle = style == GamePageStyle::Focus;
        const bool dashboard = style == GamePageStyle::Dashboard;

        // Background is already rendered with BgLayout::GamePage at top of draw().
        if (glass) {
            if (currentBackground) c.image(*currentBackground, 0, 0, 1920, 1080, 62, true);
            for (int i=0; i<3; ++i) c.rounded(360-i*50, -210-i*25, 1180+i*100, 420+i*50, 210, Accent, 8);
        } else if (library) {
            if (currentBackground) c.image(*currentBackground, 0, 0, 1920, 360, 115, true);
            else c.image(cover, 0, 0, 1920, 360, 58, true);
            for (int i=0; i<18; ++i) {
                const uint8_t fade = uint8_t(std::min(190, i * 10));
                c.rectangle(0, 180 + i * 10, 1920, 11, 0x0d1b2c, fade);
            }
            c.rectangle(0, 336, 1920, 1, Gold, 90);
        } else if (focusStyle) {
            c.image(cover, 0, 0, 630, 960, 210, true);
            for (int i=0; i<32; ++i) c.rectangle(310+i*10, 0, 10, 960, 0x102033, uint8_t(i*8));
        } else {
            for (int i=3; i>0; --i) c.rounded(25-i*25, 280-i*20, 485+i*50, 450+i*40, 220, Accent, 8);
        }
        auto panel = [&](int x, int y, int w, int h) {
            if (glass) {
                c.rounded(x+4, y+8, w, h, 20, 0x02070e, 75);
                c.rounded(x, y, w, h, 20, 0x0a1626, 184);
            } else if (library) {
                c.rounded(x+3, y+6, w, h, 18, 0x02070e, 68);
                c.rounded(x, y, w, h, 18, 0x0b1727, 194);
            } else {
                const auto fill = dashboard ? 0x0b1523 : 0x0d1929;
                c.rounded(x, y, w, h, 14, fill, 196);
            }
        };
        // Enum values retain their on-disk meaning across releases.
        const int titleX = focusStyle ? 680 : 510;
        const int titleY = library ? 138 : 130;
        if (focusStyle) {
            c.rectangle(0, 850, 630, 80, 0x090b0e, 215);
            c.text(packageStatus(game) + (game.version.empty() ? "" : "  /  v" + game.version), 55, 900, 22, White, 530);
        } else if (library) {
            panel(65, 92, 385, 773);
            c.imageRounded(cover, 81, 108, 353, 470, 14);
            const std::string st = packageStatus(game);
            c.rounded(93, 604, 156, 30, 15, theme.primary, 42);
            c.text(st, 110, 625, 15, theme.primary, 130);
            c.text("BASE GAME", 95, 672, 16, Muted, 330);
            c.text(game.version.empty() ? "Version unknown" : "Version " + game.version, 95, 706, 23, White, 330);
            c.text(game.titleId, 95, 742, 19, Muted, 330);
            if (game.size) c.text(shortSize(game.size), 95, 778, 19, Muted, 330);
        } else {
            panel(65, 75, 385, 665);
            c.imageRounded(cover, 80, 90, 355, 475, glass ? 14 : 10);
            c.text("BASE GAME", 95, 608, 17, theme.primary, 330);
            c.text(packageStatus(game), 95, 646, 25, White, 330);
            c.text(game.version.empty() ? "Version unknown" : "Version " + game.version, 95, 686, 20, Muted, 330);
        }
        c.boldText(game.name, titleX, titleY, 48, White, 1330);
        const auto genres = joinedNames(displayCategories(game));
        c.text((genres.empty() ? "Game" : genres) + "   /   " + game.titleId,
               titleX, titleY+43, 22, Muted, 1260);
        stars(c, unsigned(std::round(displayRating(game))), titleX, titleY+60, 20);
        c.text(ratingText(game), titleX+135, titleY+82, 19, White, 520);

        const int tabX = focusStyle ? 675 : 500;
        const int tabY = library ? 268 : 260;
        const int tabGap = 10;
        size_t updateCount = 0, dlcCount = 0;
        for (auto index : relatedPackages(ui.available, game.titleId)) {
            const auto kind = packageKind(ui.available[index]);
            if (kind == 1) ++updateCount; else if (kind == 2) ++dlcCount;
        }
        const bool hasNotes = !game.installNotes.empty();
        if (!hasNotes && ui.gameTab == 5) ui.gameTab = 0;
        const size_t tabCount = hasNotes ? 6 : 5;
        const int totalTabSpan = focusStyle ? 1160 : 1310;
        const int tabWidth = (totalTabSpan - int(tabCount - 1) * tabGap) / int(tabCount);
        const std::string tabs[] = {"i  DETAILS", "v  UPDATES (" + std::to_string(updateCount) + ")",
                                    "+  DLC (" + std::to_string(dlcCount) + ")", ">  MEDIA", "ALL INFO",
                                    "*  INSTALL NOTES"};
        if (glass) {
            // Subtle floating glass rail behind the tab pills
            const int railW = int(tabCount) * tabWidth + int(tabCount - 1) * tabGap + 16;
            c.rounded(tabX - 8, tabY - 7, railW, 60, 30, 0x0b1220, 175);
        }
        for (size_t i = 0; i < tabCount; ++i) {
            const int x = tabX + int(i) * (tabWidth + tabGap);
            const bool active = (i == ui.gameTab);
            uint32_t tabTextCol = active ? White : (i == 5 && hasNotes ? Accent : 0xb5c4d6);
            if (active) {
                if (glass) {
                    c.rounded(x, tabY, tabWidth, 46, 23, theme.primary, 240);
                    tabTextCol = theme.onPrimary;
                } else if (library) {
                    c.rounded(x, tabY, tabWidth, 46, 12, 0x1a2840, 240);
                    leftAccentBar(c, x, tabY, 46, theme.primary);
                    tabTextCol = White;
                } else if (focusStyle) {
                    c.rounded(x + 8, tabY + 46, tabWidth - 16, 4, 2, theme.primary, 255);
                    tabTextCol = theme.primary;
                } else {
                    c.rounded(x, tabY, tabWidth, 46, 23, theme.glow, 185);
                    leftAccentBar(c, x + 4, tabY, 46, theme.primary);
                    tabTextCol = White;
                }
            } else if (dashboard) {
                c.rounded(x, tabY, tabWidth, 46, 23, 0xffffff, 12);
            } else if (library) {
                c.rounded(x, tabY, tabWidth, 46, 12, 0xffffff, 10);
            }
            const int labelSize = focusStyle ? 16 : 17;
            const int tw = c.textWidth(tabs[i], labelSize);
            const int tx = x + std::max(8, (tabWidth - tw) / 2);
            c.text(tabs[i], tx, tabY + 30, labelSize, tabTextCol, tabWidth - 12);
        }

        const int top = 365;
        const int listX = focusStyle ? 675 : 500;
        const int listW = focusStyle ? 670 : 750;
        const int infoX = focusStyle ? 1385 : 1290;
        const int infoW = focusStyle ? 455 : 550;
        const int cardH = 500;
        if (!focusStyle) {
            panel(listX, top, listW, cardH);
            panel(infoX, top, infoW, cardH);
        } else c.rectangle(infoX-24, top, 1, cardH, theme.border, 150);

        const int padding = 20;
        const int rowsX = listX + padding, rowsW = listW - 2*padding;
        if (ui.gameTab == 5) {
            c.text("INSTALL NOTES", rowsX+12, top+48, 22, theme.primary, 260);
            const auto lines = ui.installNoteLines(54);
            if (!lines.empty()) {
                const std::string pillTxt = "From Server";
                const int pillW = 134, pillX = rowsX + rowsW - pillW - 12;
                c.rounded(pillX, top + 24, pillW, 30, 15, theme.primary, 48);
                c.text(pillTxt, pillX + (pillW - c.textWidth(pillTxt, 16)) / 2, top + 45, 16, theme.primary, pillW - 12);
                const size_t visible = 10;
                const size_t maxScroll = lines.size() > visible ? lines.size() - visible : 0;
                ui.detailScroll = std::min(ui.detailScroll, maxScroll);
                if (lines.size() > visible)
                    scrollIndicator(c, lines.size(), ui.detailScroll, visible, rowsX + rowsW - 10, top + 82, 370);
                const size_t shownEnd = std::min(lines.size(), ui.detailScroll + visible);
                const int barH = std::max(36, int(shownEnd - ui.detailScroll) * 36);
                leftAccentBar(c, rowsX + 4, top + 82, barH, theme.primary, 180);
                for (size_t i = ui.detailScroll; i < shownEnd; ++i) {
                    const int y = top + 108 + int(i - ui.detailScroll) * 36;
                    if (!lines[i].empty())
                        c.text(lines[i], rowsX + 22, y, 22, White, rowsW - 44);
                }
            } else {
                wrapped(c, "No install notes have been added for this game yet. Add custom steps, backport notes, or warnings from the Playarr web UI on this game's detail page.",
                        rowsX + 12, top + 112, rowsW - 24, 22, 4, Muted);
            }
        } else if (ui.gameTab == 4) {
            const auto rows = ui.detailRows();
            ui.detailScroll = std::min(ui.detailScroll, rows.size() > 9 ? rows.size() - 9 : size_t(0));
            for (size_t i = ui.detailScroll; i < std::min(rows.size(), ui.detailScroll+9); ++i) {
                int y = top+55 + int(i-ui.detailScroll)*43;
                if (i == ui.detailIndex) c.rounded(rowsX, y-28, rowsW, 37, 6, theme.glow, 200);
                c.text((rows[i].key.empty() ? "" : rows[i].key + ": ") + rows[i].value, rowsX+12, y, 22,
                       rows[i].action ? theme.primary : White, rowsW-24);
            }
        } else if (ui.gameTab == 3) {
            c.text("Screenshots & videos", rowsX+12, top+52, 28, White, rowsW-24);
            std::vector<std::string> rows;
            for (size_t i=0; i<game.igdb.screenshots.size(); ++i) rows.push_back("Screenshot " + std::to_string(i+1));
            for (const auto& video:game.igdb.videos) rows.push_back("Video  /  " + video.name);
            if (rows.empty()) c.text("No media available from this server.", rowsX+12, top+112, 23, Muted, rowsW-24);
            else menu(c, rows, ui.gamePackageIndex, rowsX, top+120, rowsW, 54, 6);
        } else {
            const auto packages = ui.gamePackages();
            const bool multiBase = (ui.gameTab == 0 && packages.size() > 1);
            if (ui.gameTab == 0) {
                c.text("SYNOPSIS", rowsX+12, top+45, 20, theme.primary, rowsW-24);
                const auto synopsis = displayDescription(game);
                wrapped(c, synopsis.empty() ? "No synopsis available." : synopsis, rowsX+12, top+82,
                        rowsW-24, 21, multiBase ? 3 : 4, White);
                if (multiBase) {
                    c.text("GENRE", rowsX+12, top+196, 15, theme.primary, 160);
                    c.text(genres.empty() ? "Unknown" : genres, rowsX+12, top+222, 18, White, (rowsW - 40) / 2);
                    c.text("DEVELOPER", rowsX + rowsW / 2, top+196, 15, theme.primary, 180);
                    c.text(game.igdb.developers.empty() ? "Unknown" : joinedNames(game.igdb.developers),
                           rowsX + rowsW / 2, top+222, 18, White, (rowsW - 36) / 2);
                    c.text("AVAILABLE SOURCES (" + std::to_string(packages.size()) + ")  —  SELECT ONE TO DOWNLOAD", rowsX+12, top+264, 16, Gold, rowsW-24);
                } else {
                    c.text("GENRE", rowsX+12, top+247, 17, theme.primary, 180);
                    c.text(genres.empty() ? "Unknown" : genres, rowsX+12, top+278, 22, White, rowsW-24);
                    c.text("DEVELOPER", rowsX+12, top+318, 17, theme.primary, 200);
                    c.text(game.igdb.developers.empty() ? "Unknown" : joinedNames(game.igdb.developers),
                           rowsX+12, top+350, 22, White, rowsW-24);
                }
            } else c.text(ui.gameTab == 1 ? "Available updates" : "Available add-ons", rowsX+12, top+48, 28, White, rowsW-24);
            const int listY = top + (ui.gameTab == 0 ? (multiBase ? 316 : 423) : 120);
            const size_t count = ui.gameTab == 0 ? (multiBase ? 3 : 1) : 6;
            if (packages.empty()) c.text("No packages found on this server.", rowsX+12, listY, 22, Muted, rowsW-24);
            else {
                const size_t start = (ui.gamePackageIndex / count) * count;
                for (size_t i = start; i < std::min(packages.size(), start+count); ++i) {
                    const auto& item = ui.available[packages[i]];
                    const int y = listY + int(i-start)*55;
                    const bool selectedRow = i == ui.gamePackageIndex;
                    uint32_t rowFill = 0x101721;
                    if (focusStyle) {
                        if (selectedRow) c.rectangle(rowsX, y-29, 3, 40, theme.primary);
                        c.rectangle(rowsX+10, y+15, rowsW-20, 1, 0x60656c, 90);
                    } else if (library) {
                        rowFill = selectedRow ? 0x1b2c48 : 0x121c2e;
                        c.rounded(rowsX, y-32, rowsW, 49, 10, rowFill, 240);
                        if (selectedRow) leftAccentBar(c, rowsX, y-32, 49, theme.primary);
                    } else {
                        rowFill = selectedRow ? theme.glow : 0x101721;
                        c.rounded(rowsX, y-32, rowsW, 49, 10, rowFill, 235);
                        if (selectedRow) leftAccentBar(c, rowsX, y-32, 49, theme.primary);
                    }
                    auto contrastText = [](uint32_t bg) -> uint32_t {
                        auto lin = [](double v) { v /= 255.0; return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
                        const double lum = 0.2126 * lin((bg >> 16) & 255) + 0.7152 * lin((bg >> 8) & 255) + 0.0722 * lin(bg & 255);
                        return (lum + 0.05) / 0.05 >= 1.05 / (lum + 0.05) ? 0x0B1220u : 0xFFFFFFu;
                    };
                    std::string badge;
                    const auto* job = findJob(ui.downloads, item.url);
                    if (job && job->stage == QueueStage::Ready) badge = "Downloaded";
                    else if (job && queueActive(job->stage)) badge = "Queued";
                    else if (item.installed) badge = "Installed";
                    else if (newerUpdate(item)) badge = "Newer";
                    else badge = "Available";
                    if (dashboard && badge == "Newer") badge = "* Newer";
                    else if (dashboard && badge == "Downloaded") badge = "+ Ready";
                    const int badgeWidth = 128;
                    const uint32_t badgeBg = selectedRow ? 0x235b78 : 0x213c50;
                    const int badgeX = rowsX + rowsW - badgeWidth - 10;
                    c.rounded(badgeX, y-23, badgeWidth, 31, 6, badgeBg);
                    c.text(badge, badgeX + 10, y-1, 16, selectedRow ? contrastText(badgeBg) : theme.primary, badgeWidth-16);

                    // Per-source speed badge (XX.X MB/s) or Square icon + "Test" prompt right next to status pill.
                    const auto* sp = ui.findSourceSpeed(item);
                    std::string spdTxt;
                    uint32_t spdBg = 0x182738, spdCol = Gold;
                    bool drawSquareIco = false;
                    if (ui.speedTesting) {
                        spdTxt = "Testing...";
                        spdBg = 0x102d47; spdCol = Accent;
                    } else if (sp && sp->mbps > 0.0) {
                        char sb[32];
                        std::snprintf(sb, sizeof(sb), "%.1f MB/s", sp->mbps);
                        spdTxt = sb;
                        spdBg = sp->mbps >= 20.0 ? 0x0c342a : (sp->mbps >= 8.0 ? 0x0b2d4a : 0x332712);
                        spdCol = sp->mbps >= 20.0 ? 0x6ee7b7 : (sp->mbps >= 8.0 ? 0x7dd3fc : Gold);
                    } else {
                        spdTxt = "Test";
                        spdBg = 0x1e2c3e; spdCol = 0xc2d8ee;
                        drawSquareIco = true;
                    }
                    const int icoPad = drawSquareIco ? 18 : 0;
                    const int spdW = std::min(144, c.textWidth(spdTxt, 14) + 22 + icoPad);
                    const int spdX = badgeX - spdW - 8;
                    c.rounded(spdX, y-22, spdW, 29, 14, spdBg, 240);
                    if (drawSquareIco) {
                        c.rounded(spdX + 10, y - 14, 12, 12, 2, 0xf4a5d7, 255);
                        c.rounded(spdX + 12, y - 12, 8, 8, 1, spdBg, 255);
                        c.text(spdTxt, spdX + 27, y - 2, 14, spdCol, spdW - 32);
                    } else {
                        c.text(spdTxt, spdX + (spdW - c.textWidth(spdTxt, 14)) / 2, y-2, 14, spdCol, spdW - 12);
                    }

                    // Source tag pill (local, cloud-feral, cloud-torbox, cloud-<host>).
                    const std::string srcLbl = entrySourceLabel(item);
                    int leftLimit = spdX - rowsX - 24;
                    int textX = rowsX + 14;
                    if (!srcLbl.empty()) {
                        const bool isLoc = lower(srcLbl) == "local";
                        const bool isTb = lower(srcLbl).find("torbox") != std::string::npos;
                        const bool isFr = lower(srcLbl).find("feral") != std::string::npos;
                        const uint32_t sBg = isLoc ? 0x0c342a : (isFr ? 0x0b2d4a : (isTb ? 0x2d1f47 : 0x2c2414));
                        const uint32_t sFg = isLoc ? 0x6ee7b7 : (isFr ? 0x7dd3fc : (isTb ? 0xc4b5fd : Gold));
                        const int sW = std::min(148, c.textWidth(srcLbl, 14) + 20);
                        c.rounded(textX, y-22, sW, 29, 14, sBg, 240);
                        c.text(srcLbl, textX + (sW - c.textWidth(srcLbl, 14)) / 2, y-2, 14, sFg, sW - 10);
                        textX += sW + 10;
                        leftLimit -= (sW + 10);
                    }
                    const std::string rowTitle = (item.version.empty() ? packageKindName(item) : ("v" + item.version)) + "  " + shortSize(item.size);
                    c.text(rowTitle, textX, y-1, 19, contrastText(rowFill), std::max(80, leftLimit));
                }
            }
        }

        const int infoTextX = infoX + (focusStyle ? 10 : 30);
        const int infoTextW = infoW - (focusStyle ? 20 : 60);
        c.text(ui.gameTab < 3 ? "SELECTED PACKAGE" : "GAME INFO", infoTextX, top+48, 20, theme.primary, infoTextW);
        if (ui.gameTab < 3) {
            const auto packages = ui.gamePackages();
            if (!packages.empty()) {
                const auto& item=ui.available[packages[std::min(ui.gamePackageIndex,packages.size()-1)]];
                c.text(packageKindName(item), infoTextX, top+104, 30, White, infoTextW);
                const auto local = std::find_if(ui.installed.begin(), ui.installed.end(), [&](const Entry& e) { return e.titleId == item.titleId; });
                const auto installedVersion = local == ui.installed.end() || local->version.empty() ? std::string("Not installed") : local->version;
                c.text("Installed  " + installedVersion + "   >   " + (item.version.empty() ? "Unknown" : item.version), infoTextX, top+158, 21, Muted, infoTextW);
                const auto destination = ui.selectedDrive();
                const auto& drive = destination == InstallDestination::External ? ui.storage.external : ui.storage.internal;
                const auto free = ui.storageChecked && drive.available && drive.sizeKnown ?
                    shortSize(drive.freeBytes) + (destination == InstallDestination::External ? " free (external)" : " free (internal)") :
                    std::string("free space unknown");
                c.text(shortSize(item.size) + "  /  " + free, infoTextX, top+205, 21, White, infoTextW);
                const int barY = top+218, barWidth = infoTextW;
                const bool known = ui.storageChecked && drive.available && drive.sizeKnown && item.size;
                const double ratio = known && drive.freeBytes ? std::min(1.0, double(item.size)/double(drive.freeBytes)) : 0;
                if (library) {
                    for (int segment=0; segment<12; ++segment)
                        c.rectangle(infoTextX+segment*(barWidth/12), barY, barWidth/12-3, 6,
                                    known && double(segment)/12 < ratio ? theme.primary : 0x334456);
                } else {
                    c.rounded(infoTextX, barY, barWidth, 6, 3, 0x334456);
                    if (known) c.rounded(infoTextX, barY, std::max(3,int(barWidth*ratio)), 6, 3, theme.primary);
                }
                if (!item.minFirmware.empty()) c.text("Min FW  " + item.minFirmware, infoTextX, top+249, 21, Muted, infoTextW);
                const std::string selSrc = entrySourceLabel(item);
                const auto* selSpd = ui.findSourceSpeed(item);
                if (!selSrc.empty()) {
                    c.text("Source  " + selSrc, infoTextX, top+282, 20, Gold, infoTextW);
                }
                if (selSpd && selSpd->mbps > 0.0) {
                    char sb[64];
                    std::snprintf(sb, sizeof(sb), "Speed  %.1f MB/s", selSpd->mbps);
                    c.text(sb, infoTextX, top+314, 20, selSpd->mbps >= 20.0 ? 0x6ee7b7 : (selSpd->mbps >= 8.0 ? Accent : Gold), infoTextW);
                } else {
                    c.text("Speed  not tested (Square)", infoTextX, top+314, 18, Muted, infoTextW);
                }
                c.text(packageStatus(item), infoTextX, top+346, 20, theme.primary, infoTextW);
                const auto check=installationRequirements(item,ui.installed);
                if (!check.blockers.empty()) wrapped(c, check.blockers.front(), infoTextX, top+376, infoTextW, 18, 1, White);
                const int buttonY = top+405;
                const auto buttonColor = check.blockers.empty() ? theme.primary : 0x384957;
                c.rounded(infoTextX, buttonY, infoTextW, 62, focusStyle ? 10 : 31, buttonColor);
                const auto labelColor = check.blockers.empty() ? theme.onPrimary : White;
                for (int d=0; d<18; ++d) {
                    c.rectangle(infoTextX+23+d, buttonY+22+d, 2, 2, labelColor);
                    c.rectangle(infoTextX+23+d, buttonY+39-d, 2, 2, labelColor);
                }
                c.text(check.blockers.empty() ? (library ? "QUEUE INSTALL" : "Review & add to queue") : "Requirements not met",
                       infoTextX+60, buttonY+40, 20, labelColor, infoTextW-72);
            }
        } else {
            c.text(ratingText(game), infoTextX, top+105, 25, White, infoTextW);
            c.text("Release  " + (game.igdb.releaseDate.empty() ? std::string("Unknown") : game.igdb.releaseDate), infoTextX, top+160, 22, Muted, infoTextW);
            c.text(playerCountText(game), infoTextX, top+210, 22, Muted, infoTextW);
            if (ui.gameTab == 3 && ui.gamePackageIndex < game.igdb.screenshots.size()) {
                Entry image; image.coverUrl=game.igdb.screenshots[ui.gamePackageIndex].url;
                const auto shot=artwork.request(image, true);
                if (shot) c.image(*shot, infoTextX, top+245, infoTextW, 190, 255, true);
            } else if (ui.gameTab == 3 && !game.igdb.videos.empty()) {
                const size_t vi = ui.gamePackageIndex - game.igdb.screenshots.size();
                if (vi < game.igdb.videos.size()) {
                    const auto& vid = game.igdb.videos[vi];
                    const std::string low = lower(vid.name);
                    std::string vtype = "VIDEO";
                    if (low.find("walkthrough") != std::string::npos) vtype = "WALKTHROUGH";
                    else if (low.find("gameplay") != std::string::npos) vtype = "GAMEPLAY";
                    else if (low.find("teaser") != std::string::npos) vtype = "TEASER";
                    else if (low.find("trailer") != std::string::npos) vtype = "TRAILER";
                    else if (low.find("review") != std::string::npos) vtype = "REVIEW";
                    c.rounded(infoTextX, top+250, 148, 28, 14, Blue, 220);
                    c.text(vtype, infoTextX + 14, top+270, 14, White, 124);
                    c.text(vid.name, infoTextX, top+308, 20, White, infoTextW);
                    c.text("YouTube  •  Press X for Video Modal", infoTextX, top+342, 16, Accent, infoTextW);
                    c.text(vid.url, infoTextX, top+374, 14, Muted, infoTextW);
                }
            } else if (ui.gameTab == 5) {
                const auto lines = ui.installNoteLines(54);
                c.text(lines.empty() ? "No notes attached" : std::to_string(lines.size()) + (lines.size() == 1 ? " line" : " lines"), infoTextX, top+262, 22, Accent, infoTextW);
                if (lines.size() > 10)
                    c.text("Use Up / Down to scroll", infoTextX, top+302, 20, Muted, infoTextW);
            }
        }
        c.text(ui.featureNotice, 75, 930, 21, Accent, 1750);
        if (ui.settings.debugMode && ui.gameTab == 3 && !ui.videoDebugLogs.empty()) {
            const int tx = 260, ty = 190, tw = 1400, th = 690;
            c.rounded(tx, ty, tw, th, 14, 0x070a10, 246);
            c.rounded(tx + 12, ty + 10, tw - 24, 42, 9, 0x101828, 255);
            leftAccentBar(c, tx, ty, th, Accent, 180);
            c.text("VIDEO DEBUG CONSOLE  (L2 / R2 scroll  •  Disable Debug mode in Settings to hide)", tx + 26, ty + 37, 18, Accent, tw - 52);
            const size_t maxLines = 18;
            const size_t start = std::min(ui.videoDebugScroll, ui.videoDebugLogs.size() > maxLines ? ui.videoDebugLogs.size() - maxLines : 0);
            for (size_t i = start; i < std::min(start + maxLines, ui.videoDebugLogs.size()); ++i) {
                const auto& line = ui.videoDebugLogs[i];
                const uint32_t col = line.find("[error]") != std::string::npos || line.find("[exception]") != std::string::npos ? 0xff6b6b :
                                     line.find("[ok]") != std::string::npos ? 0x4ade80 : 0xd6e2f0;
                c.text(line, tx + 20, ty + 78 + int(i - start) * 32, 17, col, tw - 40);
            }
        }
        c.rectangle(70, 965, 1780, 1, library ? theme.border : 0x638aad, 100);
        if (dashboard) c.rounded(65, 980, 1780, 72, 30, 0x0d1017, 245);
        const bool hasTrailer = !game.igdb.videos.empty() && !(ui.settings.debugMode && ui.gameTab == 3 && !ui.videoDebugLogs.empty());
        const char* crossHint = ui.gameTab == 3 ? "Open media" : ui.gameTab == 4 ? "Expand" : "Install selected";
        if (ui.gameTab == 5) {
            int hx = 75;
            if (ui.installNoteLines(54).size() > 10) {
                c.rounded(hx, 995, 76, 30, 6, 0x1a2c44, 230);
                c.text("Up/Dn", hx + 11, 1017, 16, White, 60);
                c.text("Scroll", hx + 86, 1020, 23, White);
                hx += 86 + c.textWidth("Scroll", 23) + 32;
            }
            if (hasTrailer)
                hints(c, hx, 1020, {{Button::Triangle,"Queue"}, {Button::R2,"Trailer"}, {Button::Circle,"Back"}, {Button::L1,"Tabs"}}, 23);
            else
                hints(c, hx, 1020, {{Button::Triangle,"Queue"}, {Button::Circle,"Back"}, {Button::L1,"Tabs"}}, 23);
        } else if (hasTrailer) {
            if (ui.gameTab < 3)
                hints(c, 75, 1020, {{Button::Cross, crossHint}, {Button::Square, "Speed test"}, {Button::Triangle,"Queue"}, {Button::R2,"Trailer"}, {Button::Circle,"Back"}, {Button::L1,"Tabs"}}, 21);
            else
                hints(c, 75, 1020, {{Button::Cross, crossHint}, {Button::Triangle,"Queue"}, {Button::R2,"Trailer"}, {Button::Circle,"Back"}, {Button::L1,"Tabs"}}, 23);
        } else {
            if (ui.gameTab < 3)
                hints(c, 75, 1020, {{Button::Cross, crossHint}, {Button::Square, "Speed test"}, {Button::Triangle,"Queue"}, {Button::Circle,"Back"}, {Button::L1,"Tabs"}}, 21);
            else
                hints(c, 75, 1020, {{Button::Cross, crossHint}, {Button::Triangle,"Queue"}, {Button::Circle,"Back"}, {Button::L1,"Tabs"}}, 23);
        }
        return;
    }
    if (ui.settings.layout == Layout::Summary && selected) {
        auto backgroundEntry = backdropArtwork(*selected);
        std::string key = artworkKey(backgroundEntry);
        auto image = artwork.request(backgroundEntry, false);
        if (key != backgroundKey || (image && image != backgroundSource)) {
            previousBackground = currentBackground;
            backgroundSource = image;
            currentBackground = image ? softened(*image) : nullptr;
            backgroundKey = key;
            backgroundChanged = time;
        }
        unsigned alpha = ui.settings.animations ? std::min(255.0, std::max(0.0, (time - backgroundChanged) * 650)) : 255;
        if (previousBackground && previousBackground != currentBackground && alpha < 255)
            c.image(*previousBackground, 0, 0, Canvas::Width, Canvas::Height, 48 * (255 - alpha) / 255, true);
        if (currentBackground && alpha > 0)
            c.image(*currentBackground, 0, 0, Canvas::Width, Canvas::Height, 48 * alpha / 255, true);
    }
    {
        // Larger clean transparent Playarr emblem framed by a bold, softly rounded 4-color spinning diamond ring
        // following the curve of the Draco serpent (Dacian Gold / Light Blue / Dark Gray / Crisp White).
        const int bx = 34, by = 18, bw = 114, bh = 114;
        drawLogoRing(c, bx + bw * 0.5f, by + bh * 0.5f, 64.0f, 20.5f, 5.0f, ui.settings.animations ? time : 0.0);
        c.image(*(playarrIcon ? playarrIcon : placeholder), bx, by, bw, bh, 255, false);
    }
    c.text("Playarr", 176, 92, 44, White);
    c.text(PSGI_VERSION, 344, 126, 18, Gold);
    if (!ui.settings.activeProfile.empty()) c.text("Server: "+ui.settings.activeProfile,580,127,18,Accent,760);

    // Top-right status cluster above the subtle header line (y=151):
    // Row 1: Count pill (e.g. 60 pkgs / 24 titles) + Console Link status pill
    // Row 2: Free / Total HDD text + clean HDD free-space progress bar
    {
        const std::string countLabel = ui.homeDashboard
            ? std::to_string(ui.available.size()) + " pkgs"
            : std::to_string(ui.shownGames()) + (ui.shownGames() == 1 ? " title" : " titles");
        const int linkPillW = ui.consoleLinked ? 124 : 148;
        const int linkPillX = 1862 - linkPillW;
        const int linkPillY = 42;
        const uint32_t linkCol = ui.consoleLinked ? 0x34d399u : 0xf87171u;
        c.rounded(linkPillX, linkPillY, linkPillW, 32, 16, ui.consoleLinked ? 0x0c2e26 : 0x2d161b, 235);
        c.rounded(linkPillX + 12, linkPillY + 11, 10, 10, 5, linkCol, 255);
        c.text(ui.consoleLinked ? "Linked" : "Not linked", linkPillX + 29, linkPillY + 22, 16, ui.consoleLinked ? 0x86efac : 0xfca5a5, linkPillW - 36);

        const int cntW = c.textWidth(countLabel, 17) + 30;
        const int cntX = linkPillX - cntW - 12;
        c.rounded(cntX, linkPillY, cntW, 32, 16, 0x102842, 225);
        c.text(countLabel, cntX + 15, linkPillY + 22, 17, Accent, cntW - 20);

        const int barW = 336, barX = 1862 - barW, barY = 100;
        const uint64_t totalDisk = ui.totalBytes ? ui.totalBytes : (ui.storage.internal.totalBytes ? ui.storage.internal.totalBytes : 0);
        const std::string diskTxt = ui.freeBytes
            ? (totalDisk ? (shortSize(ui.freeBytes) + " free / " + shortSize(totalDisk)) : (shortSize(ui.freeBytes) + " free"))
            : "Checking HDD...";
        const int dtw = c.textWidth(diskTxt, 17);
        c.text(diskTxt, 1862 - dtw, 92, 17, White, barW);
        c.rounded(barX, barY, barW, 8, 4, 0x172b42, 240);
        if (ui.freeBytes && totalDisk) {
            const double freeRatio = std::clamp(double(ui.freeBytes) / double(totalDisk), 0.0, 1.0);
            const uint32_t barCol = freeRatio < 0.10 ? 0xf87171u : (freeRatio < 0.25 ? 0xfbbf24u : Accent);
            c.rounded(barX, barY, std::max(8, int(barW * freeRatio)), 8, 4, barCol, 245);
        } else if (ui.freeBytes) {
            c.rounded(barX, barY, int(barW * 0.5), 8, 4, Accent, 180);
        }
        // Always-visible TV-readable live FPS pill directly beneath the HDD free-space bar (regardless of Debug Mode).
        const std::string fpsTxt = ui.fps > 0.5f ? (std::to_string(int(ui.fps + 0.5f)) + " FPS") : "-- FPS";
        const uint32_t fpsCol = ui.fps >= 45.0f ? 0x34d399u : (ui.fps >= 25.0f ? Accent : (ui.fps >= 15.0f ? Gold : 0xf87171u));
        const int fw = c.textWidth(fpsTxt, 16) + 34;
        const int fx = 1862 - fw, fy = 114;
        c.rounded(fx, fy, fw, 24, 12, 0x0a1728, 240);
        c.rounded(fx + 10, fy + 8, 8, 8, 4, ui.fps > 0.5f ? fpsCol : Muted, 255);
        c.boldText(fpsTxt, fx + 24, fy + 17, 16, ui.fps > 0.5f ? fpsCol : Muted, fw - 28);
        if (ui.settings.debugMode) {
            char pbuf[64];
            std::snprintf(pbuf, sizeof(pbuf), "b:%.0f u:%.0f p:%.0fms", ui.profBgMs, ui.profUiMs, ui.profPresMs);
            const int pw = c.textWidth(pbuf, 13) + 16;
            c.text(pbuf, fx - pw - 6, fy + 16, 13, Muted, pw);
        }
    }
    c.rectangle(54, 151, 1812, 1, 0x638aad, 65);

    const auto sidebarRows=ui.sidebarRows();
    const auto active=ui.sidebar ? std::min(ui.sidebarIndex,sidebarRows.size()-1) : ui.activeSidebarIndex();
    const size_t sidebarStart=active/9*9;
    for(size_t i=sidebarStart;i<std::min(sidebarStart+9,sidebarRows.size());++i) {
        const bool focus=i==active, genre=!sidebarRows[i].genre.empty();
        const int y=206+int(i-sidebarStart)*57;
        if(focus) {
            c.rounded(56,y-35,262,50,12,ui.sidebar ? Blue : Panel,210);
            leftAccentBar(c, 56, y - 35, 50, Accent, ui.sidebar ? 245 : 150);
        }
        c.text(sidebarRows[i].name,genre ? 94 : 78,y,genre ? 22 : 27,focus ? White : Muted,genre ? 197 : 220);
    }
    scrollIndicator(c,sidebarRows.size(),sidebarStart,9,311,172,560);
    const bool onAvailableList = !ui.homeDashboard && ui.library == Library::Available && !ui.updatesOnly && !ui.serverFavoritesOnly;
    c.text(ui.homeDashboard ? tr(ui.settings.language, "Dashboard", "Dashboard") : ui.library == Library::Installed ? tr(ui.settings.language, "Installed games", "Installed games") : ui.updatesOnly ? tr(ui.settings.language, "Updates / DLC", "Updates / DLC") : ui.serverFavoritesOnly ? tr(ui.settings.language, "Server favorites", "Server favorites") : tr(ui.settings.language, "Available games", "Available games"), 368, 206, 32, White);
    if (onAvailableList) {
        auto chip = [&](int x, const std::string& label, bool active) -> int {
            const int cw = c.textWidth(label, 16) + 28;
            c.rounded(x, 178, cw, 34, 17, active ? 0x144166 : 0x0d253d, 235);
            c.text(label, x + 14, 201, 16, active ? Accent : Muted, cw - 20);
            return x + cw + 10;
        };
        int cx = 668;
        cx = chip(cx, "Source: " + (ui.remoteSource.empty() ? "All" : ui.remoteSource), !ui.remoteSource.empty());
        cx = chip(cx, "Genre: " + (ui.remoteGenre.empty() ? "All" : ui.remoteGenre), !ui.remoteGenre.empty());
        cx = chip(cx, "Sort: " + sortName(ui.settings.sort) + (ui.settings.descending ? " v" : " ^"), ui.settings.sort != SortField::Name || ui.settings.descending);
        cx = chip(cx, ui.settings.notInstalledOnly ? "Not installed" : "All pkgs", ui.settings.notInstalledOnly);
        cx = chip(cx, layoutName(ui.settings.layout), ui.settings.layout != Layout::Tiles);
        if (cx < 1680) (void)chip(cx, "Options: Filters", true);
    } else {
        c.text(ui.homeDashboard ? tr(ui.settings.language, "Featured & Top Genres", "Featured & Top Genres") : ui.filterDescription(), 750, 205, 20, Accent, 1080);
    }
    if (ui.bulkMode) c.text("SELECTING: " + std::to_string(ui.markedTitles.size()) + " games", 75, 665, 21, Accent, 250);

    if (ui.homeDashboard) {
        const auto banner = ui.dashboardBannerGames(12);
        const bool bannerFocus = !ui.sidebar && !ui.dashboardOnCategories;
        if (!banner.empty()) {
            const size_t idx = ui.bannerIndex % banner.size();
            const auto& g = ui.available[banner[idx]];
            const auto [updCount, dlcCount] = ui.relatedPackageCounts(g.titleId);
            c.rounded(366, 228, 1492, 298, 18, Panel, 188);
            if (bannerFocus) leftAccentBar(c, 366, 228, 298, Accent);
            auto img = artwork.request(coverArtwork(g), bannerFocus, false);
            if (!img) img = artwork.request(g, bannerFocus);
            c.imageRounded(*(img ? img : placeholder), 392, 252, 230, 246, 14);
            c.rounded(648, 250, 206, 30, 15, Gold, 42);
            c.text("FEATURED  " + std::to_string(idx + 1) + " / " + std::to_string(banner.size()), 664, 271, 15, Gold, 180);
            const auto gGenres = displayCategories(g);
            if (!gGenres.empty()) {
                c.rounded(866, 250, 220, 30, 15, 0x0d2847, 235);
                c.text(gGenres.front(), 882, 271, 15, Accent, 190);
            }
            c.text("◄ / ► Slide  •  X Open  •  □ Details", 1468, 271, 17, Accent, 370);
            c.scrollingText(g.name, 648, 330, 38, White, 1180, textTime, bannerFocus && ui.settings.animations);
            std::string meta = g.titleId.empty() ? "Homebrew" : g.titleId;
            if (g.size) meta += "  •  " + shortSize(g.size);
            if (!g.version.empty()) meta += "  •  v" + g.version;
            if (updCount) meta += "  •  " + std::to_string(updCount) + (updCount == 1 ? " Update" : " Updates");
            if (dlcCount) meta += "  •  " + std::to_string(dlcCount) + " DLC";
            c.text(meta, 648, 370, 20, Muted, 1180);
            stars(c, unsigned(std::round(displayRating(g))), 648, 390, 22);
            auto desc = displayDescription(g);
            for (auto& ch : desc) if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
            if (!desc.empty()) c.text(desc, 648, 456, 20, Muted, 1160);
            // Slide dots
            const int dotsX = 648;
            for (size_t d = 0; d < banner.size(); ++d) {
                const bool activeDot = (d == idx);
                c.rounded(dotsX + int(d) * 20, 488, activeDot ? 16 : 8, 8, 4, activeDot ? Accent : 0x455a73, activeDot ? 255 : 180);
            }
            // Subtle auto-advance progress bar along bottom of slider card
            const int barX = 392, barW = 1440, barY = 516;
            c.rounded(barX, barY, barW, 4, 2, 0xffffff, 28);
            if (banner.size() > 1) {
                const double progress = std::clamp(ui.bannerTimer / Ui::BannerInterval, 0.0, 1.0);
                const int fillW = std::max(6, int(barW * progress));
                c.rounded(barX, barY, fillW, 4, 2, Accent, 210);
            }
        } else {
            c.rounded(366, 228, 1492, 298, 18, Panel, 210);
            c.text(ui.loading ? "Loading catalog..." : "No available games loaded yet", 850, 365, 30, White, 600);
            c.text("Open Settings to configure your Playarr server URL.", 790, 412, 21, Muted, 720);
        }

        const auto topCats = ui.dashboardTopCategories(4, 4);
        if (!topCats.empty()) {
            c.text(tr(ui.settings.language, "TOP GENRES", "TOP GENRES"), 368, 558, 18, Gold, 400);
            for (size_t ci = 0; ci < topCats.size(); ++ci) {
                const auto& [cat, list] = topCats[ci];
                const int cx = 366 + int(ci) * 377;
                const bool catFocus = !ui.sidebar && ui.dashboardOnCategories && ui.dashboardCatIndex == ci;
                c.rounded(cx, 576, 360, 350, 14, Panel, 188);
                if (catFocus) leftAccentBar(c, cx, 576, 350, Accent);
                c.text(trTaxonomy(ui.settings.language, cat), cx + 18, 610, 22, White, 250);
                c.rounded(cx + 286, 588, 56, 28, 14, Blue, 210);
                c.text(std::to_string(list.size()), cx + 306, 608, 15, White, 30);
                c.rectangle(cx + 16, 626, 328, 1, 0x638aad, 60);
                for (size_t gi = 0; gi < list.size(); ++gi) {
                    const auto& g = ui.available[list[gi]];
                    const auto [u, d] = ui.relatedPackageCounts(g.titleId);
                    const int gy = 656 + int(gi) * 66;
                    const bool rowFocus = catFocus && ui.dashboardCatItem == gi;
                    if (rowFocus) {
                        c.rounded(cx + 10, gy - 20, 340, 58, 8, 0x18416b, 235);
                        leftAccentBar(c, cx + 10, gy - 20, 58, Accent);
                    }
                    c.text(g.name, cx + 20, gy + 2, 18, White, 320);
                    std::string sub = (g.size ? shortSize(g.size) : "PKG");
                    if (u) sub += " • " + std::to_string(u) + "U";
                    if (d) sub += " • " + std::to_string(d) + "D";
                    c.text(sub, cx + 20, gy + 27, 14, rowFocus ? White : Muted, 185);
                    stars(c, unsigned(std::round(displayRating(g))), cx + 220, gy + 12, 14);
                }
            }
        }
    } else if (ui.visible.empty()) {
        c.image(*placeholder, 1020, 365, 140, 140, 180);
        c.text(!ui.filterDescription().empty() || !ui.query.empty() ? "No games match this view" : ui.library == Library::Installed ? "No installed games found" : ui.updatesOnly ? "No updates or DLC found" : ui.serverFavoritesOnly ? "No server favorites match this view" : "Your remote library belongs here", 700, 585, 34, White, 1100);
        c.text(!ui.filterDescription().empty() ? "Options > Browse local categories or tags > All games clears local filters." : !ui.query.empty() ? "Options > Search lets you change or clear your search." : ui.library == Library::Installed ? "Refresh the library in Options, or browse Available." : ui.updatesOnly ? "Refresh the catalog to load updates and DLC. Install the matching base game first." : ui.serverFavoritesOnly ? "Check Available or refresh the server catalog for new favorites." : "Open Settings in the sidebar and enter your Games JSON URL.", 610, 641, 26, Muted, 1220);
        if (ui.loading) c.text("Loading...", 1020, 702, 25, Accent);
    } else if (ui.settings.layout == Layout::Tiles) {
        auto tagYear = [](const Entry& e) -> std::string {
            const std::string& src = !e.igdb.releaseDate.empty() ? e.igdb.releaseDate : e.release;
            for (size_t i = 0; i + 4 <= src.size(); ++i) {
                if ((src[i] == '1' || src[i] == '2') && src[i+1] >= '0' && src[i+1] <= '9' &&
                    src[i+2] >= '0' && src[i+2] <= '9' && src[i+3] >= '0' && src[i+3] <= '9') {
                    return src.substr(i, 4);
                }
            }
            return {};
        };
        auto tagAdded = [](const Entry& e) -> std::string {
            if (!e.firstSeenInstalled) return {};
            const time_t t = static_cast<time_t>(e.firstSeenInstalled);
            struct tm buf{};
            if (!gmtime_r(&t, &buf)) return {};
            char out[40];
            std::snprintf(out, sizeof(out), "%04d-%02d-%02d", buf.tm_year + 1900, buf.tm_mon + 1, buf.tm_mday);
            return out;
        };
        const auto& rows = ui.tileRows();
        size_t rowIndex = ui.tileRowIndex();
        size_t begin = rowIndex / 2 * 2;
        constexpr int cardW = 355, cardH = 324, cardGapX = 24, cardGapY = 20, artH = 192;
        for (size_t r = begin; r < std::min(begin + 2, rows.size()); ++r) {
            int y = 236 + int(r - begin) * (cardH + cardGapY);
            if (!rows[r].group.empty()) c.text(rows[r].group, 370, y - 10, 19, Accent, 1200);
            for (size_t col = 0; col < rows[r].items.size(); ++col) {
                size_t position = rows[r].items[col];
                const auto& entry = ui.entries()[ui.visible[position].index];
                int x = 366 + int(col) * (cardW + cardGapX);
                bool focus = position == ui.position() && !ui.sidebar;
                const uint32_t cardBg = focus ? 0x142b47 : 0x0a1524;
                const uint8_t cardAlpha = focus ? 214 : 186;
                // Modern elevated card with subtle transparency; skip blending pixels hidden behind opaque cover
                auto image = artwork.request(coverArtwork(entry, true), focus, false);
                if (!image) image = artwork.request(entry, focus, false);
                const Image& cov = *(image ? image : placeholder);
                const bool covOpaque = !cov.pixels.empty() &&
                    (cov.pixels.front() >> 24) == 255 &&
                    (cov.pixels[cov.pixels.size() / 2] >> 24) == 255 &&
                    (cov.pixels.back() >> 24) == 255;
                if (covOpaque)
                    c.roundedWithHole(x, y, cardW, cardH, 16, cardBg, cardAlpha, x + 20, y + 20, cardW - 40, artH - 28);
                else
                    c.rounded(x, y, cardW, cardH, 16, cardBg, cardAlpha);
                c.imageRounded(cov, x + 6, y + 6, cardW - 12, artH, 12, 255, true);
                // Soft bottom scrim flush with artwork bottom; single outer card fill avoids double-alpha seams
                c.rounded(x + 6, y + artH - 36, cardW - 12, 42, 0, 0x06111e, 150);
                if (focus) leftAccentBar(c, x, y + 14, cardH - 28, Accent);

                if (!state(entry).empty()) {
                    const std::string stTxt = ui.updatesOnly ? packageKindName(entry) + " / v" + entry.version : state(entry);
                    const int sw = std::min(cardW - 28, c.textWidth(stTxt, 14) + 22);
                    const bool isInst = state(entry) == "Installed";
                    c.rounded(x + 14, y + 14, sw, 26, 13, isInst ? 0x0d3a2d : 0x09243d, 232);
                    c.text(stTxt, x + 25, y + 32, 14, isInst ? 0x6ee7b7 : Accent, sw - 16);
                }
                const std::string yr = tagYear(entry), ad = tagAdded(entry);
                if (!yr.empty() || !ad.empty()) {
                    int tx = x + 14;
                    if (!yr.empty()) {
                        c.rounded(tx, y + artH - 28, 54, 22, 6, 0x0a2447, 232);
                        c.text(yr, tx + 9, y + artH - 12, 13, White, 42);
                        tx += 60;
                    }
                    if (!ad.empty()) {
                        c.rounded(tx, y + artH - 28, 92, 22, 6, 0x0f3829, 232);
                        c.text(ad, tx + 8, y + artH - 12, 13, 0xa7f3d0, 78);
                    }
                }
                // Source tag pill(s) on right side of cover scrim (local prioritized first so it never clips).
                {
                    const auto srcTags = ui.entrySourceLabels(entry);
                    const size_t maxTags = std::min<size_t>(2, srcTags.size());
                    std::vector<std::string> shownTags(srcTags.begin(), srcTags.begin() + maxTags);
                    if (srcTags.size() > 2) shownTags.push_back("+" + std::to_string(srcTags.size() - 2));
                    int sxRight = x + cardW - 14;
                    for (size_t ri = shownTags.size(); ri-- > 0;) {
                        const auto& sTag = shownTags[ri];
                        const bool isMore = (!sTag.empty() && sTag[0] == '+');
                        const bool isLoc = lower(sTag) == "local";
                        const bool isTb = lower(sTag).find("torbox") != std::string::npos;
                        const bool isFr = lower(sTag).find("feral") != std::string::npos;
                        const uint32_t sBg = isMore ? 0x162436 : (isLoc ? 0x0c342a : (isFr ? 0x0b2d4a : (isTb ? 0x2d1f47 : 0x2c2414)));
                        const uint32_t sFg = isMore ? Muted : (isLoc ? 0x6ee7b7 : (isFr ? 0x7dd3fc : (isTb ? 0xc4b5fd : Gold)));
                        const int fs = isMore ? 11 : 12;
                        const int sw = std::min(122, c.textWidth(sTag, fs) + (isMore ? 12 : 16));
                        if (sxRight - sw < x + 130 && ri > 0) continue;
                        const int sx = sxRight - sw;
                        c.rounded(sx, y + artH - 28, sw, 22, 6, sBg, 236);
                        c.text(sTag, sx + (sw - c.textWidth(sTag, fs)) / 2, y + artH - 12, fs, sFg, sw - 6);
                        sxRight = sx - 5;
                    }
                }
                c.boldText(entry.name, x + 16, y + artH + 34, 22, White, cardW - 32);
                const std::string catTxt = displayCategories(entry).empty() ? "Uncategorized" : joinedNames(displayCategories(entry));
                c.scrollingText(catTxt, x + 16, y + artH + 60, 16, Gold, cardW - 32, textTime, focus && ui.settings.animations);
                // Bottom divider & clean Size / Rating footer row
                c.rectangle(x + 16, y + artH + 78, cardW - 32, 1, 0x638aad, 45);
                c.text(shortSize(ui.library == Library::Installed ? entry.installedSize : entry.size), x + 16, y + artH + 111, 19, focus ? White : Muted, 160);
                stars(c, unsigned(std::round(displayRating(entry))), x + cardW - 126, y + artH + 94, 17);
                if (!entry.rating && entry.igdb.userRatingKnown)
                    c.text("IGDB", x + cardW - 172, y + artH + 110, 12, Muted, 42);
                if (ui.bulkMode && ui.markedTitles.count(entry.titleId)) {
                    c.rounded(x + cardW - 102, y + 14, 88, 26, 13, Blue, 240);
                    c.text("Selected", x + cardW - 92, y + 32, 14, White, 72);
                }
            }
        }
        c.text("Page " + std::to_string(begin / 2 + 1) + " / " + std::to_string((rows.size() + 1) / 2), 1670, 948, 18, Muted, 180);
    } else {
        // A compact list leaves a large selected-game preview on the right.
        size_t begin = ui.position() / 8 * 8;
        for (size_t i = begin; i < std::min(begin + 8, ui.visible.size()); ++i) {
            const auto& entry = ui.entries()[ui.visible[i].index];
            int y = 266 + (i - begin) * 82;
            bool focus = i == ui.position() && !ui.sidebar;
            if (focus) c.rounded(361, y - 24, 926, 76, 9, Blue, 190);
            auto image = artwork.request(coverArtwork(entry, true), false);
            if (!image) image = artwork.request(entry, false);
            c.image(*(image ? image : placeholder), 374, y - 17, 58, 58);
            c.text(entry.name, 450, y + 3, 25, White, 645);
            std::string meta = entry.titleId + (entry.region.empty() ? "" : "  " + entry.region) + (ui.visible[i].group.empty() ? "" : "  /  " + ui.visible[i].group);
            if (!state(entry).empty()) meta += "  /  " + (ui.updatesOnly ? packageKindName(entry) + " / v" + entry.version : state(entry));
            const auto srcLbls = ui.entrySourceLabels(entry);
            if (!srcLbls.empty()) {
                meta += "  /  [" + joinedNames(srcLbls) + "]";
            }
            const std::string& rSrc = !entry.igdb.releaseDate.empty() ? entry.igdb.releaseDate : entry.release;
            if (rSrc.size() >= 4) meta += "  /  [" + rSrc.substr(0, 4) + "]";
            if (entry.firstSeenInstalled) {
                const time_t t = static_cast<time_t>(entry.firstSeenInstalled);
                struct tm buf{};
                if (gmtime_r(&t, &buf)) {
                    char out[48];
                    std::snprintf(out, sizeof(out), "  /  [+%04d-%02d-%02d]", buf.tm_year + 1900, buf.tm_mon + 1, buf.tm_mday);
                    meta += out;
                }
            }
            c.scrollingText(displayCategories(entry).empty() ? "Uncategorized" : joinedNames(displayCategories(entry)),451,y+26,17,Accent,640,textTime,focus&&ui.settings.animations);
            c.text(meta, 451, y + 46, 15, Muted, 640);
            c.text(shortSize(ui.library == Library::Installed ? entry.installedSize : entry.size), 1110, y + 13, 21, Muted, 165);
            stars(c, unsigned(std::round(displayRating(entry))), 1110, y + 25, 17);
            if(!entry.rating&&entry.igdb.userRatingKnown)c.text("IGDB",1230,y+41,12,Muted,45);
            if (ui.bulkMode && ui.markedTitles.count(entry.titleId)) c.text("[Selected]", 1008, y + 45, 15, Accent, 95);
        }
        if (selected) {
            auto image = artwork.request(coverArtwork(*selected), true, false);
            if (!image) image = artwork.request(*selected, true, false);
            c.rounded(1340, 252, 514, 622, 16, Panel, 180);
            c.image(*(image ? image : placeholder), 1366, 279, 462, 400);
            c.text(selected->name, 1372, 732, 30, White, 452);
            c.scrollingText(displayCategories(*selected).empty() ? "Uncategorized" : joinedNames(displayCategories(*selected)),1373,763,18,Accent,452,textTime,!ui.sidebar&&ui.settings.animations);
            c.text(shortSize(ui.library == Library::Installed ? selected->installedSize : selected->size), 1373, 800, 24, Accent, 450);
            c.text(ui.updatesOnly ? packageKindName(*selected) + " / v" + selected->version : state(*selected), 1373, 831, 20, Muted, 450);
            stars(c, unsigned(std::round(displayRating(*selected))), 1373, 845, 20);
            if(!selected->rating&&selected->igdb.userRatingKnown)c.text("IGDB users",1500,862,16,Muted,170);
        }
    }
    if (!ui.homeDashboard && selected) {
        auto description = displayDescription(*selected);
        for (auto& c : description) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (!description.empty()) c.text(description, 368, 946, 21, Muted, 1250);
    }
    c.rectangle(54, 964, 1812, 1, 0x638aad, 65);
    c.text(ui.librarySummary(), 70, 1000, 22, White, 620);
    hints(c, 70, 1045, {{Button::Cross, ui.bulkMode ? "Mark game" : "Open"},
        {Button::Square, ui.sidebar ? "Jump to letter" : "Details"}, {Button::Triangle, "Actions"},
        {Button::Options, onAvailableList ? "Filters" : "Actions"},
        {Button::Circle, ui.bulkMode ? "End selection" : "Back (L1+O Exit)"}, {Button::L1, "Navigate"}, {Button::L2, "Page"}}, 22);

    if (ui.filterDrawer && ui.screen == Screen::Dashboard) {
        c.rectangle(0, 0, 1360, 1080, 0x020a14, 155);
        c.rounded(1352, 0, 568, 1080, 0, 0x0a1320, 248);
        c.rectangle(1352, 0, 2, 1080, Accent, 190);
        c.boldText("Filters & View", 1392, 86, 34, White, 480);
        const std::string cnt = std::to_string(ui.shownGames()) + (ui.shownGames() == 1 ? " game matches" : " games match");
        c.text(cnt, 1392, 122, 19, Accent, 480);
        c.rectangle(1392, 148, 488, 1, 0x638aad, 80);

        const auto rows = ui.filterDrawerRows();
        for (size_t i = 0; i < rows.size(); ++i) {
            const int ry = 178 + int(i) * 82;
            const bool focused = (i == ui.filterDrawerIndex);
            c.rounded(1388, ry, 496, 68, 14, focused ? 0x162942 : 0x0f1b2c, focused ? 248 : 215);
            if (focused) leftAccentBar(c, 1388, ry, 68, Accent);
            c.text(rows[i].first, 1412, ry + 41, 21, focused ? White : 0xd0e2f5, 210);
            if (rows[i].first == "Not installed only") {
                const bool on = ui.settings.notInstalledOnly;
                const int sx = 1786, sy = ry + 17;
                c.text(on ? "ON" : "OFF", sx - 44, sy + 23, 15, on ? Accent : Muted, 40);
                c.rounded(sx, sy, 68, 34, 17, on ? Blue : 0x1a3149, 255);
                if (on) c.rounded(sx, sy, 68, 34, 17, Accent, 120);
                c.rounded(on ? sx + 38 : sx + 4, sy + 4, 26, 26, 13, on ? White : 0xb5cade, 255);
            } else if (rows[i].first == "Reset filters" || rows[i].first == "More options") {
                const std::string tag = rows[i].first == "Reset filters" ? "Reset" : "Open >";
                const int tw = c.textWidth(tag, 17) + 30;
                const int tx = 1864 - tw;
                c.rounded(tx, ry + 16, tw, 36, 18, focused ? Blue : 0x163450, 240);
                c.text(tag, tx + 15, ry + 40, 17, White, tw - 20);
            } else {
                const std::string val = rows[i].second;
                constexpr int pw = 236;
                const int px = 1864 - pw, py = ry + 15;
                c.rounded(px, py, pw, 38, 19, focused ? 0x0d2b47 : 0x091c30, 245);
                c.text("<", px + 14, py + 26, 19, focused ? Accent : Muted);
                c.text(">", px + pw - 24, py + 26, 19, focused ? Accent : Muted);
                const int vw = c.textWidth(val, 17);
                c.text(val, px + (pw - vw) / 2, py + 25, 17, White, pw - 58);
            }
        }

        c.rectangle(1392, 932, 488, 1, 0x638aad, 80);
        c.text("Left / Right  Change  •  Square  Reset", 1392, 976, 18, Muted, 488);
        hints(c, 1392, 1028, {{Button::Cross, "Select"}, {Button::Circle, "Close"}}, 20);
        return;
    }

    if (featureDialog(c, ui)) return;
    switch (ui.screen) {
        case Screen::Options:
            panel(c, 520, 168, 880, 728, "Options");
            menu(c, ui.options(), ui.menuIndex, 553, 310, 814, 58, 8);
            c.text("Up / Down for more options", 570, 812, 20, Muted, 760);
            hints(c, 570, 862, {{Button::Cross, "Select"}, {Button::Circle, "Back"}}); break;
        case Screen::GameStyle: {
            panel(c, 200, 80, 1520, 920, "Game page style");
            const char* names[] = {"01  Aurora Cinema", "02  Horizon Showcase", "03  Editorial Minimalist", "04  Adaptive OLED Glow"};
            for (size_t i = 0; i < 4; ++i) {
                const int y = 265 + int(i) * 100;
                if (i == ui.gameStyleIndex) c.rounded(245, y-37, 400, 65, 9, Blue, 220);
                c.text(names[i], 265, y+5, 22, White, 355);
                if (i == static_cast<size_t>(ui.draft.gamePageStyle)) c.text("Selected", 265, y+30, 17, Accent, 300);
            }
            if (themePreviews[ui.gameStyleIndex]) {
                c.rounded(690, 195, 950, 542, 10, 0x42627a);
                c.image(*themePreviews[ui.gameStyleIndex], 700, 205, 930, 522);
            } else if (stylePreview) {
                c.image(*stylePreview, 700, 205, 930, 522);
                const int x = 700 + int(ui.gameStyleIndex % 2) * 465;
                const int y = 205 + int(ui.gameStyleIndex / 2) * 261;
                c.rectangle(x, y, 465, 4, Accent); c.rectangle(x, y+257, 465, 4, Accent);
                c.rectangle(x, y, 4, 261, Accent); c.rectangle(x+461, y, 4, 261, Accent);
            }
            c.text("Press X to apply the highlighted style. It is saved automatically.", 250, 800, 22, Muted, 1380);
            if (!ui.settingsNotice.empty()) c.text(ui.settingsNotice, 250, 845, 20, Accent, 1380);
            hints(c, 250, 925, {{Button::Cross, "Use style"}, {Button::Circle, "Back"}}, 23);
            break;
        }
        case Screen::Discovery: {
            panel(c, 352, 155, 1216, 770, "Search Local Network");
            c.text(ui.discoveryNotice, 412, 293, 24, Accent, 1090);
            c.text("Games servers  /  " + std::to_string(ui.discovered.size()) + " found", 412, 347, 24, White, 1090);
            if (!ui.discovered.empty())
                menu(c, ui.discovered, ui.discoveryIndex, 390, 413, 1140, 60, 6);
            c.text("HTTP ports   3000   /   8080   /   8081   /   8090   /   8091", 412, 810, 21, Muted, 1090);
            if (ui.discovered.empty()) {
                if (ui.discovering) hints(c, 412, 875, {{Button::Circle, "Cancel"}});
                else hints(c, 412, 875, {{Button::Triangle, "Search again"}, {Button::Circle, "Back"}});
            } else if (ui.discovering)
                hints(c, 412, 875, {{Button::Cross, "Connect and save"}, {Button::Circle, "Cancel"}});
            else
                hints(c, 412, 875, {{Button::Cross, "Connect and save"}, {Button::Triangle, "Search again"}, {Button::Circle, "Back"}});
            break;
        }
        case Screen::Settings: {
            panel(c, 352, 115, 1216, 840, "Settings");
            const char* tabs[] = {"Connection", "Display", "Storage", "Account"};
            for (size_t i = 0; i < 4; ++i) {
                const int x = 400 + int(i) * 275;
                if (i == ui.settingsTab) c.rounded(x-12, 215, 250, 48, 9, Blue, 210);
                c.text(tabs[i], x, 248, 24, i == ui.settingsTab ? White : Muted, 235);
            }
            c.text("L1 / R1  Change section", 410, 310, 21, Muted, 1000);
            menu(c, ui.settingRows(), ui.settingsIndex, 390, 380, 1140, 55, 7);
            c.text(ui.settingsNotice.empty() ? "Changes are saved automatically." : ui.settingsNotice, 412, 835, 20, Accent, 1090);
            hints(c, 412, 907, {{Button::Cross, "Select"}, {Button::Circle, "Back"}});
            c.text("Left / Right  Change value", 1070, 907, 22, Muted); break;
        }
        case Screen::ArchiveAccount: {
            panel(c, 352, 165, 1216, 740, "Archive.org account");
            c.text(ui.archiveSignedIn ? "Signed in" : "Not signed in", 412, 300, 27, ui.archiveSignedIn ? Accent : Muted, 1090);
            c.text("Sign in to download files your account can access.", 412, 345, 24, Muted, 1090);
            menu(c, ui.archiveRows(), ui.archiveIndex, 390, 422, 1140, 66, 4);
            c.text(ui.archiveNotice, 412, 712, 23, Accent, 1090);
            c.text(ui.archiveBusy ? "You can go back while this finishes." : "After signing in, retry the failed download from Downloads.",
                   412, 770, 22, Muted, 1090);
            if (ui.archiveBusy) hints(c, 412, 861, {{Button::Circle, "Back"}});
            else hints(c, 412, 861, {{Button::Cross, "Edit / Select"}, {Button::Circle, "Back"}});
            break;
        }
        case Screen::Sources: {
            panel(c, 352, 140, 1216, 800, "Additional catalog sources");
            size_t start = ui.sourceIndex > 8 ? ui.sourceIndex - 7 : 1;
            for (size_t i = start; i <= ui.draft.sources.size() && i < start + 8; ++i) {
                int y = 280 + (i - start) * 68;
                if (i == ui.sourceIndex) c.rounded(390, y - 34, ui.draft.sources.size() > 8 ? 1112 : 1140, 62, 9, Blue, 190);
                c.text(i == ui.draft.sources.size() ? "+ Add catalog source" : ui.draft.sources[i].category, 414, y - 4, 27, White, ui.draft.sources.size() > 8 ? 1062 : 1090);
                if (i < ui.draft.sources.size()) c.text(ui.draft.sources[i].url.empty() ? "Disabled" : ui.draft.sources[i].url, 414, y + 22, 18, Muted, ui.draft.sources.size() > 8 ? 1062 : 1090);
            }
            scrollIndicator(c, ui.draft.sources.size(), start - 1, 8, 1514, 246, 540);
            hints(c, 412, 898, {{Button::Cross, "Edit / Add"}, {Button::Square, "Setup helper"}, {Button::Triangle, "Remove"}, {Button::Circle, "Back"}}, 21); break;
        }
        case Screen::Storage: {
            panel(c, 320, 170, 1280, 740, "Installation storage");
            c.text("Choose where new games will be installed", 370, 320, 30, White, 1180);
            auto space = [&](const char* name, const StorageSpace& drive, int y, size_t index) {
                if (ui.storageIndex == index) c.rounded(352, y - 36, 1210, 67, 9, Blue, 190);
                const bool active = ui.storage.destination == (index ? InstallDestination::External : InstallDestination::Internal);
                c.text(std::string(active ? "[Selected]  " : "") + name, 370, y, 27, White, 650);
                c.text(!ui.storageChecked ? "Checking..." : drive.available && !drive.sizeKnown ? "Space unavailable" : drive.available ?
                       (drive.freeBytes ? shortSize(drive.freeBytes) : "0 B") + " free" : "Unavailable",
                       1030, y, 26, drive.available ? Accent : Muted, 510);
            };
            space("Internal storage", ui.storage.internal, 425, 0);
            space("External USB (Extended Storage)", ui.storage.external, 510, 1);
            c.text("Press X to apply. This also changes the PS4's default install location.", 370, 610, 25, Accent, 1180);
            c.text("A USB drive must already be configured as PS4 Extended Storage.", 370, 671, 24, Muted, 1180);
            c.text(ui.storage.error.empty() ? "Existing games stay on their current drive." : ui.storage.error, 370, 729, 24, Muted, 1180);
            hints(c, 370, 863, {{Button::Cross, "Select destination"}, {Button::Triangle, "Check storage"}, {Button::Circle, "Back"}}); break;
        }
        case Screen::Details: {
            panel(c, 230, 120, 1460, 828, "Game details");
            auto image=artwork.request(ui.pending,true);
            c.image(*(image ? image : placeholder),270,240,260,260);
            c.text(ui.pending.name,572,264,34,White,1055);
            const auto rows=ui.detailRows();
            ui.detailScroll=std::min(ui.detailScroll,rows.size()>12 ? rows.size()-12 : size_t(0));
            scrollIndicator(c,rows.size(),ui.detailScroll,12,1650,297,516);
            for(size_t i=ui.detailScroll;i<std::min(rows.size(),ui.detailScroll+12);++i) {
                const int y=322+int(i-ui.detailScroll)*43;
                if(i==ui.detailIndex)c.rounded(564,y-29,1070,39,6,Blue,rows[i].action ? 220 : 90);
                const auto label=rows[i].key.empty() ? "" : rows[i].key+": ";
                const auto width=std::min(440,c.textWidth(label,23)+1);
                c.boldText(label,574,y,23,White,width);
                c.text(rows[i].value,574+width,y,23,rows[i].action ? Accent : Muted,1040-width);
            }
            c.text("Up / Down to browse",270,555,20,Muted,270);
            c.text("X expands a selected section",270,590,18,Muted,280);
            if(!ui.pending.igdb.screenshots.empty()&&!ui.pending.igdb.videos.empty())
                hints(c,270,908,{{Button::Cross,"View / expand"},{Button::Triangle,"Screenshots"},{Button::Square,"Videos"},{Button::Circle,"Back"}},21);
            else if(!ui.pending.igdb.screenshots.empty())
                hints(c,270,908,{{Button::Cross,"View / expand"},{Button::Triangle,"Screenshots"},{Button::Circle,"Back"}},21);
            else if(!ui.pending.igdb.videos.empty())
                hints(c,270,908,{{Button::Cross,"View / expand"},{Button::Square,"Videos"},{Button::Circle,"Back"}},21);
            else hints(c,270,908,{{Button::Cross,"Expand"},{Button::Circle,"Back"}},21);
            break;
        }
        case Screen::Screenshots: {
            panel(c,110,165,1700,775,"Screenshots / "+ui.pending.name);
            const auto screenshot=ui.screenshot();
            const auto image=artwork.request(screenshot,true,true);
            if(image)c.image(*image,160,270,1600,560);
            else {
                const auto error=artwork.error(screenshot,true);
                c.centered(error.empty() ? "Loading image..." : "Could not load screenshot",500,30,Muted);
                if(!error.empty())c.text(error,210,555,24,Muted,1500);
                c.centered("Triangle retries the image. L1 / R1 changes screenshots. O goes back.",620,24,Muted);
            }
            c.text(std::to_string(ui.mediaIndex+1)+" / "+std::to_string(ui.pending.igdb.screenshots.size()),1580,904,23,Accent,160);
            hints(c,160,904,{{Button::L1,"Previous / next"},{Button::Triangle,"Reload"},{Button::Circle,"Back"}},21);break;
        }
        case Screen::Videos: {
            panel(c,380,185,1160,720,"Videos / "+ui.pending.name);
            menu(c,ui.videoRows(),ui.mediaIndex,420,338,1080,60,7);
            c.text("Opens the video in the PS4 browser.",430,810,23,Muted,1050);
            hints(c,430,866,{{Button::Cross,"Open video"},{Button::Circle,"Back"}},22);break;
        }
        case Screen::Actions: {
            const auto rows = ui.actionRows();
            panel(c, 495, 210, 930, 650, ui.pending.name);
            menu(c, rows, ui.menuIndex, 532, 356, 856, 58, 7);
            c.text("Up / Down  |  Page " + std::to_string(ui.menuIndex / 7 + 1) + " / " + std::to_string((rows.size() + 6) / 7), 548, 778, 20, Muted, 830);
            hints(c, 548, 815, {{Button::Cross, "Select"}, {Button::Circle, "Back"}}); break;
        }
        case Screen::Rating: {
            panel(c, 560, 190, 800, 680, "Rate game");
            c.text(ui.pending.name, 600, 328, 28, White, 720);
            std::vector<std::string> rows;
            for (unsigned i = 1; i <= 5; ++i) rows.push_back(std::to_string(i) + (i == 1 ? " star" : " stars") + (ui.pending.rating == i ? " (current)" : ""));
            rows.push_back("Remove rating");
            menu(c, rows, ui.ratingIndex, 598, 400, 724, 56);
            for (unsigned i = 1; i <= 5; ++i) stars(c, i, 1110, 382 + (i - 1) * 56, 20);
            c.text("Saved locally by Title ID. Catalog refreshes keep your rating.", 600, 770, 20, Muted, 720);
            hints(c, 600, 829, {{Button::Cross, "Save rating"}, {Button::Circle, "Cancel"}}); break;
        }
        case Screen::LocalInfo:
            panel(c, 350, 170, 1220, 740, "Edit local game info");
            c.text(ui.pending.name + "  /  " + ui.pending.titleId, 395, 307, 28, White, 1130);
            menu(c, ui.localRows(), ui.localIndex, 390, 385, 1140, 72);
            c.text(ui.localNotice.empty() ? "New category/tag names are created when you save. Empty text clears a field." : ui.localNotice, 395, 785, 22, Accent, 1130);
            hints(c, 395, 861, {{Button::Cross, "Edit / Save"}, {Button::Circle, "Back"}}); break;
        case Screen::PickCategory:
        case Screen::PickTags: {
            const bool tags = ui.screen == Screen::PickTags;
            panel(c, 470, 160, 980, 760, ui.bulkEditing ? (tags ? (ui.bulkOperation == 1 ? "Add tags to selected games" : "Remove tags from selected games") : "Assign category to selected games") : ui.quickAssignment ? (tags ? "Assign tags" : "Assign category") : (tags ? "Choose local tags" : "Choose local category"));
            c.text(ui.pending.name + (ui.pending.titleId.empty() ? "" : "  /  " + ui.pending.titleId), 510, 281, 22, Accent, 900);
            std::vector<std::string> rows{tags ? (ui.bulkEditing ? "Clear tag selection" : "Clear all game tags") : "Uncategorized"};
            for (const auto& term : ui.termChoices(tags, true)) {
                const bool active = tags ? std::any_of(ui.localDraft.tags.begin(), ui.localDraft.tags.end(), [&](const std::string& tag) { return lower(tag) == lower(term); }) : lower(term) == lower(ui.localDraft.category);
                rows.push_back(std::string(active ? "[Selected]  " : "") + term);
            }
            menu(c, rows, ui.pickerIndex, 510, 320, 900, 56, 8);
            const auto help = ui.bulkEditing && tags ? "Select tags to add/remove, then Square saves the whole batch." : ui.quickAssignment ? (tags ? "Toggle tags, then press Square to save. O cancels your changes." : "Choose a category to save it. Triangle enters a new name.") : (tags ? "X toggles a tag. O returns to the draft." : "Choose a category, or press Triangle to create one.");
            c.text(ui.localNotice.empty() ? help : ui.localNotice, 510, 788, 21, Muted, 900);
            if (ui.quickAssignment && tags)
                hints(c, 510, 863, {{Button::Cross, "Toggle"}, {Button::Square, "Save"}, {Button::Triangle, "New"}, {Button::Circle, "Cancel"}}, 22);
            else hints(c, 510, 863, {{Button::Cross, ui.quickAssignment ? "Assign" : "Select"}, {Button::Triangle, "New"}, {Button::Circle, ui.quickAssignment ? "Cancel" : "Back"}});
            break;
        }
        case Screen::Collections: {
            panel(c, 380, 140, 1160, 790, ui.collectionTags ? "Browse local tags" : "Browse local categories");
            c.text(ui.library == Library::Installed ? "Installed library" : "Available library", 425, 276, 23, Accent, 1070);
            menu(c, ui.collectionRows(), ui.collectionIndex, 420, 340, 1080, 56, 7);
            c.text(ui.collectionNotice.empty() ? "L1 / R1 switches categories and tags. Up / Down scrolls names." : ui.collectionNotice, 425, 792, 21, Muted, 1070);
            hints(c, 425, 857, {{Button::Cross, "Browse"}, {Button::Triangle, "New"}, {Button::Square, "Rename"}, {Button::Options, "Delete"}}, 21);
            hints(c, 425, 900, {{Button::Circle, "Back"}}, 21); break;
        }
        case Screen::ConfirmDeleteCollection:
            panel(c, 390, 280, 1140, 530, ui.collectionTags ? "Delete local tag?" : "Delete local category?");
            c.text(ui.collectionOriginal, 435, 429, 32, White, 1050);
            c.text("This removes the name and its assignments from all local records.", 435, 515, 24, Muted, 1050);
            c.text("Games, ratings, descriptions and installation history are kept.", 435, 566, 24, Muted, 1050);
            hints(c, 435, 749, {{Button::Cross, "Delete local name"}, {Button::Circle, "Cancel"}}); break;
        case Screen::DiscardLocal:
            panel(c, 495, 334, 930, 380, "Discard local info edits?");
            c.text("Your saved local info will be kept.", 545, 502, 26, Muted, 830);
            hints(c, 545, 652, {{Button::Circle, "Discard"}, {Button::Cross, "Keep editing"}}, 26); break;
        case Screen::ConfirmUninstall:
            panel(c, 360, 266, 1200, 548, "Uninstall game?");
            c.text(ui.pending.name, 410, 413, 33, White, 1100);
            c.text(ui.pending.titleId, 410, 467, 26, Accent, 1100);
            c.text("This removes the game's installed files.", 410, 545, 26, Muted, 1100);
            c.text("Your local rating and installation history will be kept.", 410, 591, 24, Muted, 1100);
            hints(c, 410, 753, {{Button::Cross, "Uninstall"}, {Button::Circle, "Cancel"}}, 26); break;
        case Screen::ConfirmInstall: {
            const auto required = ui.requirements();
            panel(c, 300, 140, 1320, 800, required.blockers.empty() ? "Install package?" : "Installation requirements");
            c.text(ui.pending.name, 350, 285, 33, White, 1220);
            const bool external = ui.selectedDrive() == InstallDestination::External;
            const auto bytes = ui.pending.size;
            c.text(ui.pending.titleId + "  /  " + packageKindName(ui.pending) + "     Estimated install: " +
                   (bytes ? shortSize(bytes) : "Unknown"), 350, 330, 25, Accent, 1220);
            auto drive = [&](int x, const char* name, const StorageSpace& space, bool selected) {
                c.rounded(x, 361, 598, 96, 10, selected ? Blue : Muted, selected ? 185 : 30);
                c.text(name, x + 24, 399, 27, selected ? White : Muted, 550);
                const std::string capacity = !ui.storageChecked ? "Checking..." : !space.available ? "Unavailable" :
                    !space.sizeKnown ? "Free space unknown" : (space.freeBytes ? shortSize(space.freeBytes) : "0 B") + " free";
                c.text(capacity, x + 24, 436, 23, selected ? White : Muted, 550);
            };
            drive(350, "Internal storage", ui.storage.internal, !external);
            drive(972, "Extended Storage (USB)", ui.storage.external, external);
            c.text(ui.storage.external.available ? "Left / Right to choose a drive" : "No Extended Storage detected. Using internal storage.",
                   350, 502, 23, Accent, 1200);
            std::string staging = "Temporary download on internal storage: ";
            if (bytes) {
                staging += shortSize(bytes) + " + 64 MB reserve";
                if (!external) staging += "    /    Estimated total: " + shortSize(bytes * 2 + 64ULL * 1024 * 1024);
            } else staging += "Size checked before download";
            const auto mode = ui.settings.installMode;
            if (mode == InstallMode::Direct)
                staging = "Direct Network Install: PS4 handles the transfer. No local PKG copy by this app.";
            else if (mode == InstallMode::Automatic && ui.pending.url.compare(0, 7, "http://") == 0)
                staging = "Automatic: direct if supported. Fallback needs " +
                    (bytes ? shortSize(bytes) + " + 64 MB" : std::string("temporary space")) + " internally.";
            else staging = std::string(installModeName(mode)) + " / " + staging;
            c.text(staging, 350, 545, 22, White, 1220);
            std::vector<std::string> lines = required.blockers;
            lines.insert(lines.end(), required.notes.begin(), required.notes.end());
            if (lines.empty()) lines.push_back("Submitted tasks appear in PS4 Notifications > Downloads.");
            int y = 596;
            for (auto line : lines) {
                while (!line.empty() && y <= 714) {
                    size_t count = std::min(size_t(85),line.size());
                    if (count < line.size()) { auto space = line.rfind(' ',count); if (space != std::string::npos && space > 20) count = space; }
                    while (count && count < line.size() && (static_cast<unsigned char>(line[count]) & 0xc0) == 0x80) --count;
                    if (!count) count=1;
                    c.text(line.substr(0,count), 350, y, 24, required.blockers.empty() ? Muted : Accent, 1220);
                    line.erase(0,count); if (!line.empty() && line[0]==' ') line.erase(0,1); y += 35;
                }
            }
            c.text("Keep the app open during downloads. The selected drive becomes the PS4 install default.", 350, 790, 22, Muted, 1220);
            hints(c, 350, 886, {{Button::Cross, required.blockers.empty() ? "Confirm install" : "Requirements unmet"}, {Button::Triangle, "Game packages"}, {Button::Circle, "Cancel"}}, 23); break;
        }
        case Screen::InstallError: {
            panel(c, 330, 200, 1260, 680, "Installation failed");
            c.text(ui.failedInstall.name, 380, 347, 33, White, 1160);
            c.text("See the error below for details.", 380, 410, 26, Accent, 1160);
            std::string remaining = ui.installError;
            int baseline = 473;
            while (!remaining.empty() && baseline <= 737) {
                size_t length = std::min(size_t(78), remaining.size());
                if (length < remaining.size()) {
                    size_t space = remaining.rfind(' ', length);
                    if (space != std::string::npos && space > 15) length = space;
                    while (length && (static_cast<unsigned char>(remaining[length]) & 0xc0) == 0x80) --length;
                    if (!length) length = 1;
                }
                c.text(remaining.substr(0, length), 380, baseline, 25, Muted, 1160);
                remaining.erase(0, length);
                if (!remaining.empty() && remaining.front() == ' ') remaining.erase(0, 1);
                baseline += 44;
            }
            hints(c, 380, 827, {{Button::Cross, "Retry"}, {Button::Circle, "Close"}}, 26); break;
        }
        case Screen::ConfirmExit:
            panel(c, 495, 334, 930, 380, "Exit Playarr?");
            c.text("Submitted PS4 installation tasks will continue.", 545, 502, 25, Muted, 830);
            c.text("An unfinished direct download will be cancelled.", 545, 549, 25, Muted, 830);
            hints(c, 545, 652, {{Button::Circle, "Confirm exit"}, {Button::Cross, "Stay"}}, 28); break;
        case Screen::ConfirmUnlink: {
            panel(c, 440, 320, 1040, 410, "Unlink console from account?");
            const std::string who = !ui.consoleLinkedEmail.empty() ? ui.consoleLinkedEmail : (!ui.consoleLinkedName.empty() ? ui.consoleLinkedName : "your Playarr account");
            c.text("Currently linked to: " + who, 490, 474, 25, White, 940);
            c.text("This removes the local pairing token from this PS4.", 490, 526, 23, Muted, 940);
            c.text("You can re-link anytime via Settings > Account.", 490, 566, 23, Muted, 940);
            hints(c, 490, 656, {{Button::Cross, "Confirm unlink"}, {Button::Circle, "Cancel"}}, 27); break;
        }
        case Screen::ConfirmResetSettings: {
            panel(c, 420, 300, 1080, 450, "Reset all settings & run wizard?");
            c.text("This deletes config.json and unlinks your console token.", 470, 454, 25, White, 980);
            c.text("Your installed games, ratings and download history stay safe.", 470, 506, 23, Muted, 980);
            c.text("Playarr will immediately restart the 3-step Setup Wizard.", 470, 550, 23, Accent, 980);
            hints(c, 470, 668, {{Button::Cross, "Confirm reset"}, {Button::Circle, "Cancel"}}, 27); break;
        }
        case Screen::PairConsole: {
            const int64_t nowSec = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            const bool hasExp = ui.consolePairingExpiresAt > 0;
            const int64_t remaining = hasExp ? (ui.consolePairingExpiresAt - nowSec) : 0;
            const bool expired = !ui.consolePairingBusy && !ui.consolePairingCode.empty() && hasExp && remaining <= 0;
            const int64_t totalSec = std::max<int64_t>(30, ui.consolePairingTotalSec);

            constexpr int mx = 360, my = 170, mw = 1200, mh = 740;
            c.rectangle(0, 0, Canvas::Width, Canvas::Height, 0x020b17, 185);
            c.rounded(mx + 6, my + 12, mw, mh, 24, 0x00040d, 105);
            c.rounded(mx, my, mw, mh, 24, 0x0c2138, 250);
            leftAccentBar(c, mx, my + 24, mh - 48, expired ? 0xf59e0b : Accent);

            // Header + live status pill
            c.boldText("Link Console to Playarr", mx + 54, my + 74, 38, White, 820);
            c.text("Connect this PS4 to your account to sync installed games and save backups.", mx + 54, my + 112, 20, Muted, 960);

            const std::string pillText = ui.consolePairingBusy ? "Generating..." : (expired ? "Expired" : "Waiting");
            const uint32_t pillBg = ui.consolePairingBusy ? 0x103152 : (expired ? 0x45220b : 0x0e3a2b);
            const uint32_t pillDot = ui.consolePairingBusy ? Accent : (expired ? 0xf59e0b : 0x22c55e);
            const uint32_t pillFg = ui.consolePairingBusy ? 0xbae6fd : (expired ? 0xfde68a : 0x86efac);
            const int pw = 180, px = mx + mw - 54 - pw, py = my + 48;
            c.rounded(px, py, pw, 38, 19, pillBg, 245);
            c.rounded(px + 18, py + 14, 10, 10, 5, pillDot, 255);
            c.text(pillText, px + 38, py + 26, 17, pillFg, pw - 48);

            // Giant pairing code glass card
            constexpr int cx = mx + 54, cy = my + 150, cw = mw - 108, ch = 190;
            c.rounded(cx, cy, cw, ch, 18, 0x061729, 250);
            leftAccentBar(c, cx, cy, ch, expired ? 0xf59e0b : Accent);

            if (ui.consolePairingBusy || ui.consolePairingCode.empty()) {
                c.boldText("Generating pairing code...", cx + (cw - c.textWidth("Generating pairing code...", 34)) / 2, cy + 88, 34, White, cw - 60);
                // Smooth animated shimmer loader pill
                constexpr int lw = 520, lh = 12;
                const int lx = cx + (cw - lw) / 2, ly = cy + 124;
                c.rounded(lx, ly, lw, lh, 6, 0x142c44, 255);
                const double phase = std::fmod(time * 0.75, 1.0);
                const int sw = 180;
                const int sx = lx + int(phase * (lw - sw));
                c.rounded(sx, ly, sw, lh, 6, Accent, 255);
            } else {
                const uint32_t codeColor = expired ? 0x64748b : White;
                const int codeW = c.textWidth(ui.consolePairingCode, 86);
                c.boldText(ui.consolePairingCode, cx + (cw - codeW) / 2, cy + 122, 86, codeColor, cw - 60);
            }

            // Countdown bar & expiry readout
            constexpr int bx = cx, by = cy + ch + 28, bw = cw, bh = 12;
            c.rounded(bx, by, bw, bh, 6, 0x142c44, 255);
            std::string timerLabel;
            if (ui.consolePairingBusy) {
                timerLabel = "Contacting server for a fresh pairing code...";
            } else if (expired) {
                const int64_t sinceExp = -remaining;
                const int64_t regenIn = std::max<int64_t>(0, 4 - sinceExp);
                const double fillRatio = std::clamp(double(sinceExp) / 4.0, 0.0, 1.0);
                c.rounded(bx, by, std::max(16, int(bw * fillRatio)), bh, 6, 0xf59e0b, 255);
                timerLabel = "Code expired — generating a new code in " + std::to_string(regenIn) + "s...";
            } else if (hasExp) {
                const double ratio = std::clamp(double(remaining) / double(totalSec), 0.0, 1.0);
                const uint32_t barCol = remaining <= 60 ? 0xf59e0b : Accent;
                c.rounded(bx, by, std::max(16, int(bw * ratio)), bh, 6, barCol, 255);
                const int64_t mins = remaining / 60, secs = remaining % 60;
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%02lld:%02lld", static_cast<long long>(mins), static_cast<long long>(secs));
                timerLabel = std::string("Expires in ") + buf + "  (auto-refreshes when expired)";
            } else {
                c.rounded(bx, by, bw, bh, 6, Accent, 180);
                timerLabel = "Press Square anytime to generate a new code";
            }
            c.text(timerLabel, bx, by + 38, 19, expired ? 0xfde68a : (remaining <= 60 && hasExp && !ui.consolePairingBusy ? 0xfde68a : Accent), 700);
            const std::string urlShown = !ui.consolePairingUrl.empty() ? ui.consolePairingUrl : "https://your-server/activate";
            const int uw = c.textWidth(urlShown, 19);
            c.boldText(urlShown, bx + bw - std::min(uw, 460), by + 38, 19, 0x93c5fd, 460);

            // Clean 3-step instructions card
            constexpr int ix = cx, iy = by + 62, iw = cw, ih = 152;
            c.rounded(ix, iy, iw, ih, 14, 0x0a1320, 225);
            auto stepLine = [&](int num, const std::string& txt, int sy) {
                c.rounded(ix + 24, sy - 21, 30, 30, 15, 0x162942, 255);
                c.boldText(std::to_string(num), ix + 34, sy + 1, 17, Accent);
                c.text(txt, ix + 70, sy + 1, 21, 0xdbeafe, iw - 96);
            };
            stepLine(1, "Open " + urlShown + " on your phone, tablet or PC.", iy + 40);
            stepLine(2, "Sign in to Playarr (Google or email) and enter the pairing code above.", iy + 84);
            stepLine(3, "Click Activate in your browser, then press X here to confirm & sync.", iy + 128);

            if (!ui.consolePairingNotice.empty()) {
                c.text(ui.consolePairingNotice, cx, my + mh - 102, 19, Muted, cw);
            }

            c.rectangle(mx + 54, my + mh - 82, mw - 108, 1, 0x638aad, 60);
            hints(c, mx + 54, my + mh - 30, {
                {Button::Cross, "Check / Confirm"},
                {Button::Square, "New code"},
                {Button::Circle, "Back"}
            }, 23);
            break;
        }
        case Screen::Discard:
            panel(c, 495, 334, 930, 380, "Discard unsaved settings?");
            c.text("Your saved configuration will be kept.", 545, 502, 26, Muted, 830);
            hints(c, 545, 652, {{Button::Circle, "Discard"}, {Button::Cross, "Keep editing"}}, 28); break;
        case Screen::About:
            panel(c, 290, 210, 1340, 660, "About Playarr");
            c.image(*placeholder, 345, 334, 180, 180);
            c.text("Playarr " PSGI_VERSION, 570, 365, 37, White, 1000);
            c.text("Raduta Alex-Radu (matrixn)", 570, 415, 25, Accent, 1000);
            c.text("Co-developed with Antigravity (Google DeepMind AI)", 570, 456, 22, White, 1000);
            c.text(Copyright, 570, 495, 20, Muted, 1000);
            c.text("Works with Playarr Server (Internal NAS, TorBox & Feral Hosting cloud).", 345, 580, 25, White, 1230);
            c.text("Browse library, view Install Notes, artwork, trailers & install packages.", 345, 625, 24, Muted, 1230);
            c.text("https://github.com/matrixn/PS4-Games-Installer", 345, 700, 24, Accent, 1230);
            c.text("Auto-update: Playarr-Loader (Direct GitHub + SHA-256 + Toast).", 345, 745, 24, Muted, 1230);
            hints(c, 345, 827, {{Button::Circle, "Back"}}); break;
        case Screen::Keyboard:
            panel(c, 300, 330, 1320, 400, keyboardTitle(ui.editKind));
            c.rounded(340, 466, 1240, 88, 10, 0x061c32, 255);
            c.text(ui.keyboardDisplayText() + "|", 367, 522, 28, White, 1185);
#ifdef PSGI_HOST
            c.text("Type with your keyboard. Enter saves; Escape cancels.", 350, 671, 24, Accent);
#else
            c.text("X selects a character. Choose Done on the keyboard to accept.", 350, 610, 24, Muted);
            hints(c, 350, 671, {{Button::Cross, "Select key"}, {Button::Circle, "Cancel"}});
#endif
            break;
        default: break;
    }
}
bool Renderer::featureDialog(Canvas& c, Ui& ui) {
    auto notice = [&](int y = 807) { c.text(ui.featureNotice, 380, y, 21, Accent, 1160); };
    auto wrap = [](const std::vector<std::string>& source) {
        std::vector<std::string> lines;
        for (auto line : source) {
            for (auto& ch : line) if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
            while (line.size() > 86) {
                size_t cut = line.rfind(' ', 86); if (cut == std::string::npos || cut < 20) cut = 86;
                while (cut && (static_cast<unsigned char>(line[cut]) & 0xc0) == 0x80) --cut;
                if (!cut) cut = 86;
                lines.push_back(line.substr(0, cut)); line.erase(0, cut); if (!line.empty() && line[0] == ' ') line.erase(0, 1);
            }
            lines.push_back(line);
        }
        return lines;
    };
    switch (ui.screen) {
        case Screen::Search:
            panel(c,300,110,1320,850,"Search library");
            c.text("Current: "+(ui.query.empty() ? std::string("All games") : ui.query),350,248,24,Accent,1220);
            menu(c,ui.searchRows(),ui.searchIndex,340,320,1240,53,8);
            c.text("Recent searches are remembered on this PS4. Search keeps your other filters.",350,778,22,Muted,1220);
            c.text(ui.browseNotice,350,822,21,Accent,1220);
            hints(c,350,906,{{Button::Cross,"Select"},{Button::Triangle,"Type search"},{Button::Square,"Clear history"},{Button::Circle,"Back"}},21); return true;
        case Screen::ConfirmClearSearches:
            panel(c,350,260,1220,550,"Clear recent searches?");
            c.text("This removes the remembered search terms from this PS4.",400,424,27,White,1120);
            c.text("Your current search and saved collections stay.",400,489,24,Muted,1120);
            hints(c,400,748,{{Button::Cross,"Clear history"},{Button::Circle,"Cancel"}}); return true;
        case Screen::JumpLetter:
            panel(c,390,100,1140,880,"Jump to letter");
            c.text("Jump within the current filtered view; sorting and grouping stay.",440,245,23,Muted,1040);
            if (ui.letterRows().empty()) c.text("No titles in this view. Clear your search or filters first.",440,350,26,White,1040);
            else menu(c,ui.letterRows(),ui.jumpIndex,430,320,1060,54,9);
            c.text("# includes numbers, symbols and names outside A-Z.",440,846,22,Muted,1040);
            hints(c,440,923,{{Button::Cross,"Jump"},{Button::L2,"Page"},{Button::Circle,"Back"}},22); return true;
        case Screen::ServerProfiles:
            panel(c,270,100,1380,880,"Server profiles");
            c.text("Selected in draft: "+(ui.draft.activeProfile.empty() ? std::string("Custom sources") : ui.draft.activeProfile),320,243,26,Accent,1280);
            c.text("Each profile remembers all Games / Updates / DLC catalog URLs.",320,287,23,Muted,1280);
            if (ui.draft.profiles.empty()) c.text("Press Triangle to save your current URLs as a named profile.",320,385,27,White,1280);
            else menu(c,ui.profileRows(),ui.profileIndex,310,365,1300,54,6);
            c.text("Select a profile to switch servers.",320,741,22,Muted,1280);
            c.text(ui.browseNotice,320,789,21,Accent,1280);
            hints(c,320,866,{{Button::Cross,"Use"},{Button::Triangle,"Save copy"},{Button::Square,"Rename"},{Button::Options,"Delete"}},22);
            hints(c,320,927,{{Button::Circle,"Back"}},22); return true;
        case Screen::ConfirmDeleteProfile:
            panel(c,350,250,1220,570,"Delete server profile?");
            if (ui.profileIndex<ui.draft.profiles.size()) c.text(ui.draft.profiles[ui.profileIndex].name,400,417,31,White,1120);
            c.text("Only the saved profile is removed. Current URLs and queued tasks stay.",400,486,24,Muted,1120);
            c.text("Profile changes are saved automatically.",400,541,24,Muted,1120);
            hints(c,400,759,{{Button::Cross,"Delete profile"},{Button::Circle,"Cancel"}}); return true;
        case Screen::Cleanup: {
            panel(c, 300, 130, 1320, 820, ui.storageDiagnostics ? "Storage diagnostics" : "Storage cleanup");
            if (ui.storageDiagnostics) {
                c.text(ui.featureNotice, 350, 340, 25, White, 1220);
                c.text("A damaged queue is backed up before recovery.", 350, 440, 24, Muted, 1220);
                hints(c, 350, 858, {{Button::Cross, "Repair"}, {Button::L1, "Run diagnostics"}, {Button::Circle, "Back"}}, 22); return true;
            }
            c.text("Artwork cache: " + shortSize(ui.usage.artwork), 350, 290, 30, White, 1220);
            c.text("Package staging: " + shortSize(ui.usage.staging), 350, 352, 30, White, 1220);
            c.text("Safe to remove: " + shortSize(ui.usage.reclaimable) + " / " + std::to_string(ui.usage.removableFiles) + (ui.usage.removableFiles == 1 ? " file" : " files"), 350, 435, 28, Accent, 1220);
            c.text("Protected: " + shortSize(ui.usage.protectedBytes) + " / " + std::to_string(ui.usage.protectedFiles) + (ui.usage.protectedFiles == 1 ? " file" : " files"), 350, 494, 28, White, 1220);
            c.text("Packages needed by PS4 and files with unknown status are kept.", 350, 581, 24, Muted, 1220);
            c.text("Artwork is downloaded again when needed. Your games and records stay.", 350, 625, 24, Muted, 1220);
            c.text(ui.usage.checked ? ui.featureNotice : "Press Triangle to check storage usage.", 350, 769, 21, Accent, 1220);
            hints(c, 350, 858, {{Button::Cross, "Clean staging"}, {Button::Square, "Clear artwork"}, {Button::Triangle, "Refresh"}}, 22);
            hints(c, 350, 906, {{Button::L1, "Diagnostics"}, {Button::Circle, "Back"}}, 22); return true;
        }
        case Screen::ConfirmCleanup:
            panel(c, 350, 250, 1220, 570, ui.cleanupArtwork ? "Clear downloaded artwork?" : "Remove released package files?");
            c.text(ui.cleanupArtwork ? "Game icons will be fetched again when needed." : "Only released packages and inactive partial downloads will be removed.", 400, 424, 26, White, 1120);
            c.text("Active or uncertain staged packages and all personal records are kept.", 400, 491, 24, Muted, 1120);
            c.text("Usage and queue ownership are checked again before removing files.", 400, 544, 24, Muted, 1120);
            hints(c, 400, 760, {{Button::Cross, "Clean"}, {Button::Circle, "Cancel"}}); return true;
        case Screen::Diagnostics: {
            panel(c, 240, 130, 1440, 820, "Export diagnostics to USB");
            c.text("Includes app revision, library counts, storage, queue stages and selected error codes.", 290, 270, 24, White, 1340);
            c.text("Raw logs, source URLs, credentials and personal records are omitted.", 290, 317, 24, Accent, 1340);
            std::vector<std::string> rows; for (const auto& device : ui.backupDevices) rows.push_back(device.path);
            if (rows.empty()) c.text("Connect a writable FAT/exFAT USB drive and press Triangle.", 290, 425, 28, White, 1340);
            else menu(c, rows, ui.backupIndex, 280, 420, 1360, 56, 5);
            c.text("Creates a separate JSON report; existing USB backups are kept.", 290, 738, 23, Muted, 1340);
            c.text(ui.featureNotice, 290, 804, 21, Accent, 1340);
            hints(c, 290, 899, {{Button::Cross, "Export report"}, {Button::Triangle, "Refresh drives"}, {Button::Circle, "Back"}}, 22); return true;
        }
        case Screen::BulkMenu:
            panel(c, 330, 130, 1260, 800, "Organize selected games");
            c.text(std::to_string(ui.markedTitles.size()) + " unique Title IDs selected across both libraries", 380, 275, 25, Accent, 1160);
            menu(c, ui.bulkRows(), ui.bulkIndex, 370, 350, 1180, 58);
            notice(); hints(c, 380, 882, {{Button::Cross, "Select"}, {Button::Circle, "Back to selection"}}); return true;
        case Screen::ConfirmBulkClear:
            panel(c, 350, 260, 1220, 550, "Clear tags on selected games?");
            c.text(std::to_string(ui.markedTitles.size()) + " games will have all local tag assignments removed.", 400, 425, 28, White, 1120);
            c.text("Categories, notes, ratings and history will be kept.", 400, 493, 24, Muted, 1120);
            c.text(ui.featureNotice, 400, 620, 22, Accent, 1120);
            hints(c, 400, 752, {{Button::Cross, "Clear tags"}, {Button::Circle, "Cancel"}}); return true;
        case Screen::SavedCollections:
            panel(c, 330, 120, 1260, 820, "Saved collections");
            c.text("Rules update automatically as your library and local records change.", 380, 260, 23, Muted, 1160);
            menu(c, ui.savedRows(), ui.savedIndex, 370, 330, 1180, 58, 7);
            notice(); hints(c, 380, 862, {{Button::Cross, "Browse"}, {Button::Triangle, "New"}, {Button::Square, "Edit"}, {Button::Options, "Delete"}}, 21);
            hints(c, 380, 906, {{Button::Circle, "Back"}}, 21); return true;
        case Screen::EditSaved:
            panel(c, 300, 100, 1320, 880, ui.savedOriginal.empty() ? "Create saved collection" : "Edit saved collection");
            menu(c, ui.savedEditRows(), ui.savedEditIndex, 340, 247, 1240, 56, 8);
            c.text("Launch history only covers launches requested through this app.", 350, 765, 21, Muted, 1220);
            c.text("Left / Right changes rules. Up / Down scrolls to Save collection.", 350, 806, 21, Muted, 1220);
            c.text(ui.featureNotice, 350, 851, 21, Accent, 1220);
            hints(c, 350, 928, {{Button::Cross, "Change / Save"}, {Button::Circle, "Cancel changes"}}); return true;
        case Screen::ConfirmDeleteSaved:
            panel(c, 380, 270, 1160, 540, "Delete saved collection?");
            c.text(ui.savedOriginal, 430, 425, 31, White, 1060);
            c.text("Only these saved rules will be removed. Your games and records stay.", 430, 500, 24, Muted, 1060);
            c.text(ui.featureNotice, 430, 620, 21, Accent, 1060);
            hints(c, 430, 752, {{Button::Cross, "Delete collection"}, {Button::Circle, "Cancel"}}); return true;
        case Screen::Queue: {
            panel(c, 180, 120, 1560, 820, "Download queue");
            size_t active = 0; for (const auto& job : ui.downloads) if (queueActive(job.stage)) ++active;
            c.text(std::to_string(active) + " active / " + std::to_string(ui.downloads.size()) + " tracked packages", 230, 260, 24, Accent, 1460);
            if (ui.downloads.empty()) c.text("Install a package from Available to add it here.", 230, 350, 29, White, 1460);
            else menu(c, ui.queueRows(), ui.queueIndex, 220, 330, 1480, 61, 7);
            c.text(ui.featureNotice.empty() ? "Downloads can wait; only one installation runs at a time. Open an item for details." : ui.featureNotice, 230, 810, 21, Muted, 1460);
            hints(c, 230, 884, {{Button::Cross, "Details"}, {Button::Triangle, "Refresh"}, {Button::Options, "Clear finished"}, {Button::Circle, "Back"}}, 21); return true;
        }
        case Screen::QueueDetails: {
            panel(c, 240, 120, 1440, 840, "Package progress and diagnostics");
            const auto lines = wrap(ui.queueDetails());
            ui.detailScroll = std::min(ui.detailScroll, lines.size() > 11 ? lines.size() - 11 : size_t(0));
            scrollIndicator(c, lines.size(), ui.detailScroll, 11, 1644, 240, 473);
            for (size_t i = ui.detailScroll; i < std::min(lines.size(), ui.detailScroll + 11); ++i)
                c.text(lines[i], 290, 265 + (i - ui.detailScroll) * 43, 24, i == 2 ? Accent : White, 1340);
            c.text(ui.featureNotice, 290, 807, 21, Accent, 1340);
            c.text("Up / Down scrolls diagnostics", 290, 849, 20, Muted, 1340);
            if (ui.downloads.empty()) hints(c, 290, 910, {{Button::Circle, "Back"}}, 22);
            else {
                const auto& job = ui.downloads[std::min(ui.queueIndex, ui.downloads.size() - 1)];
                const auto action = queueActive(job.stage) || job.task >= 0 ? "Cancel task" : "Remove entry";
                if (job.stage == QueueStage::Failed || job.stage == QueueStage::Cancelled)
                    hints(c, 290, 910, {{Button::Cross, "Retry failed"}, {Button::Triangle, action}, {Button::Circle, "Back"}}, 22);
                else hints(c, 290, 910, {{Button::Triangle, action}, {Button::Circle, "Back"}}, 22);
            }
            return true;
        }
        case Screen::ConfirmCancelQueue: {
            const auto* job = findJob(ui.downloads, ui.queueActionUrl);
            panel(c, 350, 250, 1220, 570, ui.removingQueueEntry ? "Remove this queue entry?" : "Cancel this package?");
            if (job) c.text(job->entry.name, 400, 420, 31, White, 1120);
            c.text(ui.removingQueueEntry ? "This removes only this inactive queue history entry." : "This stops this app's owned download/installation task.", 400, 493, 24, Muted, 1120);
            c.text(ui.removingQueueEntry ? "Installed games, personal records and saved packages are kept." : "Installed games and unrelated PS4 downloads are kept.", 400, 543, 24, Muted, 1120);
            hints(c, 400, 762, {{Button::Cross, ui.removingQueueEntry ? "Remove entry" : "Cancel package"}, {Button::Circle, "Keep entry"}}); return true;
        }
        case Screen::Backups:
        case Screen::BackupFiles: {
            const bool files = ui.screen == Screen::BackupFiles;
            panel(c, 240, 110, 1440, 850, files ? "Restore personal records from USB" : "USB backup / restore");
            c.text("Ratings, tags, categories, notes, history and saved collections. Game files stay on PS4.", 290, 250, 23, Muted, 1340);
            std::vector<std::string> rows;
            if (files && !ui.backupDevices.empty()) rows = ui.backupDevices[std::min(ui.backupIndex, ui.backupDevices.size() - 1)].files;
            else for (const auto& device : ui.backupDevices) rows.push_back(device.path + " / " + std::to_string(device.files.size()) + (device.files.size() == 1 ? " backup" : " backups"));
            if (rows.empty()) c.text(files ? "No personal-record backups found on this drive." : "Connect a FAT/exFAT USB drive and press Triangle.", 290, 350, 28, White, 1340);
            else menu(c, rows, files ? ui.backupFileIndex : ui.backupIndex, 280, 330, 1360, 58, 7);
            c.text(ui.featureNotice, 290, 810, 21, Accent, 1340);
            if (files) hints(c, 290, 904, {{Button::Cross, "Choose backup"}, {Button::Triangle, "Refresh"}, {Button::Circle, "Back"}}, 22);
            else hints(c, 290, 904, {{Button::Cross, "Export new backup"}, {Button::Square, "Restore"}, {Button::Triangle, "Refresh"}, {Button::Circle, "Back"}}, 22);
            return true;
        }
        case Screen::ConfirmRestore:
            panel(c, 270, 200, 1380, 700, "Replace personal records with this backup?");
            c.text(ui.restoreFilename, 320, 350, 26, White, 1280); c.text(ui.restoreDevice, 320, 401, 23, Accent, 1280);
            c.text("This replaces local ratings, organization, history and saved collections.", 320, 491, 25, White, 1280);
            c.text("The current profile is saved as a recovery copy before replacement.", 320, 548, 24, Muted, 1280);
            c.text("The backup must be valid. Games, sources and downloaded packages are kept.", 320, 601, 24, Muted, 1280);
            c.text(ui.featureNotice, 320, 730, 21, Accent, 1280);
            hints(c, 320, 843, {{Button::Cross, "Restore records"}, {Button::Circle, "Cancel"}}); return true;
        case Screen::SourceSetup: {
            panel(c, 250, 100, 1420, 880, "Connection setup helper");
            c.text("Source: " + ui.setupSource.category, 300, 235, 24, Accent, 1320);
            menu(c, {"URL: " + (ui.setupSource.url.empty() ? "Enter a games JSON URL" : ui.setupSource.url), ui.sourceTesting ? "Testing..." : "Test this source", "Use tested source in settings"}, ui.setupIndex, 290, 315, 1340, 64);
            std::vector<std::string> info;
            if (ui.sourceReport.success) info.push_back(std::to_string(ui.sourceReport.packages) + " packages: " + std::to_string(ui.sourceReport.games) + " games / " + std::to_string(ui.sourceReport.updates) + " updates / " + std::to_string(ui.sourceReport.dlc) + " DLC");
            info.push_back(ui.featureNotice.empty() ? ui.sourceReport.message : ui.featureNotice);
            info.push_back("Enter the full URL that returns a JSON catalog with a DATA object.");
            info.push_back("Testing checks the catalog format and entries; package URLs are checked when installing.");
            const auto lines = wrap(info);
            for (size_t i = 0; i < std::min(size_t(7), lines.size()); ++i) c.text(lines[i], 300, 565 + i * 36, 23, i == 0 ? Accent : Muted, 1320);
            hints(c, 300, 921, {{Button::Cross, "Select"}, {Button::Triangle, "Edit URL"}, {Button::Square, "Test"}, {Button::Circle, "Back"}}, 22); return true;
        }
        case Screen::Packages:
            panel(c, 180, 120, 1560, 820, "Base game, updates and DLC");
            c.text(ui.packageTitle + " / Installed and catalog versions are compared when available.", 230, 260, 23, Accent, 1460);
            if (ui.packageRows().empty()) c.text("No remote packages for this Title ID.", 230, 350, 28, White, 1460);
            else menu(c, ui.packageRows(), ui.packageIndex, 220, 335, 1480, 62, 7);
            c.text("DLC shares the base Title ID; base-game presence does not confirm individual DLC ownership.", 230, 812, 21, Muted, 1460);
            hints(c, 230, 884, {{Button::Cross, "Install / Queue"}, {Button::Square, "Details"}, {Button::Triangle, "Actions"}, {Button::Circle, "Back"}}, 22); return true;
        default: return false;
    }
}

}
