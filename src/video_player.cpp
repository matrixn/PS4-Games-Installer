#include "video_player.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#ifndef PSGI_HOST
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <orbis/libkernel.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace {
void vpLog(const char* msg) {
    FILE* f = std::fopen("/data/PS4-Game-Installer/video-debug.log", "a");
    if (!f) return;
    std::fprintf(f, "%s\n", msg);
    std::fflush(f);
    std::fclose(f);
}

struct HttpRangeReader {
    std::mutex mu;
    std::string host;
    std::string port = "80";
    std::string path = "/";
    uint64_t totalSize = 0;
    bool opened = false;
    std::string lastErr;
    int readCalls = 0;
    int lastReadRc = 0;
    uint64_t lastReadOff = 0;

    static constexpr size_t CacheSize = 1024 * 1024;
    std::vector<uint8_t> cache;
    std::vector<uint8_t> scratch;
    uint64_t cacheStart = 0;

    static bool parseUrl(const std::string& url, std::string& host, std::string& port, std::string& path) {
        if (url.rfind("http://", 0) != 0) return false;
        const size_t start = 7;
        const size_t slash = url.find('/', start);
        const std::string hostPort = slash == std::string::npos ? url.substr(start) : url.substr(start, slash - start);
        path = slash == std::string::npos ? "/" : url.substr(slash);
        if (hostPort.empty()) return false;
        const size_t colon = hostPort.rfind(':');
        if (colon != std::string::npos) {
            host = hostPort.substr(0, colon);
            port = hostPort.substr(colon + 1);
        } else {
            host = hostPort;
            port = "80";
        }
        return !host.empty() && !port.empty();
    }

    int connectTcp() const {
        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        const int portNum = std::atoi(port.c_str());
        if (portNum <= 0 || portNum > 65535) return -1;
        addr.sin_port = htons(static_cast<uint16_t>(portNum));

        // Fast-path: parse IPv4 literal directly without calling getaddrinfo on PS4 libc.
        if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) == 1) {
            int fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd < 0) return -1;
            struct timeval tv{};
            tv.tv_sec = 35;
            tv.tv_usec = 0;
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
            if (connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0) return fd;
            ::close(fd);
            return -1;
        }
        return -1;
    }

    static bool sendAll(int fd, const char* data, size_t len) {
        size_t sent = 0;
        while (sent < len) {
            const ssize_t n = send(fd, data + sent, len - sent, 0);
            if (n <= 0) return false;
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    static int readHeaders(int fd, std::string& headers, std::string& leftover) {
        headers.clear();
        leftover.clear();
        std::vector<char> buf(1024);
        while (headers.size() < 16384) {
            const ssize_t n = recv(fd, buf.data(), buf.size(), 0);
            if (n <= 0) return -1;
            headers.append(buf.data(), static_cast<size_t>(n));
            const size_t sep = headers.find("\r\n\r\n");
            if (sep != std::string::npos) {
                leftover = headers.substr(sep + 4);
                headers.resize(sep);
                return 0;
            }
        }
        return -1;
    }

    static int parseStatus(const std::string& headers) {
        const size_t sp = headers.find(' ');
        if (sp == std::string::npos) return 0;
        return std::atoi(headers.c_str() + sp + 1);
    }

    static uint64_t parseHeaderUint64(const std::string& headers, const char* name) {
        std::string low = headers;
        std::string key = name;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        size_t pos = low.find(key);
        while (pos != std::string::npos) {
            if (pos == 0 || low[pos - 1] == '\n') {
                size_t valStart = pos + key.size();
                while (valStart < low.size() && (low[valStart] == ' ' || low[valStart] == '\t')) ++valStart;
                return std::strtoull(headers.c_str() + valStart, nullptr, 10);
            }
            pos = low.find(key, pos + 1);
        }
        return 0;
    }

    int openUrl(const char* url) {
        std::lock_guard<std::mutex> lock(mu);
        closeUrlLocked();
        lastErr.clear();
        if (!url || !parseUrl(url, host, port, path)) { lastErr = "parseUrl failed"; vpLog("[vp] parseUrl failed"); return -1; }
        vpLog("[vp] HEAD connect...");
        const int fd = connectTcp();
        if (fd < 0) { lastErr = "connectTcp failed (" + host + ":" + port + ")"; vpLog(lastErr.c_str()); return -1; }
        const std::string req = "HEAD " + path + " HTTP/1.1\r\nHost: " + host + ":" + port +
                                "\r\nUser-Agent: Playarr-PS4\r\nConnection: close\r\n\r\n";
        std::string headers, leftover;
        const bool sent = sendAll(fd, req.data(), req.size());
        const bool readOk = sent && readHeaders(fd, headers, leftover) == 0;
        ::close(fd);
        if (!sent) { lastErr = "HEAD send failed"; vpLog("[vp] HEAD send failed"); return -1; }
        if (!readOk) { lastErr = "HEAD recv/headers failed"; vpLog("[vp] HEAD recv/headers failed"); return -1; }
        const int st = parseStatus(headers);
        if (st < 200 || st >= 300) { lastErr = "HEAD HTTP " + std::to_string(st); vpLog(lastErr.c_str()); return -1; }
        totalSize = parseHeaderUint64(headers, "content-length:");
        if (totalSize == 0) { lastErr = "HEAD Content-Length=0"; vpLog("[vp] HEAD Content-Length=0"); return -1; }
        opened = true;
        char okBuf[96];
        std::snprintf(okBuf, sizeof(okBuf), "[vp] HEAD OK size=%llu", static_cast<unsigned long long>(totalSize));
        vpLog(okBuf);
        return 0;
    }

    void closeUrlLocked() {
        opened = false;
        totalSize = 0;
        readCalls = 0;
        lastReadRc = 0;
        lastReadOff = 0;
        cache.clear();
        cacheStart = 0;
    }

    void closeUrl() {
        std::lock_guard<std::mutex> lock(mu);
        closeUrlLocked();
    }

    int fetchRangeLocked(uint64_t offset, size_t want, std::vector<uint8_t>& out) {
        out.clear();
        if (!opened || offset >= totalSize || want == 0) return 0;
        const uint64_t end = std::min<uint64_t>(totalSize - 1, offset + want - 1);
        const int fd = connectTcp();
        if (fd < 0) return -1;
        const std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + port +
                                "\r\nUser-Agent: Playarr-PS4\r\nRange: bytes=" +
                                std::to_string(offset) + "-" + std::to_string(end) +
                                "\r\nConnection: close\r\n\r\n";
        std::string headers, leftover;
        if (!sendAll(fd, req.data(), req.size()) || readHeaders(fd, headers, leftover) != 0) {
            ::close(fd);
            return -1;
        }
        const int st = parseStatus(headers);
        if (st != 206 && st != 200) {
            char eb[96];
            std::snprintf(eb, sizeof(eb), "[vp] range HTTP %d off=%llu", st, static_cast<unsigned long long>(offset));
            vpLog(eb);
            ::close(fd);
            return -1;
        }
        const size_t expected = static_cast<size_t>(end - offset + 1);
        out.reserve(expected);
        if (!leftover.empty()) {
            const size_t take = std::min(expected, leftover.size());
            out.insert(out.end(), leftover.begin(), leftover.begin() + static_cast<std::ptrdiff_t>(take));
        }
        if (scratch.size() < 8192) scratch.resize(8192);
        while (out.size() < expected) {
            const size_t remain = expected - out.size();
            const ssize_t n = recv(fd, scratch.data(), std::min(remain, scratch.size()), 0);
            if (n <= 0) break;
            out.insert(out.end(), scratch.data(), scratch.data() + n);
        }
        ::close(fd);
        return static_cast<int>(out.size());
    }

    int readAt(uint8_t* dst, uint64_t offset, uint32_t size) {
        std::lock_guard<std::mutex> lock(mu);
        ++readCalls;
        lastReadOff = offset;
        if (!opened || !dst) { lastReadRc = -1; return -1; }
        if (offset >= totalSize || size == 0) { lastReadRc = 0; return 0; }
        const size_t req = std::min<size_t>(size, static_cast<size_t>(totalSize - offset));
        if (!cache.empty() && offset >= cacheStart && offset + req <= cacheStart + cache.size()) {
            std::memcpy(dst, cache.data() + (offset - cacheStart), req);
            lastReadRc = static_cast<int>(req);
            return static_cast<int>(req);
        }
        if (req < CacheSize) {
            const size_t want = std::min<size_t>(CacheSize, static_cast<size_t>(totalSize - offset));
            const int f = fetchRangeLocked(offset, want, cache);
            if (readCalls <= 12 || offset > 0) {
                char rb[128];
                std::snprintf(rb, sizeof(rb), "[vp] read#%d off=%llu req=%zu want=%zu got=%d",
                              readCalls, static_cast<unsigned long long>(offset), req, want, f);
                vpLog(rb);
            }
            if (f <= 0) { lastErr = "range fetch failed at " + std::to_string(offset); lastReadRc = -1; return -1; }
            cacheStart = offset;
            const size_t got = std::min(req, cache.size());
            std::memcpy(dst, cache.data(), got);
            lastReadRc = static_cast<int>(got);
            return static_cast<int>(got);
        }
        std::vector<uint8_t> tmp;
        const int got = fetchRangeLocked(offset, req, tmp);
        if (readCalls <= 12 || offset > 0) {
            char rb[128];
            std::snprintf(rb, sizeof(rb), "[vp] readL#%d off=%llu req=%zu got=%d",
                          readCalls, static_cast<unsigned long long>(offset), req, got);
            vpLog(rb);
        }
        if (got <= 0) { lastErr = "large range fetch failed at " + std::to_string(offset); lastReadRc = got; return got; }
        std::memcpy(dst, tmp.data(), static_cast<size_t>(got));
        lastReadRc = got;
        return got;
    }
};

HttpRangeReader& rangeReader() {
    static HttpRangeReader r;
    return r;
}

int fileOpen(void*, const char* filename) {
    char b[96];
    std::snprintf(b, sizeof(b), "[vp] fileOpen(%s)", filename ? filename : "(null)");
    vpLog(b);
    if (rangeReader().opened && filename && std::strcmp(filename, "/playarr_stream.mp4") == 0) return 0;
    return rangeReader().openUrl(filename);
}
int fileClose(void*) {
    vpLog("[vp] fileClose()");
    rangeReader().closeUrl();
    return 0;
}
int fileReadOffset(void*, uint8_t* buffer, uint64_t position, uint32_t length) {
    return rangeReader().readAt(buffer, position, length);
}
uint64_t fileSize(void*) {
    char b[64];
    std::snprintf(b, sizeof(b), "[vp] fileSize()=%llu", static_cast<unsigned long long>(rangeReader().totalSize));
    vpLog(b);
    return rangeReader().totalSize;
}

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

struct AvPlayerVideoInfo {
    uint32_t width;
    uint32_t height;
    float aspectRatio;
    uint8_t cropLeftOffset;
    uint8_t cropRightOffset;
    uint8_t cropTopOffset;
    uint8_t cropBottomOffset;
    uint32_t pitch;
    uint32_t lumaPitch;
    uint32_t chromaPitch;
    uint32_t reserved0;
    uint64_t lumaAddress;
    uint64_t chromaAddress;
    uint32_t pad[8];
};
struct AvPlayerFrameInfo {
    uint8_t* pData;
    uint64_t reserved;
    uint64_t timeStamp;
    AvPlayerVideoInfo video;
};

struct AvPlayerApi {
    int module = -1;
    void* (*init)(AvPlayerInitData*) = nullptr;
    int32_t (*close)(void*) = nullptr;
    int32_t (*addSource)(void*, const char*) = nullptr;
    int32_t (*start)(void*) = nullptr;
    int32_t (*stop)(void*) = nullptr;
    bool (*isActive)(void*) = nullptr;
    bool (*getVideoData)(void*, AvPlayerFrameInfo*) = nullptr;
    bool (*getVideoDataEx)(void*, AvPlayerFrameInfo*) = nullptr;
    bool (*getAudioData)(void*, AvPlayerFrameInfo*) = nullptr;
    uint64_t (*currentTime)(void*) = nullptr;

    template <typename T>
    bool bind(const char* name, T& fn) {
        return sceKernelDlsym(module, name, reinterpret_cast<void**>(&fn)) == 0 && fn != nullptr;
    }
    bool load() {
        if (module >= 0 && init && close && addSource && start && stop && isActive) return true;
        module = sceKernelLoadStartModule("/system/common/lib/libSceAvPlayer.sprx", 0, nullptr, 0, nullptr, nullptr);
        if (module < 0) return false;
        const bool ok = bind("sceAvPlayerInit", init) &&
                        bind("sceAvPlayerClose", close) &&
                        bind("sceAvPlayerAddSource", addSource) &&
                        bind("sceAvPlayerStart", start) &&
                        bind("sceAvPlayerStop", stop) &&
                        bind("sceAvPlayerIsActive", isActive);
        bind("sceAvPlayerGetVideoData", getVideoData);
        bind("sceAvPlayerGetVideoDataEx", getVideoDataEx);
        bind("sceAvPlayerGetAudioData", getAudioData);
        bind("sceAvPlayerCurrentTime", currentTime);
        return ok;
    }
};
AvPlayerApi& avApi() {
    static AvPlayerApi api;
    return api;
}
std::atomic<bool>& readyFlag() {
    static std::atomic<bool> flag{false};
    return flag;
}

void avEventCallback(void*, int32_t eventId, int32_t sourceId, void* eventData) {
    static int buffCount = 0;
    if (eventId == 3 || eventId == 5) {
        if (++buffCount > 6) return;
    } else {
        buffCount = 0;
    }
    char eb[128];
    const uintptr_t dataVal = reinterpret_cast<uintptr_t>(eventData);
    std::snprintf(eb, sizeof(eb), "[vp] EVENT id=%d src=%d data=0x%llx",
                  eventId, sourceId, static_cast<unsigned long long>(dataVal));
    vpLog(eb);
    // SCE_AVPLAYER_STATE_READY == 2 (autoStart=false) or 1 -> signal main loop to call sceAvPlayerStart()
    if (eventId == 1 || eventId == 2) readyFlag().store(true);
}

struct DirectAlloc { off_t phys; size_t size; bool direct; };
std::mutex& allocMu() { static std::mutex m; return m; }
std::map<void*, DirectAlloc>& directAllocs() { static std::map<void*, DirectAlloc> m; return m; }

void* avAlloc(void*, uint32_t align, uint32_t size) {
    if (align < sizeof(void*)) align = sizeof(void*);
    void* ptr = nullptr;
    const int rc = posix_memalign(&ptr, align, size);
    if (rc != 0) vpLog("[vp] avAlloc FAILED");
    return rc == 0 ? ptr : nullptr;
}
void* avAllocTex(void*, uint32_t align, uint32_t size) {
    if (align < 0x4000u) align = 0x4000u;
    const size_t alignedSize = (size_t(size) + align - 1) & ~(size_t(align) - 1);
    off_t phys = 0;
    void* addr = nullptr;
    const int allocRc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), alignedSize, align, 0 /*WB_ONION*/, &phys);
    if (allocRc == 0) {
        const int mapRc = sceKernelMapDirectMemory(&addr, alignedSize, 0x33 /*CPU_RW|GPU_RW*/, 0, phys, align);
        if (mapRc == 0 && addr) {
            std::lock_guard<std::mutex> lock(allocMu());
            directAllocs()[addr] = {phys, alignedSize, true};
            char ab[128];
            std::snprintf(ab, sizeof(ab), "[vp] avAllocTex DMEM align=%u size=%zu addr=0x%llx",
                          align, alignedSize, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr)));
            vpLog(ab);
            return addr;
        }
        sceKernelReleaseDirectMemory(phys, alignedSize);
    }
    // Fallback to posix_memalign if direct memory unavailable
    const int rc = posix_memalign(&addr, align, alignedSize);
    char ab[128];
    std::snprintf(ab, sizeof(ab), "[vp] avAllocTex fallback align=%u size=%zu allocRc=0x%08X rc=%d",
                  align, alignedSize, static_cast<unsigned>(allocRc), rc);
    vpLog(ab);
    if (rc == 0 && addr) {
        std::lock_guard<std::mutex> lock(allocMu());
        directAllocs()[addr] = {0, alignedSize, false};
        return addr;
    }
    return nullptr;
}
void avFreeTex(void*, void* ptr) {
    if (!ptr) return;
    DirectAlloc info{};
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(allocMu());
        auto it = directAllocs().find(ptr);
        if (it != directAllocs().end()) { info = it->second; directAllocs().erase(it); found = true; }
    }
    if (found && info.direct) {
        sceKernelMunmap(ptr, info.size);
        sceKernelReleaseDirectMemory(info.phys, info.size);
    } else {
        std::free(ptr);
    }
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
    vpLog("[vp] === open() ===");
    vpLog(streamUrl.c_str());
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
    init.memoryReplacement.allocTex = avAllocTex;
    init.memoryReplacement.freeTex = avFreeTex;
    init.eventReplacement.eventCallback = avEventCallback;
    const bool isHttp = (streamUrl.rfind("http://", 0) == 0);
    if (isHttp) {
        if (rangeReader().openUrl(streamUrl.c_str()) != 0) {
            error = "Stream HEAD failed: " + rangeReader().lastErr;
            return false;
        }
        init.fileReplacement.open = fileOpen;
        init.fileReplacement.close = fileClose;
        init.fileReplacement.readOffset = fileReadOffset;
        init.fileReplacement.size = fileSize;
    }
    init.basePriority = 700;
    init.numOutputVideoFrameBuffers = 2;
    init.autoStart = false;
    vpLog("[vp] calling sceAvPlayerInit...");
    handle = api.init(&init);
    if (!handle) {
        error = "sceAvPlayerInit returned null.";
        vpLog("[vp] sceAvPlayerInit returned null");
        return false;
    }
    const char* sourcePath = isHttp ? "/playarr_stream.mp4" : streamUrl.c_str();
    vpLog("[vp] calling sceAvPlayerAddSource...");
    const int32_t rc = api.addSource(handle, sourcePath);
    char resBuf[160];
    std::snprintf(resBuf, sizeof(resBuf), "[vp] addSource rc=0x%08X size=%llu reads=%d off=%llu lastRc=%d %s",
                  static_cast<unsigned>(rc),
                  static_cast<unsigned long long>(rangeReader().totalSize),
                  rangeReader().readCalls,
                  static_cast<unsigned long long>(rangeReader().lastReadOff),
                  rangeReader().lastReadRc,
                  rangeReader().lastErr.c_str());
    vpLog(resBuf);
    if (rc < 0) {
        error = resBuf;
        api.close(handle);
        handle = nullptr;
        return false;
    }
    active = true;
    return true;
