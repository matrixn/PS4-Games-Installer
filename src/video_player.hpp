#pragma once
#include <cstdint>
#include <string>

namespace psgi {
class NativeVideoPlayer {
    bool active = false;
public:
    NativeVideoPlayer() = default;
    ~NativeVideoPlayer();
    NativeVideoPlayer(const NativeVideoPlayer&) = delete;
    NativeVideoPlayer& operator=(const NativeVideoPlayer&) = delete;
    bool available() const;
    bool open(const std::string& watchUrl, int32_t userId, std::string& error);
    void poll();
    void stop();
    bool isActive() const { return active; }
};
NativeVideoPlayer& sharedVideoPlayer();
}
