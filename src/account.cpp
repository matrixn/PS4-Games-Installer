#include "account.hpp"
#include "json.hpp"
#include "settings.hpp"
#include "sfo.hpp"
#include "storage.hpp"
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace psgi {
namespace {
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

std::string generateDeviceId() {
    uint32_t v1 = static_cast<uint32_t>(std::time(nullptr));
    uint32_t v2 = static_cast<uint32_t>(getpid()) ^ (v1 * 2654435761u);
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd >= 0) {
        (void)read(fd, &v1, sizeof(v1));
        (void)read(fd, &v2, sizeof(v2));
        close(fd);
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "PS4-%04X%04X", v1 & 0xFFFFu, v2 & 0xFFFFu);
    return buf;
}

std::string isoTime(time_t t) {
    struct tm buf{};
    if (!gmtime_r(&t, &buf)) return {};
    char out[32];
    std::snprintf(out, sizeof(out), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  buf.tm_year + 1900, buf.tm_mon + 1, buf.tm_mday,
                  buf.tm_hour, buf.tm_min, buf.tm_sec);
    return out;
}

uint64_t fnv1aUpdate(uint64_t h, const std::string& s) {
    for (unsigned char ch : s) {
        h ^= ch;
        h *= 1099511628211ULL;
    }
    return h;
}
}

std::string serverOriginFromFeedUrl(const std::string& feedUrl) {
    const auto scheme = feedUrl.find("://");
    if (scheme == std::string::npos) return {};
    const auto slash = feedUrl.find('/', scheme + 3);
    if (slash == std::string::npos) return feedUrl;
    return feedUrl.substr(0, slash);
}

AccountState loadAccountState(const std::string& directory) {
    AccountState s;
    const std::string path = directory + "/account.json";
    try {
        const auto text = readFile(path, 64 * 1024);
        Json root(cJSON_Parse(text.c_str()), cJSON_Delete);
        if (root && cJSON_IsObject(root.get())) {
            auto getStr = [&](const char* key) -> std::string {
                const auto* item = cJSON_GetObjectItemCaseSensitive(root.get(), key);
                return item && cJSON_IsString(item) ? std::string(item->valuestring) : std::string();
            };
            s.deviceId = getStr("device_id");
            const auto name = getStr("device_name");
            if (!name.empty()) s.deviceName = name;
            s.deviceToken = getStr("device_token");
            s.userEmail = getStr("user_email");
            s.userName = getStr("user_name");
            s.pairingCode = getStr("pairing_code");
            s.pairingExpiresAt = getStr("pairing_expires_at");
            s.verificationUrl = getStr("verification_url");
        }
    } catch (...) {}
    if (s.deviceId.empty()) {
        s.deviceId = generateDeviceId();
        try { saveAccountState(directory, s); } catch (...) {}
    }
    return s;
}

void saveAccountState(const std::string& directory, const AccountState& state) {
    Json root(cJSON_CreateObject(), cJSON_Delete);
    cJSON_AddStringToObject(root.get(), "device_id", state.deviceId.c_str());
    cJSON_AddStringToObject(root.get(), "device_name", state.deviceName.c_str());
    cJSON_AddStringToObject(root.get(), "device_token", state.deviceToken.c_str());
    cJSON_AddStringToObject(root.get(), "user_email", state.userEmail.c_str());
    cJSON_AddStringToObject(root.get(), "user_name", state.userName.c_str());
    cJSON_AddStringToObject(root.get(), "pairing_code", state.pairingCode.c_str());
    cJSON_AddStringToObject(root.get(), "pairing_expires_at", state.pairingExpiresAt.c_str());
    cJSON_AddStringToObject(root.get(), "verification_url", state.verificationUrl.c_str());
    char* raw = cJSON_PrintUnformatted(root.get());
    if (!raw) return;
    std::string out(raw);
    cJSON_free(raw);
    atomicWrite(directory + "/account.json", out);
}