#endif
}

bool NativeVideoPlayer::fetchVideoFrame(std::vector<uint32_t>& outRgba, int& outW, int& outH) {
#ifdef PSGI_HOST
    (void)outRgba; (void)outW; (void)outH;
    return false;
#else
    if (!active || !handle) return false;
    auto& api = avApi();
    if (readyFlag().exchange(false) && api.start) {
        const int32_t src = api.start(handle);
        char sb[64];
        std::snprintf(sb, sizeof(sb), "[vp] start() on READY rc=0x%08X", static_cast<unsigned>(src));
        vpLog(sb);
    }
    static uint32_t framesShown = 0;
    static int pollCount = 0;
    static uint32_t audioDrained = 0;
    // Drain audio queue so libSceAvPlayer does not stall waiting for audio consumption.
    if (api.getAudioData) {
        AvPlayerFrameInfo ainfo{};
        for (int i = 0; i < 8 && api.getAudioData(handle, &ainfo); ++i) ++audioDrained;
    }
    AvPlayerFrameInfo info{};
    bool got = false;
    bool usedEx = false;
    if (api.getVideoDataEx) { got = api.getVideoDataEx(handle, &info); usedEx = true; }
    if (!got && api.getVideoData) { got = api.getVideoData(handle, &info); usedEx = false; }
    ++pollCount;
    if (pollCount <= 3 || pollCount == 15 || pollCount == 60 || pollCount == 120 || pollCount == 240 || (got && !loggedFirstFrame)) {
        const uint64_t ct = api.currentTime ? api.currentTime(handle) : 0;
        char pb[256];
        std::snprintf(pb, sizeof(pb), "[vp] poll#%d ex=%d got=%d act=%d ct=%llu aud=%u reads=%d off=%llu rc=%d p=%llx w=%u h=%u err=%s",
                      pollCount, usedEx ? 1 : 0, got ? 1 : 0, api.isActive ? (api.isActive(handle) ? 1 : 0) : -1,
                      static_cast<unsigned long long>(ct),
                      audioDrained, rangeReader().readCalls,
                      static_cast<unsigned long long>(rangeReader().lastReadOff),
                      rangeReader().lastReadRc,
                      static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info.pData)),
                      info.video.width, info.video.height, rangeReader().lastErr.c_str());
        vpLog(pb);
    }
    if (!got || !info.pData) return false;
    const uint32_t w = info.video.width;
    const uint32_t h = info.video.height;
    const uint32_t pitch = info.video.pitch ? info.video.pitch : w;
    if (!loggedFirstFrame) {
        loggedFirstFrame = true;
        char fb[160];
        std::snprintf(fb, sizeof(fb), "[vp] FIRST FRAME w=%u h=%u pitch=%u ts=%llu",
                      w, h, pitch, static_cast<unsigned long long>(info.timeStamp));
        vpLog(fb);
    } else if (++framesShown == 30 || framesShown == 120) {
        char fb[96];
        std::snprintf(fb, sizeof(fb), "[vp] FRAME#%u ts=%llu aud=%u",
                      framesShown, static_cast<unsigned long long>(info.timeStamp), audioDrained);
        vpLog(fb);
    }
    if (w == 0 || h == 0 || w > 1920 || h > 1080) return false;
    const uint8_t* yPlane = info.pData;
    const uint32_t yStride = w;
    const uint8_t* uvPlane = yPlane + size_t(h) * yStride;
    const uint32_t uvStride = w;
    outRgba.resize(size_t(w) * h);
    outW = static_cast<int>(w);
    outH = static_cast<int>(h);
    auto clamp8 = [](int v) -> uint32_t { return static_cast<uint32_t>(v < 0 ? 0 : (v > 255 ? 255 : v)); };
    for (uint32_t row = 0; row < h; ++row) {
        const uint8_t* yRow = yPlane + size_t(row) * yStride;
        const uint8_t* uvRow = uvPlane + size_t(row >> 1) * uvStride;
        uint32_t* dst = outRgba.data() + size_t(row) * w;
        for (uint32_t col = 0; col < w; ++col) {
            const int Y = int(yRow[col]) - 16;
            const int U = int(uvRow[(col & ~1u)]) - 128;
            const int V = int(uvRow[(col & ~1u) + 1]) - 128;
            const int c = 298 * (Y < 0 ? 0 : Y);
            const uint32_t r = clamp8((c + 409 * V + 128) >> 8);
            const uint32_t g = clamp8((c - 100 * U - 208 * V + 128) >> 8);
            const uint32_t b = clamp8((c + 516 * U + 128) >> 8);
            dst[col] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
    return true;
#endif
}

NativeVideoPlayer& sharedVideoPlayer() {
    static NativeVideoPlayer player;
    return player;
}

void NativeVideoPlayer::stop() {
#ifndef PSGI_HOST
    if (handle) {
        auto& api = avApi();
        if (api.stop) api.stop(handle);
        if (api.close) api.close(handle);
        handle = nullptr;
    }
    rangeReader().closeUrl();
#endif
    readyFlag().store(false);
    loggedFirstFrame = false;
    active = false;
}
}
