#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace psgi {
class NativeVideoPlayer {
    void* handle = nullptr;
    bool active = false;
    bool loggedFirstFrame = false;
public:
    NativeVideoPlayer() = default;
    ~NativeVideoPlayer();
    NativeVideoPlayer(const NativeVideoPlayer&) = delete;
    NativeVideoPlayer& operator=(const NativeVideoPlayer&) = delete;
    bool available() const;
    bool open(const std::string& streamUrl, std::string& error);
    bool fetchVideoFrame(std::vector<uint32_t>& outRgba, int& outW, int& outH);
    void stop();
    bool isActive() const { return active; }
};
NativeVideoPlayer& sharedVideoPlayer();
}
