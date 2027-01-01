// Playarr-Loader: Store-Loader-style bootloader that checks GitHub Releases
// (with Playarr Server HTTP LAN fallback), renders a native anti-aliased
// Playarr-themed progress screen (Canvas + FreeType + SDF rounded cards + icon),
// verifies SHA-256, records a one-shot startup notice, and launches
// Playarr.self via sceSystemServiceLoadExec.
#include "account.hpp"
#include "artwork.hpp"
#include "canvas.hpp"
#include "json.hpp"
#include "platform.hpp"
#include "revision.hpp"
#include "settings.hpp"
#include "sha256.hpp"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
#include <algorithm>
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
constexpr const char* kBundledVerPath  = "/app0/assets/self-version.txt";
constexpr const char* kFontPath        = "/app0/assets/font.ttf";
constexpr const char* kIconPath        = "/app0/assets/icon.png";
constexpr size_t kMaxSelfBytes = 32u * 1024u * 1024u;
constexpr size_t kMinSelfBytes = 16u * 1024u;

// Playarr UI palette (matches src/render.cpp).
constexpr uint32_t kWhite  = 0xf2f7ff;
constexpr uint32_t kMuted  = 0x9bbdd8;
constexpr uint32_t kAccent = 0x7ae5e0;
constexpr uint32_t kBlue   = 0x267bb8;
constexpr uint32_t kPanel  = 0x102c49;

