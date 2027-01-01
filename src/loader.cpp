// Playarr-Loader: Store-Loader-style bootloader that checks GitHub Releases
// (with Playarr Server HTTP LAN fallback), renders a lightweight native status
// & download progress screen via libSceVideoOut, verifies SHA-256, records a
// one-shot startup notice for the updated app, and launches Playarr.self via
// sceSystemServiceLoadExec.
#include "account.hpp"
#include "json.hpp"
#include "platform.hpp"
#include "revision.hpp"
#include "settings.hpp"
#include "sha256.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

namespace {
using namespace psgi;
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

constexpr const char* kBundledSelfApp0 = "/app0/Playarr.self";
constexpr const char* kBundledVerPath = "/app0/assets/self-version.txt";
constexpr size_t kMaxSelfBytes = 32u * 1024u * 1024u;
constexpr size_t kMinSelfBytes = 16u * 1024u;

// Minimal zero-dependency 5x7 uppercase bitmap font for the loader screen.
struct Glyph5x7 { char c; uint8_t row[7]; };
constexpr Glyph5x7 kFont[] = {
    {' ', {0,0,0,0,0,0,0}},
    {'A', {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D', {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}},
    {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}},
    {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I', {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}},
    {'J', {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}},
    {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
    {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
    {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
    {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
    {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W', {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}},
    {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
    {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
    {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
    {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2', {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}},
    {'3', {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}},
    {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
    {'5', {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
    {'6', {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}},
    {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
    {'9', {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
    {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
    {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {':', {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}},
    {'/', {0x01,0x02,0x02,0x04,0x08,0x08,0x10}},
    {'%', {0x19,0x19,0x02,0x04,0x08,0x13,0x13}},
    {'(', {0x02,0x04,0x08,0x08,0x08,0x04,0x02}},
    {')', {0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
    {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
    {'+', {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}},
    {'_', {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}},
    {'>', {0x10,0x08,0x04,0x02,0x04,0x08,0x10}},
};

const uint8_t* findGlyph(char raw) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
    for (const auto& g : kFont) if (g.c == c) return g.row;
    return kFont[0].row;
}

class LoaderScreen {
    static constexpr int kW = 1920;
    static constexpr int kH = 1080;
    int video_ = -1;
    off_t offset_ = 0;
    size_t allocation_ = 0;
    void* memory_ = nullptr;
    void* buffers_[2]{nullptr, nullptr};
    int active_ = 0;
    int64_t frame_ = 0;
    bool ready_ = false;

    static void fillRect(uint32_t* fb, int x, int y, int w, int h, uint32_t color) {
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(kW, x + w), y1 = std::min(kH, y + h);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = fb + static_cast<size_t>(yy) * kW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = color;
        }
    }

    static void strokeRect(uint32_t* fb, int x, int y, int w, int h, int t, uint32_t color) {
        fillRect(fb, x, y, w, t, color);
        fillRect(fb, x, y + h - t, w, t, color);
        fillRect(fb, x, y, t, h, color);
        fillRect(fb, x + w - t, y, t, h, color);
    }

    static void drawTextCentered(uint32_t* fb, const std::string& text, int y, int scale, uint32_t color) {
        if (text.empty()) return;
        const int adv = 6 * scale;
        const int totalW = static_cast<int>(text.size()) * adv - scale;
        int x = (kW - totalW) / 2;
        for (char ch : text) {
            const uint8_t* rows = findGlyph(ch);
            for (int ry = 0; ry < 7; ++ry) {
                for (int rx = 0; rx < 5; ++rx) {
                    if (rows[ry] & (1u << (4 - rx)))
                        fillRect(fb, x + rx * scale, y + ry * scale, scale, scale, color);
                }
            }
            x += adv;
        }
    }

public:
    void open() {
        try {
            video_ = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, nullptr);
            if (video_ < 0) return;
            constexpr size_t alignment = 2 * 1024 * 1024;
            constexpr size_t bytes = static_cast<size_t>(kW) * kH * 4;
            allocation_ = (bytes * 2 + alignment - 1) & ~(alignment - 1);
            if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), allocation_, alignment, 3, &offset_) < 0 ||
                sceKernelMapDirectMemory(&memory_, allocation_, 0x33, 0, offset_, alignment) < 0) {
                close();
                return;
            }
            std::memset(memory_, 0, allocation_);
            buffers_[0] = memory_;
            buffers_[1] = static_cast<char*>(memory_) + bytes;
            OrbisVideoOutBufferAttribute attr{};
            sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, kW, kH, kW);
            if (sceVideoOutRegisterBuffers(video_, 0, buffers_, 2, &attr) < 0) {
                close();
                return;
            }
            sceVideoOutSetFlipRate(video_, 1);
            ready_ = true;
        } catch (...) {
            close();
        }
    }

    void close() {
        ready_ = false;
        if (video_ >= 0) { sceVideoOutClose(video_); video_ = -1; }
        if (memory_) { sceKernelMunmap(memory_, allocation_); memory_ = nullptr; }
        if (allocation_) { sceKernelReleaseDirectMemory(offset_, allocation_); allocation_ = 0; offset_ = 0; }
        buffers_[0] = buffers_[1] = nullptr;
    }

    ~LoaderScreen() { close(); }

    void show(const std::string& status, const std::string& detail, int percent) {
        if (!ready_) return;
        const int pct = std::clamp(percent, 0, 100);
        auto* fb = static_cast<uint32_t*>(buffers_[active_]);

        // Deep Playarr navy backdrop.
        constexpr uint32_t kBg     = 0xFF061120u;
        constexpr uint32_t kCard   = 0xFF0E233Bu;
        constexpr uint32_t kBorder = 0xFF2FA8E8u;
        constexpr uint32_t kTrack  = 0xFF193554u;
        constexpr uint32_t kAccent = 0xFF38BDF8u;
        constexpr uint32_t kWhite  = 0xFFF1F5F9u;
        constexpr uint32_t kMuted  = 0xFF94A3B8u;

        fillRect(fb, 0, 0, kW, kH, kBg);

        // Centered status card.
        constexpr int cw = 960, ch = 360;
        const int cx = (kW - cw) / 2, cy = (kH - ch) / 2;
        fillRect(fb, cx + 6, cy + 8, cw, ch, 0xFF020810u);
        fillRect(fb, cx, cy, cw, ch, kCard);
        strokeRect(fb, cx, cy, cw, ch, 2, kBorder);

        drawTextCentered(fb, "PLAYARR", cy + 56, 8, kAccent);
        drawTextCentered(fb, status, cy + 150, 4, kWhite);

        // Progress bar.
        constexpr int bw = 760, bh = 22;
        const int bx = (kW - bw) / 2, by = cy + 218;
        fillRect(fb, bx, by, bw, bh, kTrack);
        const int fillW = (bw * pct) / 100;
        if (fillW > 0) fillRect(fb, bx, by, fillW, bh, kAccent);
        strokeRect(fb, bx, by, bw, bh, 2, 0xFF27547Du);

        drawTextCentered(fb, detail, cy + 272, 3, kMuted);

        if (sceVideoOutSubmitFlip(video_, active_, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame_) < 0) return;
        const uint64_t deadline = sceKernelGetProcessTime() + 1500000;
        OrbisVideoOutFlipStatus st{};
        while (sceVideoOutGetFlipStatus(video_, &st) == 0 && st.flipArg != frame_) {
            if (sceKernelGetProcessTime() > deadline) break;
            sceKernelUsleep(1000);
        }
        active_ ^= 1;
        ++frame_;
    }
};

off_t fileSizeBytes(const std::string& path) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return -1;
    const off_t sz = lseek(fd, 0, SEEK_END);
    close(fd);
    return sz;
}

void loaderLog(const std::string& dir, const std::string& msg) {
    const std::string path = dir + "/loader.log";
    const off_t sz = fileSizeBytes(path);
    const bool trunc = sz > 64 * 1024;
    if (FILE* f = std::fopen(path.c_str(), trunc ? "wb" : "ab")) {
        std::fprintf(f, "%s\n", msg.c_str());
        std::fclose(f);
    }
}

std::string trimSpace(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == '\n' || s[i] == '\r' || s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

bool fileExistsNonEmpty(const std::string& path) {
    return fileSizeBytes(path) >= static_cast<off_t>(kMinSelfBytes);
}

std::string readSmallText(const std::string& path) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return {};
    char buf[256];
    const ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return {};
    buf[n] = '\0';
    return std::string(buf, static_cast<size_t>(n));
}

bool writeBinaryAtomic(const std::string& path, const void* data, size_t size) {
    const std::string tmp = path + ".tmp";
    int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0) return false;
    const auto* p = static_cast<const unsigned char*>(data);
    size_t off = 0;
    while (off < size) {
        const ssize_t n = write(fd, p + off, size - off);
        if (n < 0) { close(fd); unlink(tmp.c_str()); return false; }
        off += static_cast<size_t>(n);
    }
    const bool ok = fsync(fd) == 0 && close(fd) == 0 && rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) unlink(tmp.c_str());
    return ok;
}

std::string readBinaryFile(const std::string& path, size_t maxBytes) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return {};
    std::string out;
    char buf[65536];
    for (;;) {
        const ssize_t n = read(fd, buf, sizeof(buf));
        if (n < 0) { close(fd); return {}; }
        if (n == 0) break;
        if (out.size() + static_cast<size_t>(n) > maxBytes) { close(fd); return {}; }
        out.append(buf, static_cast<size_t>(n));
    }
    close(fd);
    return out;
}

void saveInstalledMarkers(const std::string& dir, const std::string& sha, const std::string& tag) {
    if (!sha.empty()) atomicWrite(dir + "/Playarr.self.sha256", sha + "\n");
    if (!tag.empty()) atomicWrite(dir + "/Playarr.self.tag", tag + "\n");
}

bool tryDownloadSelf(const std::string& dir, const std::string& selfUrl, const std::string& expectedSha,
                     const std::string& newTag, const std::string& sourceLabel, LoaderScreen& screen) {
    const std::string dest = dir + "/Playarr.self";
    if (expectedSha.size() != 64) {
        loaderLog(dir, sourceLabel + ": missing/invalid sha256");
        return false;
    }
    const std::string localSha = parseSha256HexToken(readSmallText(dir + "/Playarr.self.sha256"));
    if (fileExistsNonEmpty(dest) && localSha == expectedSha) {
        loaderLog(dir, sourceLabel + ": up to date (" + expectedSha.substr(0, 12) + ")");
        return true;
    }
    const std::string srcUpper = sourceLabel == "github" ? "GITHUB" : "SERVER";
    loaderLog(dir, sourceLabel + ": downloading " + selfUrl);
    screen.show("DOWNLOADING UPDATE " + newTag, "SOURCE: " + srcUpper + "  0%", 5);

    std::string payload;
    int lastPct = 0;
    try {
        httpTransfer(selfUrl, [&](const void* chunk, size_t n, uint64_t total) {
            if (payload.size() + n > kMaxSelfBytes) return false;
            payload.append(static_cast<const char*>(chunk), n);
            if (total > 0) {
                const int dlPct = static_cast<int>((payload.size() * 100ULL) / total);
                if (dlPct >= lastPct + 5 || dlPct == 100) {
                    lastPct = dlPct;
                    const int barPct = 5 + (dlPct * 80) / 100;
                    screen.show("DOWNLOADING UPDATE " + newTag,
                                "SOURCE: " + srcUpper + "  " + std::to_string(dlPct) + "%", barPct);
                }
            }
            return true;
        }, false);
    } catch (const std::exception& e) {
        loaderLog(dir, sourceLabel + ": download failed: " + e.what());
        return false;
    }
    if (payload.size() < kMinSelfBytes) {
        loaderLog(dir, sourceLabel + ": payload too small (" + std::to_string(payload.size()) + ")");
        return false;
    }
    screen.show("VERIFYING UPDATE " + newTag, "CHECKING SHA-256 SIGNATURE...", 90);
    const std::string gotSha = sha256Hex(payload);
    if (gotSha != expectedSha) {
        loaderLog(dir, sourceLabel + ": SHA-256 mismatch! expected=" + expectedSha.substr(0, 12) + " got=" + gotSha.substr(0, 12));
        screen.show("UPDATE REJECTED", "SHA-256 MISMATCH", 0);
        return false;
    }
    if (!writeBinaryAtomic(dest, payload.data(), payload.size())) {
        loaderLog(dir, sourceLabel + ": atomic write failed");
        return false;
    }
    saveInstalledMarkers(dir, gotSha, newTag);
    const std::string niceSrc = sourceLabel == "github" ? "GitHub" : "Playarr Server";
    try { atomicWrite(dir + "/updated.notice", "Playarr updated to " + newTag + " from " + niceSrc + "!\n"); } catch (...) {}
    loaderLog(dir, sourceLabel + ": updated Playarr.self (" + std::to_string(payload.size()) + " bytes, " + newTag + ")");
    screen.show("UPDATE INSTALLED " + newTag, "STARTING NEW VERSION...", 100);
    return true;
}

bool tryUpdateFromServer(const std::string& dir, const Settings& settings, LoaderScreen& screen) {
    const std::string feedUrl = settings.sources.empty() ? std::string() : settings.sources[0].url;
    const std::string origin = serverOriginFromFeedUrl(feedUrl);
    if (origin.empty()) return false;
    screen.show("CHECKING PLAYARR SERVER...", "FALLBACK UPDATE CHECK", 25);
    std::string body;
    try {
        body = httpGet(origin + "/api/v1/client/release", 64 * 1024);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("server check failed: ") + e.what());
        return false;
    }
    Json root(cJSON_Parse(body.c_str()), cJSON_Delete);
    if (!root || !cJSON_IsObject(root.get())) return false;
    auto str = [&](const char* k) -> std::string {
        const auto* it = cJSON_GetObjectItemCaseSensitive(root.get(), k);
        return (it && cJSON_IsString(it)) ? it->valuestring : "";
    };
    const auto* rdy = cJSON_GetObjectItemCaseSensitive(root.get(), "self_local_ready");
    if (!rdy || !cJSON_IsTrue(rdy)) {
        loaderLog(dir, "server: self_local_ready=false (tag=" + str("tag") + ")");
        return false;
    }
    const std::string remoteSha = parseSha256HexToken(str("self_sha256"));
    const std::string remoteTag = str("tag");
    const std::string curTag = trimSpace(readSmallText(dir + "/Playarr.self.tag"));
    if (const auto cmpBundled = compareClientTags(remoteTag, PSGI_VERSION); cmpBundled && *cmpBundled <= 0) {
        loaderLog(dir, "server: skipped (remote " + remoteTag + " <= bundled " + PSGI_VERSION + ")");
        return true;
    }
    if (!curTag.empty() && curTag != "bundled") {
        if (const auto cmpCur = compareClientTags(remoteTag, curTag); cmpCur && *cmpCur <= 0) {
            loaderLog(dir, "server: up to date (remote " + remoteTag + " <= installed " + curTag + ")");
            return true;
        }
    }
    std::string url = str("bgft_self_download_url");
    if (url.empty()) url = str("self_download_url");
    if (!url.empty() && url[0] == '/') url = origin + url;
    if (url.empty()) return false;
    return tryDownloadSelf(dir, url, remoteSha, remoteTag, "server", screen);
}

bool tryUpdateFromGitHub(const std::string& dir, LoaderScreen& screen) {
    screen.show("CHECKING FOR UPDATES...", "GITHUB RELEASES", 20);
    std::string relJson;
    try {
        relJson = httpGet(kGitHubLatestReleaseApiUrl, 256 * 1024);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("github api failed: ") + e.what());
        return false;
    }
    const auto info = parseGitHubReleaseJson(relJson, PSGI_VERSION, false);
    if (info.tag.empty()) {
        loaderLog(dir, "github api: missing tag_name or invalid JSON");
        return false;
    }
    const std::string curTag = trimSpace(readSmallText(dir + "/Playarr.self.tag"));
    if (!info.available) {
        loaderLog(dir, "github: up to date (remote " + info.tag + " <= bundled " + PSGI_VERSION + ")");
        return true;
    }
    if (!curTag.empty() && curTag != "bundled") {
        if (const auto cmpCur = compareClientTags(info.tag, curTag); cmpCur && *cmpCur <= 0) {
            loaderLog(dir, "github: up to date (remote " + info.tag + " <= installed " + curTag + ")");
            return true;
        }
    }
    if (!info.selfReady) {
        loaderLog(dir, "github: release " + info.tag + " missing Playarr.self");
        return false;
    }
    std::string remoteSha = info.selfSha256;
    if (remoteSha.empty()) {
        if (info.selfShaUrl.empty()) {
            loaderLog(dir, "github: release " + info.tag + " missing Playarr.self digest and Playarr.self.sha256");
            return false;
        }
        std::string shaBody;
        try {
            shaBody = httpGet(info.selfShaUrl, 4096);
        } catch (const std::exception& e) {
            loaderLog(dir, std::string("github sha download failed: ") + e.what());
            return false;
        }
        remoteSha = parseSha256HexToken(shaBody);
    } else {
        loaderLog(dir, "github: using api digest for " + info.tag);
    }
    return tryDownloadSelf(dir, info.selfDownloadUrl, remoteSha, info.tag, "github", screen);
}

void ensureBundledFallback(const std::string& dir, const std::string& bundledVer, const std::string& bundledSelfBytes) {
    const std::string dest = dir + "/Playarr.self";
    const std::string localPkgVer = trimSpace(readSmallText(dir + "/Playarr.self.pkgver"));
    const bool pkgUpdated = !bundledVer.empty() && bundledVer != localPkgVer;
    if (fileExistsNonEmpty(dest) && !pkgUpdated) return;

    if (bundledSelfBytes.size() < kMinSelfBytes) {
        loaderLog(dir, "bundled /app0/Playarr.self missing or too small (" + std::to_string(bundledSelfBytes.size()) + " bytes)");
        return;
    }
    if (writeBinaryAtomic(dest, bundledSelfBytes.data(), bundledSelfBytes.size())) {
        const std::string sha = sha256Hex(bundledSelfBytes);
        saveInstalledMarkers(dir, sha, "bundled");
        if (!bundledVer.empty()) atomicWrite(dir + "/Playarr.self.pkgver", bundledVer + "\n");
        loaderLog(dir, "installed bundled Playarr.self (" + std::to_string(bundledSelfBytes.size()) + " bytes, pkgver=" + bundledVer + ")");
    } else {
        loaderLog(dir, "failed writing bundled Playarr.self");
    }
}
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    (void)argc; (void)argv;
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    sceSystemServiceHideSplashScreen();

    LoaderScreen screen;
    screen.open();
    screen.show("STARTING PLAYARR...", std::string("VERSION ") + PSGI_VERSION, 10);

    // Read ALL sandbox /app0 resources BEFORE libjbc changes the filesystem root.
    const std::string bundledVer = trimSpace(readSmallText(kBundledVerPath));
    std::string bundledSelfBytes = readBinaryFile(kBundledSelfApp0, kMaxSelfBytes);
    try { prepareHttpTrust(); } catch (...) {}
    try { prepareConsole(); } catch (...) {
        screen.close();
        return finishApplication(1);
    }

    const std::string dir = applicationDataDirectory();
    loaderLog(dir, "=== Playarr-Loader start (pkgver=" + bundledVer + ", bundled=" + std::to_string(bundledSelfBytes.size()) + ") ===");

    Settings settings;
    try {
        settings = loadSettings(dir);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("loadSettings warning: ") + e.what());
    }

    ensureBundledFallback(dir, bundledVer, bundledSelfBytes);
    bundledSelfBytes.clear();
    bundledSelfBytes.shrink_to_fit();

    if (!tryUpdateFromGitHub(dir, screen)) {
        (void)tryUpdateFromServer(dir, settings, screen);
    }

    const std::string targetSelf = dir + "/Playarr.self";
    const off_t targetSz = fileSizeBytes(targetSelf);
    if (targetSz < static_cast<off_t>(kMinSelfBytes)) {
        loaderLog(dir, "FATAL: no Playarr.self available to launch (size=" + std::to_string(targetSz) + ")");
        screen.close();
        return finishApplication(1);
    }

    screen.show("LAUNCHING PLAYARR...", "READY", 100);
    loaderLog(dir, "Launching " + targetSelf + " (" + std::to_string(targetSz) + " bytes)");
    screen.close();
    restoreConsoleCredentials();
    const int rc = sceSystemServiceLoadExec(targetSelf.c_str(), nullptr);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "LoadExec failed: 0x%08X", static_cast<unsigned>(rc));
    loaderLog(dir, buf);
    return finishApplication(1);
}
