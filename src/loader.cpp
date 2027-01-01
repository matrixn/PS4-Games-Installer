// Playarr-Loader: tiny Store-Loader-style bootloader that updates Playarr.self
// via Playarr Server (HTTP LAN) or direct GitHub Releases with SHA-256 verification,
// then hot-executes /data/PS4-Game-Installer/Playarr.self via sceSystemServiceLoadExec.
#include "account.hpp"
#include "json.hpp"
#include "platform.hpp"
#include "settings.hpp"
#include "sha256.hpp"
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>

namespace {
using namespace psgi;
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

constexpr const char* kBundledSelfSandbox = "/mnt/sandbox/PGIN00001_000/app0/Playarr.self";
constexpr const char* kBundledSelfApp0 = "/app0/Playarr.self";
constexpr const char* kBundledVerPath = "/app0/assets/self-version.txt";
constexpr const char* kGitHubShaUrl = "https://github.com/matrixn/PS4-Games-Installer/releases/latest/download/Playarr.self.sha256";
constexpr const char* kGitHubSelfUrl = "https://github.com/matrixn/PS4-Games-Installer/releases/latest/download/Playarr.self";
constexpr size_t kMaxSelfBytes = 32u * 1024u * 1024u;
constexpr size_t kMinSelfBytes = 16u * 1024u;

void loaderLog(const std::string& dir, const std::string& msg) {
    const std::string path = dir + "/loader.log";
    struct stat st{};
    const bool trunc = stat(path.c_str(), &st) == 0 && st.st_size > 64 * 1024;
    if (FILE* f = std::fopen(path.c_str(), trunc ? "wb" : "ab")) {
        std::fprintf(f, "%s\n", msg.c_str());
        std::fclose(f);
    }
}

bool fileExistsNonEmpty(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= static_cast<off_t>(kMinSelfBytes);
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

bool copyFileAtomic(const std::string& src, const std::string& dst) {
    int in = open(src.c_str(), O_RDONLY);
    if (in < 0) return false;
    const std::string tmp = dst + ".tmp";
    int out = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (out < 0) { close(in); return false; }
    unsigned char buf[65536];
    bool ok = true;
    for (;;) {
        const ssize_t r = read(in, buf, sizeof(buf));
        if (r == 0) break;
        if (r < 0) { ok = false; break; }
        ssize_t off = 0;
        while (off < r) {
            const ssize_t w = write(out, buf + off, static_cast<size_t>(r - off));
            if (w <= 0) { ok = false; break; }
            off += w;
        }
        if (!ok) break;
    }
    close(in);
    if (ok) ok = fsync(out) == 0;
    if (close(out) != 0) ok = false;
    if (ok) ok = rename(tmp.c_str(), dst.c_str()) == 0;
    if (!ok) unlink(tmp.c_str());
    return ok;
}

std::string sha256OfFile(const std::string& path) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return {};
    Sha256 h;
    unsigned char buf[65536];
    for (;;) {
        const ssize_t n = read(fd, buf, sizeof(buf));
        if (n < 0) { close(fd); return {}; }
        if (n == 0) break;
        h.update(buf, static_cast<size_t>(n));
    }
    close(fd);
    return h.hexDigest();
}

void saveInstalledMarkers(const std::string& dir, const std::string& sha, const std::string& tag) {
    if (!sha.empty()) atomicWrite(dir + "/Playarr.self.sha256", sha + "\n");
    if (!tag.empty()) atomicWrite(dir + "/Playarr.self.tag", tag + "\n");
}

bool tryDownloadSelf(const std::string& dir, const std::string& selfUrl, const std::string& expectedSha, const std::string& newTag, const std::string& sourceLabel) {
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
    loaderLog(dir, sourceLabel + ": downloading " + selfUrl);
    std::string payload;
    try {
        payload = httpGet(selfUrl, kMaxSelfBytes);
    } catch (const std::exception& e) {
        loaderLog(dir, sourceLabel + ": download failed: " + e.what());
        return false;
    }
    if (payload.size() < kMinSelfBytes) {
        loaderLog(dir, sourceLabel + ": payload too small (" + std::to_string(payload.size()) + ")");
        return false;
    }
    const std::string gotSha = sha256Hex(payload);
    if (gotSha != expectedSha) {
        loaderLog(dir, sourceLabel + ": SHA-256 mismatch! expected=" + expectedSha.substr(0, 12) + " got=" + gotSha.substr(0, 12));
        return false;
    }
    if (!writeBinaryAtomic(dest, payload.data(), payload.size())) {
        loaderLog(dir, sourceLabel + ": atomic write failed");
        return false;
    }
    saveInstalledMarkers(dir, gotSha, newTag);
    loaderLog(dir, sourceLabel + ": updated Playarr.self (" + std::to_string(payload.size()) + " bytes, " + newTag + ")");
    return true;
}

bool tryUpdateFromServer(const std::string& dir, const Settings& settings) {
    const std::string feedUrl = settings.sources.empty() ? std::string() : settings.sources[0].url;
    const std::string origin = serverOriginFromFeedUrl(feedUrl);
    if (origin.empty()) return false;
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
    if (!rdy || !cJSON_IsTrue(rdy)) return false;
    const std::string remoteSha = parseSha256HexToken(str("self_sha256"));
    const std::string remoteTag = str("tag");
    std::string url = str("bgft_self_download_url");
    if (url.empty()) url = str("self_download_url");
    if (!url.empty() && url[0] == '/') url = origin + url;
    if (url.empty()) return false;
    return tryDownloadSelf(dir, url, remoteSha, remoteTag, "server");
}

bool tryUpdateFromGitHub(const std::string& dir) {
    std::string shaBody;
    try {
        shaBody = httpGet(kGitHubShaUrl, 4096);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("github check failed: ") + e.what());
        return false;
    }
    const std::string remoteSha = parseSha256HexToken(shaBody);
    return tryDownloadSelf(dir, kGitHubSelfUrl, remoteSha, "github-latest", "github");
}