Image loadPngBytes(const std::string& bytes) {
    Image img;
    if (bytes.empty()) return img;
    int w = 0, h = 0, ch = 0;
    unsigned char* raw = stbi_load_from_memory(
        reinterpret_cast<const unsigned char*>(bytes.data()),
        static_cast<int>(bytes.size()), &w, &h, &ch, 4);
    if (!raw || w <= 0 || h <= 0) {
        if (raw) stbi_image_free(raw);
        return img;
    }
    img.width = w;
    img.height = h;
    img.pixels.resize(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < img.pixels.size(); ++i) {
        const unsigned r = raw[i * 4 + 0];
        const unsigned g = raw[i * 4 + 1];
        const unsigned b = raw[i * 4 + 2];
        const unsigned a = raw[i * 4 + 3];
        img.pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    stbi_image_free(raw);
    return img;
}

class LoaderScreen {
    static constexpr int kW = Canvas::Width;
    static constexpr int kH = Canvas::Height;
    std::unique_ptr<Canvas> canvas_;
    std::vector<uint32_t> backdrop_;
    Image icon_;
    int video_ = -1;
    off_t offset_ = 0;
    size_t allocation_ = 0;
    void* memory_ = nullptr;
    void* buffers_[2]{nullptr, nullptr};
    int active_ = 0;
    int64_t frame_ = 0;
    bool ready_ = false;

    void buildBackdrop() {
        if (!canvas_) return;
        canvas_->background(0.0, false);

        // Centered soft radial ambient glow behind the glass card.
        constexpr int cw = 920, ch = 460;
        const int cx = (kW - cw) / 2;
        const int cy = (kH - ch) / 2 - 10;

        // Soft layered card shadow.
        canvas_->rounded(cx - 2, cy + 16, cw + 4, ch + 8, 36, 0x010914, 110);
        canvas_->rounded(cx + 2, cy + 10, cw - 4, ch + 2, 32, 0x020c1b, 145);

        // Translucent Playarr glass card.
        canvas_->rounded(cx, cy, cw, ch, 28, kPanel, 232);
        canvas_->strokeRounded(cx, cy, cw, ch, 28, 2, kAccent, 115);

        // Subtle top inner sheen bar.
        canvas_->rounded(cx + 40, cy + 1, cw - 80, 2, 1, kAccent, 90);

        // Playarr icon in a sleek rounded frame with subtle accent ring.
        constexpr int iconSz = 124;
        const int ix = (kW - iconSz) / 2;
        const int iy = cy + 44;
        canvas_->rounded(ix - 8, iy - 8, iconSz + 16, iconSz + 16, 30, kAccent, 30);
        canvas_->strokeRounded(ix - 4, iy - 4, iconSz + 8, iconSz + 8, 26, 2, kAccent, 130);
        if (icon_.width > 0 && icon_.height > 0) {
            canvas_->imageRounded(icon_, ix, iy, iconSz, iconSz, 22, 255, true);
        } else {
            canvas_->rounded(ix, iy, iconSz, iconSz, 22, kBlue, 255);
        }

        // Brand title.
        canvas_->boldText("Playarr", (kW - canvas_->textWidth("Playarr", 48)) / 2, cy + 236, 48, kWhite);

        // Small quiet footer inside card.
        const std::string footer = std::string("Playarr Launcher  •  ") + PSGI_VERSION;
        canvas_->text(footer, (kW - canvas_->textWidth(footer, 18)) / 2, cy + ch - 26, 18, kMuted, cw - 80, 175);

        backdrop_ = canvas_->pixels;
    }

public:
    // Must be called BEFORE prepareConsole() (libjbc) while /app0 is readable.
    void prepareAssets() {
        try {
            icon_ = loadPngBytes(readFile(kIconPath, 2 * 1024 * 1024));
        } catch (...) {}
        try {
            canvas_ = std::make_unique<Canvas>(kFontPath);
            buildBackdrop();
        } catch (...) {
            canvas_.reset();
        }
    }

    void open() {
        if (!canvas_ || backdrop_.size() != static_cast<size_t>(kW) * kH) return;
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
        if (!ready_ || !canvas_) return;
        const int pct = std::clamp(percent, 0, 100);
        canvas_->pixels = backdrop_;

        constexpr int cw = 920, ch = 460;
        const int cy = (kH - ch) / 2 - 10;

        // Status headline.
        const int statusW = canvas_->textWidth(status, 26);
        canvas_->text(status, (kW - statusW) / 2, cy + 292, 26, kWhite, cw - 96);

        // Smooth pill-shaped progress bar.
        constexpr int bw = 680, bh = 16;
        const int bx = (kW - bw) / 2;
        const int by = cy + 324;
        canvas_->rounded(bx, by, bw, bh, bh / 2, 0x0a1c30, 230);
        canvas_->strokeRounded(bx, by, bw, bh, bh / 2, 1, kAccent, 70);
        if (pct > 0) {
            const int fillW = std::max(bh, (bw * pct) / 100);
            canvas_->rounded(bx, by, fillW, bh, bh / 2, kBlue, 255);
            canvas_->rounded(bx, by, fillW, bh, bh / 2, kAccent, 185);
            if (fillW > 20) {
                canvas_->rounded(bx + 6, by + 2, fillW - 12, 4, 2, kWhite, 90);
            }
        }

        // Detail line (left) & percentage (right) aligned cleanly with bar.
        canvas_->text(detail, bx, by + 44, 19, kMuted, bw - 90);
        const std::string pctText = std::to_string(pct) + "%";
        canvas_->text(pctText, bx + bw - canvas_->textWidth(pctText, 19), by + 44, 19, kAccent);

        std::memcpy(buffers_[active_], canvas_->pixels.data(), canvas_->pixels.size() * 4);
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
    const std::string niceSrc = sourceLabel == "github" ? "GitHub" : "Playarr Server";
    loaderLog(dir, sourceLabel + ": downloading " + selfUrl);
    screen.show("Downloading update " + newTag, "From " + niceSrc, 5);

    std::string payload;
    int lastPct = 0;
    try {
        httpTransfer(selfUrl, [&](const void* chunk, size_t n, uint64_t total) {
            if (payload.size() + n > kMaxSelfBytes) return false;
            payload.append(static_cast<const char*>(chunk), n);
            if (total > 0) {
                const int dlPct = static_cast<int>((payload.size() * 100ULL) / total);
                if (dlPct >= lastPct + 4 || dlPct == 100) {
                    lastPct = dlPct;
                    const int barPct = 5 + (dlPct * 80) / 100;
                    const double mbDone = double(payload.size()) / (1024.0 * 1024.0);
                    const double mbTotal = double(total) / (1024.0 * 1024.0);
                    char detail[96];
                    std::snprintf(detail, sizeof(detail), "From %s  •  %.1f / %.1f MB", niceSrc.c_str(), mbDone, mbTotal);
                    screen.show("Downloading update " + newTag, detail, barPct);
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
    screen.show("Verifying update " + newTag, "Checking SHA-256 signature...", 90);
    const std::string gotSha = sha256Hex(payload);
    if (gotSha != expectedSha) {
        loaderLog(dir, sourceLabel + ": SHA-256 mismatch! expected=" + expectedSha.substr(0, 12) + " got=" + gotSha.substr(0, 12));
        screen.show("Update rejected", "SHA-256 verification failed", 0);
        return false;
    }
    if (!writeBinaryAtomic(dest, payload.data(), payload.size())) {
        loaderLog(dir, sourceLabel + ": atomic write failed");
        return false;
    }
    saveInstalledMarkers(dir, gotSha, newTag);
    try { atomicWrite(dir + "/updated.notice", "Playarr updated to " + newTag + " from " + niceSrc + "!\n"); } catch (...) {}
    loaderLog(dir, sourceLabel + ": updated Playarr.self (" + std::to_string(payload.size()) + " bytes, " + newTag + ")");
    screen.show("Update installed — " + newTag, "Starting new version...", 100);
    return true;
}

bool tryUpdateFromServer(const std::string& dir, const Settings& settings, LoaderScreen& screen) {
    const std::string feedUrl = settings.sources.empty() ? std::string() : settings.sources[0].url;
    const std::string origin = serverOriginFromFeedUrl(feedUrl);
    if (origin.empty()) return false;
    screen.show("Checking Playarr Server...", "Fallback update check", 25);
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
    screen.show("Checking for updates...", "GitHub Releases", 20);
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

    // Read ALL sandbox /app0 resources (font, icon, Playarr.self, version) BEFORE libjbc changes root.
    LoaderScreen screen;
    screen.prepareAssets();
    screen.open();
    screen.show("Starting Playarr...", "Checking environment", 10);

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

    screen.show("Launching Playarr...", "Ready", 100);
    loaderLog(dir, "Launching " + targetSelf + " (" + std::to_string(targetSz) + " bytes)");
    screen.close();
    restoreConsoleCredentials();
    const int rc = sceSystemServiceLoadExec(targetSelf.c_str(), nullptr);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "LoadExec failed: 0x%08X", static_cast<unsigned>(rc));
    loaderLog(dir, buf);
    return finishApplication(1);
}
