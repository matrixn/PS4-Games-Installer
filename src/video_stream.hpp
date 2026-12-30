#pragma once
#include <string>

namespace psgi {
// Extracts the 11-character YouTube video ID from common watch/embed/youtu.be URLs.
inline std::string extractYouTubeId(const std::string& url) {
    const auto isIdChar = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '-' || c == '_';
    };
    std::string id;
    auto take = [&](size_t pos) {
        id.clear();
        while (pos < url.size() && isIdChar(url[pos]) && id.size() < 11) id += url[pos++];
        return id.size() == 11;
    };
    if (auto p = url.find("v="); p != std::string::npos && take(p + 2)) return id;
    if (auto p = url.find("youtu.be/"); p != std::string::npos && take(p + 9)) return id;
    if (auto p = url.find("/embed/"); p != std::string::npos && take(p + 7)) return id;
    return {};
}
// Builds the Playarr server stream URL for a YouTube video ID (for libSceAvPlayer).
inline std::string buildServerVideoStreamUrl(const std::string& feedUrl, const std::string& youtubeUrl) {
    const auto id = extractYouTubeId(youtubeUrl);
    if (id.empty()) return {};
    const auto scheme = feedUrl.find("://");
    if (scheme == std::string::npos) return {};
    const auto slash = feedUrl.find('/', scheme + 3);
    const std::string origin = slash == std::string::npos ? feedUrl : feedUrl.substr(0, slash);
    return origin + "/video/play/" + id + ".mp4";
}
inline std::string buildServerWatchUrl(const std::string& feedUrl, const std::string& videoUrl) {
    const std::string id = extractYouTubeId(videoUrl);
    if (id.empty() || feedUrl.empty()) return {};
    const auto scheme = feedUrl.find("://");
    if (scheme == std::string::npos) return {};
    const auto slash = feedUrl.find('/', scheme + 3);
    const std::string origin = slash == std::string::npos ? feedUrl : feedUrl.substr(0, slash);
    return origin + "/watch/" + id;
}
}