void ensureBundledFallback(const std::string& dir, const std::string& bundledVer) {
    const std::string dest = dir + "/Playarr.self";
    const std::string localPkgVer = readSmallText(dir + "/Playarr.self.pkgver");
    const bool pkgUpdated = !bundledVer.empty() && bundledVer != localPkgVer;
    if (fileExistsNonEmpty(dest) && !pkgUpdated) return;

    const char* src = fileExistsNonEmpty(kBundledSelfSandbox) ? kBundledSelfSandbox
                    : fileExistsNonEmpty(kBundledSelfApp0) ? kBundledSelfApp0 : nullptr;
    if (!src) {
        loaderLog(dir, "bundled Playarr.self not found");
        return;
    }
    if (copyFileAtomic(src, dest)) {
        const std::string sha = sha256OfFile(dest);
        saveInstalledMarkers(dir, sha, "bundled");
        if (!bundledVer.empty()) atomicWrite(dir + "/Playarr.self.pkgver", bundledVer);
        loaderLog(dir, "copied bundled Playarr.self from " + std::string(src));
    } else {
        loaderLog(dir, "failed copying bundled Playarr.self");
    }
}
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    (void)argc; (void)argv;
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    sceSystemServiceHideSplashScreen();

    // Read sandbox /app0 resources BEFORE libjbc changes the filesystem root.
    const std::string bundledVer = readSmallText(kBundledVerPath);
    try { prepareHttpTrust(); } catch (...) {}
    try { prepareConsole(); } catch (...) {
        return finishApplication(1);
    }

    const std::string dir = applicationDataDirectory();
    loaderLog(dir, "=== Playarr-Loader start ===");

    Settings settings;
    try {
        // First-boot branded PKG seeds config.json with PSGI_DEFAULT_SERVER_URL automatically.
        settings = loadSettings(dir);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("loadSettings warning: ") + e.what());
    }

    ensureBundledFallback(dir, bundledVer);

    // 1. Fast LAN-first check via Playarr Server (plain HTTP when configured).
    // 2. Direct GitHub Releases fallback (HTTPS via packaged cacert.pem).
    if (!tryUpdateFromServer(dir, settings)) {
        (void)tryUpdateFromGitHub(dir);
    }

    const std::string targetSelf = dir + "/Playarr.self";
    if (!fileExistsNonEmpty(targetSelf)) {
        loaderLog(dir, "FATAL: no Playarr.self available to launch");
        return finishApplication(1);
    }

    loaderLog(dir, "Launching " + targetSelf);
    restoreConsoleCredentials();
    const int rc = sceSystemServiceLoadExec(targetSelf.c_str(), nullptr);
    // Only reached if LoadExec itself failed.
    char buf[64];
    std::snprintf(buf, sizeof(buf), "LoadExec failed: 0x%08X", static_cast<unsigned>(rc));
    loaderLog(dir, buf);
    return finishApplication(1);
}
