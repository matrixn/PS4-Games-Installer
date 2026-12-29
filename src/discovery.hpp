#pragma once
#include <atomic>
#include <cstddef>
#include <functional>
#include <string>

namespace psgi {
using DiscoveryProgress = std::function<void(size_t, size_t, const std::string&)>;
void discoverGames(const std::atomic<bool>& cancelled, const DiscoveryProgress& progress);
std::string getLocalCatalog(const std::string& url, const std::atomic<bool>& cancelled);
}
