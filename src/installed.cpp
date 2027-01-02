#include "installed.hpp"
#include "sfo.hpp"
#include <algorithm>
#include <dirent.h>
#include <memory>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace psgi {
namespace {
// Hide well-known PS4 streaming/media/utility apps (they share CATEGORY="gd" and CUSA prefix with games).
bool isMediaOrUtilityApp(const std::string& titleId, const std::string& name) {
    static const std::set<std::string> knownAppIds{
        "CUSA01116", "CUSA01015", "CUSA00129", "CUSA00127", "CUSA00130", "CUSA00126",
        "CUSA01850", "CUSA01703", "CUSA01780", "CUSA01122", "CUSA00572", "CUSA02012",
        "CUSA02042", "CUSA15607", "CUSA00960", "CUSA01040", "CUSA02000",
        "CUSA03952", "CUSA03041", "CUSA01000", "CUSA07368", "CUSA11260", "CUSA01655",
        "CUSA02255", "CUSA00128", "CUSA00760", "CUSA02290", "CUSA01130", "CUSA04290",
        "CUSA01120", "CUSA00132", "CUSA04850", "CUSA06760", "CUSA08570", "CUSA01018",
        "CUSA01117", "CUSA01356", "CUSA01615", "CUSA01616", "CUSA01781", "CUSA01851"
    };
    if (knownAppIds.count(titleId)) return true;
    if (titleId.compare(0, 4, "NPXS") == 0) return true;
    const std::string n = lower(name);
    static const char* const exactApps[] = {
        "youtube", "netflix", "spotify", "plex", "twitch", "disney+", "disney plus",
        "prime video", "amazon prime video", "hbo max", "max", "crunchyroll", "hulu",
        "media player", "sharefactory", "share factory", "internet browser",
        "playstation store", "ps store", "remote play", "ps4 remote play",
        "apple tv", "apple tv+", "paramount+", "peacock", "vimeo", "tubi", "pluto tv",
        "dazn", "rakuten tv", "skyshowtime", "red bull tv", "playstation video"
    };
    for (const char* app : exactApps) {
        if (n == app) return true;
    }
    return false;
}
}
std::vector<Entry> discoverInstalled(const std::vector<std::string>& metadataRoots,
    const std::vector<std::string>& iconRoots,
    const std::function<bool(const std::string&)>& registered,
    const std::function<uint64_t(const std::string&)>& installedSize) {
    std::vector<Entry> entries;
    std::set<std::string> seen;
    auto artworkRoots = iconRoots;
    for (const auto& root : metadataRoots)
        if (std::find(artworkRoots.begin(), artworkRoots.end(), root) == artworkRoots.end()) artworkRoots.push_back(root);
    for (const auto& root : metadataRoots) {
        auto closeDirectory = [](DIR* dir) { closedir(dir); };
        std::unique_ptr<DIR, decltype(closeDirectory)> dir(opendir(root.c_str()), closeDirectory);
        if (!dir) continue;
        while (dirent* item = readdir(dir.get())) {
            std::string id = item->d_name;
            if (!validTitleId(id) || id == "PGIN00001" || seen.count(id)) continue;
            try {
                auto sfo = parseSfo(readFile(root + "/" + id + "/param.sfo"));
                const std::string category = sfo["CATEGORY"];
                // Installed appmeta contains the active SFO; after a patch it
                // commonly has category gp even though this is the base title.
                if (category != "gd" && category != "gp" && category != "gda" && category != "gdc") continue;
                const std::string displayTitle = sfo["TITLE"].empty() ? id : sfo["TITLE"];
                if (isMediaOrUtilityApp(id, displayTitle)) continue;
                if (!registered(id)) continue;
                Entry entry;
                entry.titleId = id;
                entry.name = displayTitle;
                entry.contentId = sfo["CONTENT_ID"];
                entry.version = sfo["APP_VER"];
                entry.installed = true;
                entry.category = id.compare(0, 4, "CUSA") == 0 ? "games" : "homebrew";
                if (entry.contentId.compare(0, 2, "UP") == 0) entry.region = "USA";
                else if (entry.contentId.compare(0, 2, "EP") == 0) entry.region = "EUR";
                else if (entry.contentId.compare(0, 2, "JP") == 0) entry.region = "JAP";
                for (const auto& iconRoot : artworkRoots) {
                    std::string icon = iconRoot + "/" + id + "/icon0.png";
                    struct stat st{};
                    if (stat(icon.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && access(icon.c_str(), R_OK) == 0) {
                        entry.localIcon = std::move(icon);
                        break;
                    }
                }
                entry.installedSize = installedSize(id);
                for (const auto& m : sfo) entry.metadata.push_back(m);
                seen.insert(id);
                entries.push_back(std::move(entry));
            } catch (const std::exception&) {
                // One broken metadata record must not hide the rest of the library.
            }
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); });
    return entries;
}
}
