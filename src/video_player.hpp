#pragma once
#include <string>

namespace psgi {
class NativeVideoPlayer {
    void* handle = nullptr;
    bool active = false;
public:
    NativeVideoPlayer() = default;
    ~NativeVideoPlayer();
    NativeVideoPlayer(const NativeVideoPlayer&) = delete;
    NativeVideoPlayer& operator=(const NativeVideoPlayer&) = delete;
    bool available() const;
    bool open(const std::string& streamUrl, std::string& error);
    void stop();
    bool isActive() const { return active; }
};
}
