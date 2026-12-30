#include "video_player.hpp"
#include <cstdio>
#include <cstdint>
#include <cstring>

#ifndef PSGI_HOST
#include <orbis/CommonDialog.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

namespace {
void vpLog(const char* msg) {
    FILE* f = std::fopen("/data/PS4-Game-Installer/video-debug.log", "a");
    if (!f) return;
    std::fprintf(f, "%s\n", msg);
    std::fflush(f);
    std::fclose(f);
}

// 64-bit Orbis WebBrowserDialog parameter layout (mode=1 DEFAULT modal overlay).
struct WebBrowserDialogParam {
    OrbisCommonDialogBaseParam baseParam;
    size_t size;
    int32_t mode;
    int32_t userId;
    const char* url;
    void* callbackParam;
    const char* header;
    uint32_t parts;
    uint32_t headerWidth;
    uint32_t width;
    uint32_t height;
    int32_t positionX;
    int32_t positionY;
    uint32_t control;
    uint32_t imeParam;
    uint8_t reserved[32];
};

struct WebDialogApi {
    int module = -1;
    int32_t (*initialize)() = nullptr;
    int32_t (*terminate)() = nullptr;
    int32_t (*open)(const WebBrowserDialogParam*) = nullptr;
    int32_t (*close)() = nullptr;
    int32_t (*updateStatus)() = nullptr;
    int32_t (*getStatus)() = nullptr;

    template <typename T>
    bool bind(const char* name, T& fn) {
        return sceKernelDlsym(module, name, reinterpret_cast<void**>(&fn)) == 0 && fn != nullptr;
    }
    bool load() {
        if (initialize && terminate && open && close && updateStatus && getStatus) return true;
        sceSysmoduleLoadModule(ORBIS_SYSMODULE_WEB_BROWSER_DIALOG);
        module = sceKernelLoadStartModule("/system/common/lib/libSceWebBrowserDialog.sprx", 0, nullptr, 0, nullptr, nullptr);
        if (module < 0) return false;
        return bind("sceWebBrowserDialogInitialize", initialize) &&
               bind("sceWebBrowserDialogTerminate", terminate) &&
               bind("sceWebBrowserDialogOpen", open) &&
               bind("sceWebBrowserDialogClose", close) &&
               bind("sceWebBrowserDialogUpdateStatus", updateStatus) &&
               bind("sceWebBrowserDialogGetStatus", getStatus);
    }
};

WebDialogApi& webApi() {
    static WebDialogApi api;
    return api;
}
}
#endif

namespace psgi {
NativeVideoPlayer::~NativeVideoPlayer() { stop(); }

bool NativeVideoPlayer::available() const {
#ifdef PSGI_HOST
    return false;
#else
    return webApi().load();
#endif
}

bool NativeVideoPlayer::open(const std::string& watchUrl, int32_t userId, std::string& error) {
    stop();
#ifdef PSGI_HOST
    (void)watchUrl;
    (void)userId;
    error = "WebBrowserDialog modal is only available on PS4.";
    return false;
#else
    if (watchUrl.empty()) {
        error = "Empty watch URL.";
        return false;
    }
    auto& api = webApi();
    if (!api.load()) {
        error = "Could not load libSceWebBrowserDialog.sprx.";
        vpLog("[wbd] load failed");
        return false;
    }
    sceCommonDialogInitialize();
    const int32_t initRc = api.initialize();
    if (initRc < 0) {
        char b[96];
        std::snprintf(b, sizeof(b), "[wbd] initialize failed rc=0x%08X", static_cast<unsigned>(initRc));
        vpLog(b);
        error = b;
        return false;
    }
    WebBrowserDialogParam param{};
    param.baseParam.size = sizeof(OrbisCommonDialogBaseParam);
    param.baseParam.magic = ORBIS_COMMON_DIALOG_MAGIC_NUMBER;
    param.size = sizeof(WebBrowserDialogParam);
    param.mode = 1; // DEFAULT modal overlay inside the app
    param.userId = userId;
    param.url = watchUrl.c_str();
    param.parts = 0;

    vpLog("[wbd] opening modal:");
    vpLog(watchUrl.c_str());
    const int32_t openRc = api.open(&param);
    if (openRc < 0) {
        char b[96];
        std::snprintf(b, sizeof(b), "[wbd] open failed rc=0x%08X", static_cast<unsigned>(openRc));
        vpLog(b);
        api.terminate();
        error = b;
        return false;
    }
    active = true;
    vpLog("[wbd] modal open OK");
    return true;
#endif
}

void NativeVideoPlayer::poll() {
#ifndef PSGI_HOST
    if (!active) return;
    auto& api = webApi();
    const int32_t status = api.updateStatus();
    if (status == ORBIS_COMMON_DIALOG_STATUS_FINISHED || status == ORBIS_COMMON_DIALOG_STATUS_NONE) {
        api.terminate();
        active = false;
        vpLog("[wbd] modal closed");
    }
#endif
}

void NativeVideoPlayer::stop() {
#ifndef PSGI_HOST
    if (active) {
        auto& api = webApi();
        if (api.close) api.close();
        if (api.terminate) api.terminate();
        active = false;
    }
#else
    active = false;
#endif
}

NativeVideoPlayer& sharedVideoPlayer() {
    static NativeVideoPlayer player;
    return player;
}
}
