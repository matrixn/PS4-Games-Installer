#include "discovery.hpp"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <cassert>
#include <mutex>
#include <set>
#include <stdexcept>

// Simulate a private /29 without making requests on the test runner's network.
static const char* local = "192.168.10.2";
extern "C" int __wrap_getifaddrs(ifaddrs** result) {
    static sockaddr_in address{}, mask{};
    static ifaddrs iface{};
    address.sin_family = mask.sin_family = AF_INET;
    inet_pton(AF_INET, local, &address.sin_addr);
    inet_pton(AF_INET, "255.255.255.248", &mask.sin_addr);
    iface.ifa_flags = IFF_UP;
    iface.ifa_addr = reinterpret_cast<sockaddr*>(&address);
    iface.ifa_netmask = reinterpret_cast<sockaddr*>(&mask);
    *result = &iface;
    return 0;
}
extern "C" void __wrap_freeifaddrs(ifaddrs*) {}

static std::set<std::string> requests;
static const std::string first = "http://192.168.10.1:3000/games";
static const std::string second = "http://192.168.10.6:8091/games";
namespace psgi {
std::string getLocalCatalog(const std::string& url, const std::atomic<bool>&) {
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    assert(requests.insert(url).second);
    if (url == first) return R"({"DATA":{}})";
    if (url == second) return R"({"DATA":{"http://nas/game.pkg":{"name":"Sample"}}})";
    if (url.find(":8080/") != std::string::npos) return "<html>Unrelated service</html>";
    if (url.find(":8090/") != std::string::npos) return R"({"status":"ok"})";
    throw std::runtime_error("No server");
}
}

int main() {
    std::atomic<bool> stop{false};
    std::set<std::string> found;
    size_t completed = 0;
    auto report = [&](size_t done, size_t total, const std::string& url) {
        assert(done > completed && total == 25);
        completed = done;
        if (!url.empty()) found.insert(url);
    };
    psgi::discoverGames(stop, report);
    assert(completed == 25 && requests.size() == 25);
    for (int host : {1, 3, 4, 5, 6})
        for (int port : {3000, 8080, 8081, 8090, 8091})
            assert(requests.count("http://192.168.10." + std::to_string(host) + ":" + std::to_string(port) + "/games"));
    assert(found.size() == 2 && found.count(first) && found.count(second));
    requests.clear();
    stop = true;
    psgi::discoverGames(stop, report);
    assert(requests.empty());
    stop = false;
    local = "203.0.113.1";
    bool rejected = false;
    try { psgi::discoverGames(stop, report); } catch (const std::runtime_error&) { rejected = true; }
    assert(rejected && requests.empty());
}
