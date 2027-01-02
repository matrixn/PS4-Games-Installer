#include "ui.hpp"
#include "metadata.hpp"
#include "i18n.hpp"
#include <algorithm>
#include <map>

namespace psgi {
void Ui::openGamePage(const Entry& entry) {
    gameEntry = entry; pending = entry; gameTab = 0;
    detailsExpanded = technicalExpanded = false; detailIndex = detailScroll = 0;
    gamePackageIndex = 0; featureNotice.clear(); screen = Screen::GamePage;
}
std::vector<size_t> Ui::gamePackages() const {
    std::vector<size_t> matches;
    if (gameEntry.titleId.empty()) {
        for (size_t i = 0; i < available.size(); ++i)
            if (!gameEntry.url.empty() && available[i].url == gameEntry.url && packageKind(available[i]) == gameTab) matches.push_back(i);
        return matches;
    }
    for (auto index : relatedPackages(available, gameEntry.titleId))
        if (packageKind(available[index]) == gameTab) matches.push_back(index);
    return matches;
}
void Ui::openDetails(Screen from) {
    detailReturn=from; detailScroll=detailIndex=mediaIndex=0;
    detailsExpanded=technicalExpanded=false; screen=Screen::Details;
}
std::vector<DetailRow> Ui::detailRows() const {
    std::vector<DetailRow> rows;
    auto add=[&](const std::vector<std::pair<std::string,std::string>>& fields) {
        for(const auto& field:fields) {
            std::string value=field.second, key=field.first;
            for(auto& c:value) if(c=='\r'||c=='\t')c=' ';
            for(auto& c:key) if(static_cast<unsigned char>(c)<32)c=' ';
            size_t start=0; bool first=true;
            do {
                auto end=value.find('\n',start);
                auto line=value.substr(start,end==std::string::npos ? end : end-start);
                do {
                    const size_t width=first ? 72-std::min<size_t>(key.size()+2,45) : 72;
                    size_t cut=line.size();
                    if(cut>width) {
                        cut=line.rfind(' ',width);
                        if(cut==std::string::npos||cut<width/2)cut=width;
                        while(cut&&(static_cast<unsigned char>(line[cut])&0xc0)==0x80)--cut;
                        if(!cut)cut=width;
                    }
                    rows.push_back({first ? key : "",line.substr(0,cut),0}); first=false;
                    if(cut>=line.size())break;
                    line.erase(0,cut+(line[cut]==' ' ? 1 : 0));
                } while(!line.empty());
                if(end==std::string::npos)break;
                start=end+1;
            } while(start<=value.size());
        }
    };
    add(entryDetails(pending));
    if (!pending.installNotes.empty()) add({{"Install notes", pending.installNotes}});
    for(const auto& genre:displayCategories(pending))
        rows.push_back({tr(settings.language,"Filter genre","Filter genre"),genre,5});
    if(!pending.igdb.screenshots.empty())rows.push_back({tr(settings.language,"Screenshots","Screenshots"),std::to_string(pending.igdb.screenshots.size())+" images  >",3});
    if(!pending.igdb.videos.empty())rows.push_back({tr(settings.language,"Videos","Videos"),std::to_string(pending.igdb.videos.size())+" videos  >",4});
    rows.push_back({tr(settings.language,"Details","Details"),detailsExpanded ? "[-] Collapse" : "[+] Expand",1});
    if(detailsExpanded)add(entryAdditionalDetails(pending));
    rows.push_back({"Tech. details",technicalExpanded ? "[-] Collapse" : "[+] Expand",2});
    if(technicalExpanded)add(entryTechnicalDetails(pending));
    return rows;
}
std::vector<std::string> Ui::installNoteLines(size_t maxChars) const {
    std::vector<std::string> out;
    if (gameEntry.installNotes.empty()) return out;
    if (maxChars < 16) maxChars = 16;
    std::string text = gameEntry.installNotes;
    size_t start = 0;
    while (start <= text.size()) {
        auto nl = text.find('\n', start);
        std::string line = text.substr(start, nl == std::string::npos ? nl : nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        for (auto& ch : line) if (ch == '\t') ch = ' ';
        if (line.empty()) {
            out.push_back("");
        } else {
            while (!line.empty()) {
                size_t cut = line.size();
                if (cut > maxChars) {
                    cut = line.rfind(' ', maxChars);
                    if (cut == std::string::npos || cut < maxChars / 2) cut = maxChars;
                    while (cut && (static_cast<unsigned char>(line[cut]) & 0xc0) == 0x80) --cut;
                    if (!cut) cut = maxChars;
                }
                out.push_back(line.substr(0, cut));
                if (cut >= line.size()) break;
                line.erase(0, cut + (line[cut] == ' ' ? 1 : 0));
            }
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}
std::vector<std::string> Ui::details() const {
    std::vector<std::string> result;
    for(const auto& row:detailRows())result.push_back((row.key.empty() ? "" : row.key+": ")+row.value);
    return result;
}
Entry Ui::screenshot() const {
    Entry image;
    if(!pending.igdb.screenshots.empty()) image.coverUrl=pending.igdb.screenshots[std::min(mediaIndex,pending.igdb.screenshots.size()-1)].url;
    return image;
}
std::vector<std::string> Ui::videoRows() const {
    std::vector<std::string> result;
    for(const auto& video:pending.igdb.videos)result.push_back(video.name);
    return result;
}
bool Ui::handleDetails(Button button) {
    if (screen == Screen::GamePage) {
        if (button == Button::Circle) { screen = Screen::Dashboard; return true; }
        if (button == Button::Triangle) { featureReturn = Screen::GamePage; queueIndex = 0; screen = Screen::Queue; return true; }
        if (button == Button::R2 && !gameEntry.igdb.videos.empty() && !(settings.debugMode && gameTab == 3 && !videoDebugLogs.empty())) {
            commands.push_back({CommandType::OpenMedia, {}, 0, gameEntry.igdb.videos[0].url});
            featureNotice = "Opening trailer: " + gameEntry.igdb.videos[0].name;
            return true;
        }
        const bool hasNotes = !gameEntry.installNotes.empty();
        const size_t tabCount = hasNotes ? 6 : 5;
        if (!hasNotes && gameTab == 5) gameTab = 0;
        if (button == Button::L1 || button == Button::R1) {
            gameTab = (gameTab + (button == Button::L1 ? tabCount - 1 : 1)) % tabCount;
            gamePackageIndex = detailIndex = detailScroll = 0; pending = gameEntry; featureNotice.clear(); return true;
        }
        if (gameTab == 5) {
            const auto lines = installNoteLines(54);
            const size_t visible = 10;
            const size_t maxScroll = lines.size() > visible ? lines.size() - visible : 0;
            if (button == Button::Down && detailScroll < maxScroll) ++detailScroll;
            else if (button == Button::Up && detailScroll > 0) --detailScroll;
            return true;
        }
        if (gameTab == 3) {
            if (settings.debugMode && !videoDebugLogs.empty()) {
                if (button == Button::L2 && videoDebugScroll > 0) { videoDebugScroll = videoDebugScroll > 4 ? videoDebugScroll - 4 : 0; return true; }
                if (button == Button::R2 && videoDebugScroll + 1 < videoDebugLogs.size()) { videoDebugScroll = std::min(videoDebugScroll + 4, videoDebugLogs.size() - 1); return true; }
            }
            const size_t count = gameEntry.igdb.screenshots.size() + gameEntry.igdb.videos.size();
            moveMenuSelection(button, gamePackageIndex, count);
            if (button == Button::Cross && count) {
                pending = gameEntry; mediaReturn = Screen::GamePage;
                const auto shots = gameEntry.igdb.screenshots.size();
                if (gamePackageIndex < shots) { mediaIndex = gamePackageIndex; screen = Screen::Screenshots; }
                else {
                    mediaIndex = gamePackageIndex - shots;
                    if (mediaIndex < gameEntry.igdb.videos.size()) {
                        commands.push_back({CommandType::OpenMedia, {}, mediaIndex, gameEntry.igdb.videos[mediaIndex].url});
                        featureNotice = "Starting video in-app: " + gameEntry.igdb.videos[mediaIndex].name;
                    }
                }
            }
            return true;
        }
        if (gameTab == 4) {
            pending = gameEntry;
            const auto rows = detailRows(); moveMenuSelection(button, detailIndex, rows.size());
            if (button == Button::Cross && !rows.empty()) {
                const auto action = rows[detailIndex].action;
                if (action == 1) detailsExpanded = !detailsExpanded;
                else if (action == 2) technicalExpanded = !technicalExpanded;
                else if (action == 3 || action == 4) { mediaReturn = Screen::GamePage; mediaIndex = 0; screen = action == 3 ? Screen::Screenshots : Screen::Videos; }
                else if (action == 5) {
                    homeDashboard = false; library = Library::Available; updatesOnly = false; serverFavoritesOnly = false;
                    remoteGenre = rows[detailIndex].value; genresExpanded = true;
                    selected[static_cast<int>(library)] = 0; rebuild(); screen = Screen::Dashboard; return true;
                }
            }
            if (detailIndex < detailScroll) detailScroll = detailIndex;
            if (detailIndex >= detailScroll + 9) detailScroll = detailIndex - 8;
            return true;
        }
        const auto packages = gamePackages();
        if (button == Button::Square) {
            if (speedTesting) {
                featureNotice = "Speed test already running...";
            } else {
                speedTesting = true;
                speedTestNotice = "Starting source speed test...";
                featureNotice = "Running source speed test...";
                commands.push_back({CommandType::RunSpeedTest, {}, 0, ""});
            }
            return true;
        }
        moveMenuSelection(button, gamePackageIndex, packages.size());
        if (button == Button::Cross) {
            if (packages.empty()) { featureNotice = "No package available for this tab."; return true; }
            pending = available[packages.at(gamePackageIndex)];
            if (pending.queued) { featureNotice = "This package is already in Downloads."; return true; }
            const auto required = installationRequirements(pending, installed);
            if (!required.blockers.empty()) { featureNotice = required.blockers.front(); return true; }
            installReturn = Screen::GamePage; confirmInstall();
        }
        return true;
    }
    if(screen==Screen::Screenshots||screen==Screen::Videos) {
        if(button==Button::Circle){screen=mediaReturn;return true;}
        const auto count=screen==Screen::Screenshots ? pending.igdb.screenshots.size() : pending.igdb.videos.size();
        if(!count){screen=mediaReturn;return true;}
        auto direction=button;
        if(button==Button::Left||button==Button::L1)direction=Button::Up;
        if(button==Button::Right||button==Button::R1)direction=Button::Down;
        moveMenuSelection(direction,mediaIndex,count);
        if(screen==Screen::Screenshots&&button==Button::Triangle)commands.push_back({CommandType::RefreshArtwork,screenshot(),1,""});
        if(screen==Screen::Videos&&button==Button::Cross)commands.push_back({CommandType::OpenMedia,{},mediaIndex,pending.igdb.videos[mediaIndex].url});
        return true;
    }
    if(screen!=Screen::Details)return false;
    if(button==Button::Circle){screen=detailReturn;return true;}
    if((button==Button::Triangle&&!pending.igdb.screenshots.empty())||(button==Button::Square&&!pending.igdb.videos.empty())) {
        screen=button==Button::Triangle ? Screen::Screenshots : Screen::Videos;mediaIndex=0;mediaReturn=Screen::Details;return true;
    }
    const auto rows=detailRows();moveMenuSelection(button,detailIndex,rows.size());
    if(button==Button::Cross) {
        switch(rows[detailIndex].action) {
            case 1: detailsExpanded=!detailsExpanded;break;
            case 2: technicalExpanded=!technicalExpanded;break;
            case 3: screen=Screen::Screenshots;mediaIndex=0;mediaReturn=Screen::Details;break;
            case 4: screen=Screen::Videos;mediaIndex=0;mediaReturn=Screen::Details;break;
            case 5:
                homeDashboard = false; library = Library::Available; updatesOnly = false; serverFavoritesOnly = false;
                remoteGenre = rows[detailIndex].value; genresExpanded = true;
                selected[static_cast<int>(library)] = 0; rebuild(); screen = Screen::Dashboard; return true;
        }
    }
    if(detailIndex<detailScroll)detailScroll=detailIndex;
    if(detailIndex>=detailScroll+12)detailScroll=detailIndex-11;
    return true;
}
std::vector<std::string> Ui::genres() const { return genreNames; }
std::vector<std::string> Ui::sources() const { return sourceNames; }
bool Ui::hasServerFavorites() const {
    return std::any_of(available.begin(), available.end(), [](const Entry& entry) {
        return entry.serverFavorite && packageKind(entry) == 0;
    });
}
std::vector<SidebarRow> Ui::sidebarRows() const {
    std::vector<SidebarRow> rows{
        {tr(settings.language,"Dashboard","Dashboard"),"",5},
        {tr(settings.language,"Installed","Installed"),"",0},
        {tr(settings.language,"Available","Available"),"",1}
    };
    if(hasServerFavorites()) rows.push_back({tr(settings.language,"Server favorites","Server favorites"),"",3});
    rows.push_back({tr(settings.language,"Settings","Settings"),"",4});
    return rows;
}
size_t Ui::activeSidebarIndex() const {
    const auto rows=sidebarRows();
    if (homeDashboard) return 0;
    for(size_t i=0;i<rows.size();++i)
        if(rows[i].kind==(serverFavoritesOnly ? 3 : updatesOnly ? 2 : unsigned(library)))
            return i;
    return size_t(library) + 1;
}
std::vector<std::string> Ui::entrySourceLabels(const Entry& entry) const {
    std::vector<std::string> out;
    auto pushUnique = [&](const std::string& lbl) {
        if (lbl.empty()) return;
        for (const auto& existing : out) if (lower(existing) == lower(lbl)) return;
        out.push_back(lbl);
    };
    if (!serverGroupByGame) {
        pushUnique(entrySourceLabel(entry));
        return out;
    }
    if (!entry.titleId.empty() && packageKind(entry) == 0) {
        for (const auto& av : available) {
            if (packageKind(av) == 0 && lower(av.titleId) == lower(entry.titleId)) {
                pushUnique(entrySourceLabel(av));
            }
        }
    }
    if (out.empty()) pushUnique(entrySourceLabel(entry));
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        const bool al = lower(a) == "local", bl = lower(b) == "local";
        if (al != bl) return al;
        return lower(a) < lower(b);
    });
    return out;
}
const SourceSpeedResult* Ui::findSourceSpeed(const Entry& entry) const {
    const std::string sid = lower(entry.sourceId);
    const std::string lbl = lower(entrySourceLabel(entry));
    if (!sid.empty()) {
        for (const auto& sp : sourceSpeeds) {
            if (lower(sp.sourceId) == sid && sp.mbps > 0.0) return &sp;
        }
    }
    if (!lbl.empty()) {
        for (const auto& sp : sourceSpeeds) {
            if (lower(sp.label) == lbl && sp.mbps > 0.0) return &sp;
        }
        if (lbl == "local") {
            for (const auto& sp : sourceSpeeds) {
                if ((lower(sp.sourceId) == "internal" || lower(sp.sourceId) == "local") && sp.mbps > 0.0) return &sp;
            }
        }
    }
    return nullptr;
}
std::string Ui::speedTestSummaryText() const {
    if (speedTesting && !speedTestNotice.empty()) return speedTestNotice;
    if (sourceSpeeds.empty()) return "Test download speed for each active storage source (Local, Feral, TorBox) and share telemetry.";
    std::string out;
    for (const auto& sp : sourceSpeeds) {
        if (!out.empty()) out += "   ·   ";
        if (sp.mbps > 0.0) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s: %.1f MB/s", sp.label.c_str(), sp.mbps);
            out += buf;
        } else {
            out += sp.label + ": err";
        }
    }
    return out;
}
}
