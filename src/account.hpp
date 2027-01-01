#pragma once
#include "catalog.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace psgi {
constexpr const char* kGitHubLatestReleaseApiUrl = "https://api.github.com/repos/matrixn/PS4-Games-Installer/releases/latest";

struct ClientUpdateInfo {
    std::string tag;
    std::string assetName;
    std::string downloadUrl;
    std::string selfDownloadUrl;
    std::string selfShaUrl;
    std::string selfSha256;
    bool available = false;
    bool ready = false;
    bool selfReady = false;
};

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
std::optional<int> compareClientTags(const std::string& a, const std::string& b);
ClientUpdateInfo parseClientReleaseJson(const std::string& json,
                                        const std::string& serverOrigin,
                                        const std::string& currentVersion,
                                        bool preferBranded);
ClientUpdateInfo parseGitHubReleaseJson(const std::string& json,
                                        const std::string& currentVersion,
                                        bool preferBranded);
bool isBrandedBuild();
}
