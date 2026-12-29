#include "discovery.hpp"
#include "source.hpp"
#include "task_thread.hpp"
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <vector>
#ifdef PSGI_HOST
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <net/if.h>
#else
#include <orbis/NetCtl.h>
#endif

namespace psgi {
#ifndef PSGI_HOST
void prepareDiscoveryNetwork();
#endif
namespace {
uint32_t ipv4(const char* address) {
    unsigned a, b, c, d;
    if (std::sscanf(address, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || (a|b|c|d) > 255) return 0;
    return (a << 24) | (b << 16) | (c << 8) | d;
}
bool privateAddress(uint32_t ip) {
    return ip >> 24 == 10 || ip >> 20 == 0xac1 || ip >> 16 == 0xc0a8;
}
struct Lan { uint32_t ip, mask; };
Lan localLan() {
#ifdef PSGI_HOST
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) == 0) {
        std::unique_ptr<ifaddrs, decltype(&freeifaddrs)> guard(list, freeifaddrs);
        for (auto* it = list; it; it = it->ifa_next) {
            if (!(it->ifa_flags & IFF_UP) || !it->ifa_addr || !it->ifa_netmask || it->ifa_addr->sa_family != AF_INET) continue;
            auto address = [](sockaddr* sa) {
                char text[INET_ADDRSTRLEN]{};
                return inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(sa)->sin_addr, text, sizeof(text)) ? ipv4(text) : 0u;
            };
            const auto ip = address(it->ifa_addr);
            if (privateAddress(ip)) return {ip, address(it->ifa_netmask)};
        }
    }
#else
    prepareDiscoveryNetwork();
    OrbisNetCtlInfo address{}, mask{};
    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_IP_ADDRESS, &address) == 0 &&
        sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_NETMASK, &mask) == 0)
        return {ipv4(address.ip_address), ipv4(mask.netmask)};
#endif
    return {};
}
}

void discoverGames(const std::atomic<bool>& cancelled, const DiscoveryProgress& progress) {
    const auto lan = localLan();
    if (!privateAddress(lan.ip) || !lan.mask || ((~lan.mask + 1u) & ~lan.mask))
        throw std::runtime_error("No private IPv4 network. Check your connection or enter the Games JSON URL.");
    // Stay on the directly attached subnet, limited to the console's /24.
    const auto mask = lan.mask | 0xffffff00u;
    std::vector<std::string> urls;
    for (auto host = (lan.ip & mask) + 1; host < (lan.ip | ~mask); ++host) {
        if (host == lan.ip) continue;
        for (unsigned port : {3000, 8080, 8081, 8090, 8091}) {
            char url[64];
            std::snprintf(url, sizeof(url), "http://%u.%u.%u.%u:%u/games",
                host >> 24, (host >> 16) & 255, (host >> 8) & 255, host & 255, port);
            urls.emplace_back(url);
        }
    }
    std::atomic<size_t> next{0};
    std::mutex report, parse;
    size_t done = 0;
    auto search = [&] {
        while (!cancelled) {
            const size_t i = next++;
            if (i >= urls.size()) break;
            bool valid = false;
            try {
                auto document = getLocalCatalog(urls[i], cancelled);
                std::lock_guard<std::mutex> lock(parse);
                if (cancelled) break;
                valid = inspectSource({"games", urls[i]}, document).success;
            } catch (const std::exception&) { /* Unreachable or incompatible service. */ }
            std::lock_guard<std::mutex> lock(report);
            ++done;
            if (!cancelled && (valid || done % 10 == 0 || done == urls.size()))
                progress(done, urls.size(), valid ? urls[i] : std::string());
        }
    };
    std::vector<TaskThread> helpers;
    helpers.reserve(7);
    for (unsigned n = 0; n < 7; ++n) {
        try { helpers.emplace_back(search); } catch (const std::exception&) { break; }
    }
    search();
    for (auto& thread : helpers) thread.join();
}
}
