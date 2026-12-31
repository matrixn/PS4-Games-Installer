#pragma once
#include "catalog.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace psgi {
struct AccountState {
    std::string deviceId;
    std::string deviceName = "PS4 Console";
    std::string deviceToken;
    std::string userEmail;
    std::string userName;
    std::string pairingCode;
    std::string pairingExpiresAt;
    std::string verificationUrl;
};

struct LocalSaveMeta {
    std::string hash;
    uint64_t size = 0;
    int files = 0;
    std::string updatedAt;
};

std::string serverOriginFromFeedUrl(const std::string& feedUrl);
AccountState loadAccountState(const std::string& directory);
void saveAccountState(const std::string& directory, const AccountState& state);
LocalSaveMeta scanLocalSaveMeta(const std::string& titleId);
std::string buildConsoleSyncJson(const AccountState& state,
                                 const std::string& firmware,
                                 const std::string& appVersion,
                                 const std::vector<Entry>& installed);
std::string buildClientErrorJson(const AccountState& state,
                                 const std::string& title,
                                 const std::string& message);
}
