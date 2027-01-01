// Playarr-Loader: tiny Store-Loader-style bootloader that updates Playarr.self
// via Playarr Server (HTTP LAN) or direct GitHub Releases with SHA-256 verification,
// then hot-executes /data/PS4-Game-Installer/Playarr.self via sceSystemServiceLoadExec.
#include "account.hpp"
#include "json.hpp"
#include "platform.hpp"
#include "revision.hpp"
#include "settings.hpp"
#include "sha256.hpp"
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

namespace {
using namespace psgi;
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

constexpr const char* kBundledSelfApp0 = "/app0/Playarr.self";
constexpr const char* kBundledVerPath = "/app0/assets/self-version.txt";
constexpr const char* kGitHubApiLatest = "https://api.github.com/repos/matrixn/PS4-Games-Installer/releases/latest";
constexpr size_t kMaxSelfBytes = 32u * 1024u * 1024u;
constexpr size_t kMinSelfBytes = 16u * 1024u;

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
    if (!rdy || !cJSON_IsTrue(rdy)) {
        loaderLog(dir, "server: self_local_ready=false (tag=" + str("tag") + ")");
        return false;
    }
    const std::string remoteSha = parseSha256HexToken(str("self_sha256"));
    const std::string remoteTag = str("tag");
    const std::string curTag = trimSpace(readSmallText(dir + "/Playarr.self.tag"));
    // Never downgrade a newer local/bundled build to an older mirrored release.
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
    return tryDownloadSelf(dir, url, remoteSha, remoteTag, "server");
}

bool tryUpdateFromGitHub(const std::string& dir) {
    std::string relJson;
    try {
        relJson = httpGet(kGitHubApiLatest, 256 * 1024);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("github api failed: ") + e.what());
        return false;
    }
    Json root(cJSON_Parse(relJson.c_str()), cJSON_Delete);
    if (!root || !cJSON_IsObject(root.get())) {
        loaderLog(dir, "github api: invalid JSON");
        return false;
    }
    auto strObj = [](const cJSON* obj, const char* k) -> std::string {
        const auto* it = cJSON_GetObjectItemCaseSensitive(obj, k);
        return (it && cJSON_IsString(it)) ? it->valuestring : "";
    };
    const std::string remoteTag = strObj(root.get(), "tag_name");
    const std::string curTag = trimSpace(readSmallText(dir + "/Playarr.self.tag"));
    if (remoteTag.empty()) {
        loaderLog(dir, "github api: missing tag_name");
        return false;
    }
    if (const auto cmpBundled = compareClientTags(remoteTag, PSGI_VERSION); cmpBundled && *cmpBundled <= 0) {
        loaderLog(dir, "github: up to date (remote " + remoteTag + " <= bundled " + PSGI_VERSION + ")");
        return true;
    }
    if (!curTag.empty() && curTag != "bundled") {
        if (const auto cmpCur = compareClientTags(remoteTag, curTag); cmpCur && *cmpCur <= 0) {
            loaderLog(dir, "github: up to date (remote " + remoteTag + " <= installed " + curTag + ")");
            return true;
        }
    }
    std::string selfUrl, shaUrl;
    const auto* assets = cJSON_GetObjectItemCaseSensitive(root.get(), "assets");
    if (cJSON_IsArray(assets)) {
        for (const auto* it = assets->child; it; it = it->next) {
            const std::string name = strObj(it, "name");
            const std::string dl = strObj(it, "browser_download_url");
            if (name == "Playarr.self") selfUrl = dl;
            else if (name == "Playarr.self.sha256") shaUrl = dl;
        }
    }
    if (selfUrl.empty() || shaUrl.empty()) {
        loaderLog(dir, "github: release " + remoteTag + " missing Playarr.self or Playarr.self.sha256");
        return false;
    }
    std::string shaBody;
    try {
        shaBody = httpGet(shaUrl, 4096);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("github sha download failed: ") + e.what());
        return false;
    }
    const std::string remoteSha = parseSha256HexToken(shaBody);
    return tryDownloadSelf(dir, selfUrl, remoteSha, remoteTag, "github");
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

    // Read ALL sandbox /app0 resources BEFORE libjbc changes the filesystem root.
    const std::string bundledVer = trimSpace(readSmallText(kBundledVerPath));
    std::string bundledSelfBytes = readBinaryFile(kBundledSelfApp0, kMaxSelfBytes);
    try { prepareHttpTrust(); } catch (...) {}
    try { prepareConsole(); } catch (...) {
        return finishApplication(1);
    }

    const std::string dir = applicationDataDirectory();
    loaderLog(dir, "=== Playarr-Loader start (pkgver=" + bundledVer + ", bundled=" + std::to_string(bundledSelfBytes.size()) + ") ===");

    Settings settings;
    try {
        // First-boot branded PKG seeds config.json with PSGI_DEFAULT_SERVER_URL automatically.
        settings = loadSettings(dir);
    } catch (const std::exception& e) {
        loaderLog(dir, std::string("loadSettings warning: ") + e.what());
    }

    ensureBundledFallback(dir, bundledVer, bundledSelfBytes);
    bundledSelfBytes.clear();
    bundledSelfBytes.shrink_to_fit();

    // 1. Direct GitHub Releases check first (api.github.com + SHA-256).
    // 2. Playarr Server local mirror fallback (plain HTTP LAN).
    if (!tryUpdateFromGitHub(dir)) {
        (void)tryUpdateFromServer(dir, settings);
    }

    const std::string targetSelf = dir + "/Playarr.self";
    const off_t targetSz = fileSizeBytes(targetSelf);
    if (targetSz < static_cast<off_t>(kMinSelfBytes)) {
        loaderLog(dir, "FATAL: no Playarr.self available to launch (size=" + std::to_string(targetSz) + ")");
        return finishApplication(1);
    }

    loaderLog(dir, "Launching " + targetSelf + " (" + std::to_string(targetSz) + " bytes)");
    restoreConsoleCredentials();
    const int rc = sceSystemServiceLoadExec(targetSelf.c_str(), nullptr);
    // Only reached if LoadExec itself failed.
    char buf[64];
    std::snprintf(buf, sizeof(buf), "LoadExec failed: 0x%08X", static_cast<unsigned>(rc));
    loaderLog(dir, buf);
    return finishApplication(1);
}
