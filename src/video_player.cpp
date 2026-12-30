#include "video_player.hpp"
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#ifndef PSGI_HOST
#include <orbis/libkernel.h>

namespace {
struct AvPlayerAlloc {
    void* objectPtr;
    void* (*alloc)(void*, uint32_t, uint32_t);
    void (*free)(void*, void*);
    void* (*allocTex)(void*, uint32_t, uint32_t);
    void (*freeTex)(void*, void*);
};
struct AvPlayerFileReplacement {
    void* objectPtr;
    int (*open)(void*, const char*);
    int (*close)(void*);
    int (*readOffset)(void*, uint8_t*, uint64_t, uint32_t);
    uint64_t (*size)(void*);
};
struct AvPlayerEventReplacement {
    void* objectPtr;
    void (*eventCallback)(void*, int32_t, int32_t, void*);
};
struct AvPlayerInitData {
    AvPlayerAlloc memoryReplacement;
    AvPlayerFileReplacement fileReplacement;
    AvPlayerEventReplacement eventReplacement;
    int32_t debugLevel;
    uint32_t basePriority;
    int32_t numOutputVideoFrameBuffers;
    bool autoStart;
    uint8_t reserved[3];
    const char* defaultLanguage;
};
static_assert(sizeof(AvPlayerAlloc) == 40, "64-bit AvPlayerAlloc");
static_assert(sizeof(AvPlayerFileReplacement) == 40, "64-bit AvPlayerFileReplacement");
static_assert(sizeof(AvPlayerEventReplacement) == 16, "64-bit AvPlayerEventReplacement");
static_assert(sizeof(AvPlayerInitData) == 120, "64-bit AvPlayerInitData");
struct AvPlayerApi {
    int module = -1;
    void* (*init)(AvPlayerInitData*) = nullptr;
    int32_t (*close)(void*) = nullptr;
    int32_t (*addSource)(void*, const char*) = nullptr;
    int32_t (*start)(void*) = nullptr;
    int32_t (*stop)(void*) = nullptr;
    bool (*isActive)(void*) = nullptr;

    template <typename T>
    bool bind(const char* name, T& fn) {
        return sceKernelDlsym(module, name, reinterpret_cast<void**>(&fn)) == 0 && fn != nullptr;
    }
    bool load() {
        if (module >= 0 && init && close && addSource && start && stop && isActive) return true;
        module = sceKernelLoadStartModule("/system/common/lib/libSceAvPlayer.sprx", 0, nullptr, 0, nullptr, nullptr);
        if (module < 0) return false;
        return bind("sceAvPlayerInit", init) &&
               bind("sceAvPlayerClose", close) &&
               bind("sceAvPlayerAddSource", addSource) &&
               bind("sceAvPlayerStart", start) &&
               bind("sceAvPlayerStop", stop) &&
               bind("sceAvPlayerIsActive", isActive);
    }
};
AvPlayerApi& avApi() {
    static AvPlayerApi api;
    return api;
}
void* avAlloc(void*, uint32_t align, uint32_t size) {
    if (align < sizeof(void*)) align = sizeof(void*);
    void* ptr = nullptr;
    return posix_memalign(&ptr, align, size) == 0 ? ptr : nullptr;
}
void avFree(void*, void* ptr) { std::free(ptr); }
}
#endif

namespace psgi {
NativeVideoPlayer::~NativeVideoPlayer() { stop(); }

bool NativeVideoPlayer::available() const {
#ifdef PSGI_HOST
    return false;
#else
    return avApi().load();
#endif
}

bool NativeVideoPlayer::open(const std::string& streamUrl, std::string& error) {
    stop();
#ifdef PSGI_HOST
    (void)streamUrl;
    error = "In-app libSceAvPlayer playback is only available on PS4.";
    return false;
#else
    if (streamUrl.empty()) {
        error = "Empty video stream URL.";
        return false;
    }
    auto& api = avApi();
    if (!api.load()) {
        error = "Could not load libSceAvPlayer.sprx on this console.";
        return false;
    }
    AvPlayerInitData init{};
    init.memoryReplacement.alloc = avAlloc;
    init.memoryReplacement.free = avFree;
    init.memoryReplacement.allocTex = avAlloc;
    init.memoryReplacement.freeTex = avFree;
    init.numOutputVideoFrameBuffers = 2;
    init.autoStart = true;
    handle = api.init(&init);
    if (!handle) {
        error = "sceAvPlayerInit returned null.";
        return false;
    }
    const int32_t rc = api.addSource(handle, streamUrl.c_str());
    if (rc < 0) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "sceAvPlayerAddSource failed (0x%08X).", static_cast<unsigned>(rc));
        error = buf;
        api.close(handle);
        handle = nullptr;
        return false;
    }
    const int32_t startRc = api.start(handle);
    if (startRc < 0) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "sceAvPlayerStart failed (0x%08X).", static_cast<unsigned>(startRc));
        error = buf;
        api.close(handle);
        handle = nullptr;
        return false;
    }
    active = true;
    return true;
#endif
}

void NativeVideoPlayer::stop() {
#ifndef PSGI_HOST
    if (handle) {
        auto& api = avApi();
        if (api.stop) api.stop(handle);
        if (api.close) api.close(handle);
        handle = nullptr;
    }
#endif
    active = false;
}
}