LocalSaveMeta scanLocalSaveMeta(const std::string& titleId) {
    LocalSaveMeta meta;
#ifdef PSGI_HOST
    (void)titleId;
    return meta;
#else
    if (!validTitleId(titleId)) return meta;
    DIR* users = opendir("/user/home");
    if (!users) return meta;
    uint64_t hash = 14695981039346656037ULL;
    time_t newest = 0;
    while (auto* u = readdir(users)) {
        const std::string uid = u->d_name;
        if (uid.empty() || uid[0] == '.') continue;
        const std::string saveDir = "/user/home/" + uid + "/savedata/" + titleId;
        DIR* sd = opendir(saveDir.c_str());
        if (!sd) continue;
        while (auto* f = readdir(sd)) {
            const std::string fname = f->d_name;
            if (fname.empty() || fname[0] == '.') continue;
            struct stat st{};
            if (stat((saveDir + "/" + fname).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
            meta.files++;
            meta.size += static_cast<uint64_t>(st.st_size);
            if (st.st_mtime > newest) newest = st.st_mtime;
            hash = fnv1aUpdate(hash, uid + "/" + fname + ":" + std::to_string(st.st_size) + ":" + std::to_string(st.st_mtime) + ";");
        }
        closedir(sd);
    }
    closedir(users);
    if (meta.files > 0) {
        char hx[20];
        std::snprintf(hx, sizeof(hx), "%016llx", static_cast<unsigned long long>(hash));
        meta.hash = hx;
        if (newest > 0) meta.updatedAt = isoTime(newest);
    }
    return meta;
#endif
}

std::string buildConsoleSyncJson(const AccountState& state,
                                 const std::string& firmware,
                                 const std::string& appVersion,
                                 const std::vector<Entry>& installed) {
    Json root(cJSON_CreateObject(), cJSON_Delete);
    cJSON_AddStringToObject(root.get(), "console_id", state.deviceId.c_str());
    cJSON_AddStringToObject(root.get(), "name", state.deviceName.c_str());
    if (!firmware.empty()) cJSON_AddStringToObject(root.get(), "firmware", firmware.c_str());
    if (!appVersion.empty()) cJSON_AddStringToObject(root.get(), "app_version", appVersion.c_str());
    cJSON* arr = cJSON_AddArrayToObject(root.get(), "installed");
    for (const auto& e : installed) {
        cJSON* obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "title_id", e.titleId.c_str());
        cJSON_AddStringToObject(obj, "name", e.name.c_str());
        if (!e.version.empty()) cJSON_AddStringToObject(obj, "version", e.version.c_str());
        if (e.installedSize) cJSON_AddNumberToObject(obj, "size", static_cast<double>(e.installedSize));
        const auto sm = scanLocalSaveMeta(e.titleId);
        if (sm.files > 0) {
            cJSON_AddStringToObject(obj, "save_hash", sm.hash.c_str());
            cJSON_AddNumberToObject(obj, "save_size", static_cast<double>(sm.size));
            cJSON_AddNumberToObject(obj, "save_files", sm.files);
            if (!sm.updatedAt.empty()) cJSON_AddStringToObject(obj, "save_updated_at", sm.updatedAt.c_str());
        }
        cJSON_AddItemToArray(arr, obj);
    }
    char* raw = cJSON_PrintUnformatted(root.get());
    if (!raw) return "{}";
    std::string out(raw);
    cJSON_free(raw);
    return out;
}

std::string buildClientErrorJson(const AccountState& state,
                                 const std::string& title,
                                 const std::string& message) {
    Json root(cJSON_CreateObject(), cJSON_Delete);
    cJSON_AddStringToObject(root.get(), "device_id", state.deviceId.c_str());
    cJSON_AddStringToObject(root.get(), "title", title.c_str());
    cJSON_AddStringToObject(root.get(), "message", message.substr(0, 1024).c_str());
    char* raw = cJSON_PrintUnformatted(root.get());
    if (!raw) return "{}";
    std::string out(raw);
    cJSON_free(raw);
    return out;
}
}
