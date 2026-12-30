#include "ui.hpp"
#include "metadata.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
using namespace psgi;
int main() {
    Entry metadataEntry;
    readIgdb(metadataEntry, R"({"media":{"cover":{"url":"http://nas/cover.jpg","thumbnail_url":"http://nas/cover-384.jpg"},"artworks":[{"url":"http://nas/hero.jpg"}],"screenshots":[{"url":"http://nas/shot.jpg"}]}})");
    assert(metadataEntry.igdb.cover == "http://nas/cover.jpg" && metadataEntry.igdb.coverThumbnail == "http://nas/cover-384.jpg" && metadataEntry.igdb.backdrop == "http://nas/hero.jpg");
    Ui ui;
    ui.screen = Screen::Dashboard;
    ui.sidebar = true;
    const auto rows = ui.sidebarRows();
    assert(rows.back().name == "Settings");
    for (const auto& row : rows) assert(row.name != "Updates");
    ViewState previousView; previousView.available = true; previousView.updatesOnly = true;
    ui.restoreView(previousView); assert(!ui.updatesOnly && ui.library == Library::Available);
    ui.sidebar = true;
    ui.sidebarIndex = rows.size()-1;
    ui.handle(Button::Cross);
    assert(ui.screen == Screen::Settings && ui.settingsTab == 0);
    for (const auto& option : ui.options()) assert(option != "Settings");
    ui.handle(Button::R1);
    assert(ui.settingsTab == 1 && ui.settingsIndex == 0);
    const auto previous = ui.draft.layout;
    ui.handle(Button::Cross);
    assert(ui.draft.layout != previous);
    Command command;
    assert(ui.take(command) && command.type == CommandType::Save && command.configuration.has_value());
    assert(command.configuration->layout == ui.draft.layout);
    ui.handle(Button::L1);
    assert(ui.settingsTab == 0);
    ui.settingsIndex = 1;
    ui.handle(Button::Cross);
    assert(ui.take(command) && command.type == CommandType::Keyboard);
    ui.finishEdit("http://server/games");
    assert(ui.take(command) && command.type == CommandType::Save);
    assert(command.configuration->sources[0].url == "http://server/games");
    ui.handle(Button::Circle);
    assert(ui.screen == Screen::Dashboard && ui.sidebar);
    ui = Ui{}; ui.screen = Screen::Settings; ui.settingsTab = 1; ui.settingsIndex = 7; ui.draft = ui.settings;
    ui.handle(Button::Cross); assert(ui.screen == Screen::GameStyle);
    ui.handle(Button::Up); ui.handle(Button::Cross);
    assert(ui.take(command) && command.type == CommandType::Save && command.configuration->gamePageStyle == GamePageStyle::Library);
    ui.handle(Button::Circle); assert(ui.screen == Screen::Settings);
    ui = Ui{};
    auto entries = parseCatalog(R"({"DATA":{"http://nas/base":{"name":"Alpha","title_id":"CUSA00001","category":"games"},"http://nas/update":{"name":"Patch","title_id":"CUSA00001","category":"updates","version":"1.02"},"http://nas/dlc":{"name":"DLC","title_id":"CUSA00001","category":"dlc"}}})", "");
    assert(!installationRequirements(entries[1], {}, {entries[0]}).blockers.empty());
    ui.setLibraries(std::vector<Entry>{}, entries); ui.library = Library::Available; ui.rebuild(); ui.screen = Screen::Dashboard;
    ui.handle(Button::Cross); assert(ui.screen == Screen::GamePage);
    ui.handle(Button::R1); assert(ui.gameTab == 1 && ui.gamePackages().size() == 1);
    ui.handle(Button::Cross); assert(ui.screen == Screen::GamePage && !ui.featureNotice.empty());
    ui.installed = {entries[0]}; ui.rebuild();
    ui.handle(Button::Cross); assert(ui.screen == Screen::ConfirmInstall);
    ui.handle(Button::Cross); assert(ui.take(command) && command.type == CommandType::Install);
    assert(command.entry.url == "http://nas/update");
    ui.handle(Button::R1); assert(ui.gameTab == 2 && ui.gamePackages().size() == 1);
    ui.handle(Button::Cross); assert(ui.screen == Screen::ConfirmInstall && ui.pending.url == "http://nas/dlc");
    ui.screen = Screen::GamePage; ui.handle(Button::Triangle); assert(ui.screen == Screen::Queue);
    ui.handle(Button::Circle); assert(ui.screen == Screen::GamePage);
    ui.gameEntry.igdb.screenshots.push_back({"Screenshot 1", "http://nas/shot.jpg"});
    ui.gameEntry.igdb.videos.push_back({"Trailer", "http://nas/video"});
    ui.screen = Screen::GamePage; ui.gameTab = 2; ui.handle(Button::R1);
    assert(ui.gameTab == 3); ui.handle(Button::Cross); assert(ui.screen == Screen::Screenshots);
    ui.handle(Button::Circle); assert(ui.screen == Screen::GamePage);
    ui.gamePackageIndex = 1; ui.handle(Button::Cross); assert(ui.screen == Screen::Videos);
    ui.handle(Button::Circle); ui.handle(Button::R1); assert(ui.gameTab == 4);
    assert(parseSettings(serializeSettings(ui.settings)).gamePageStyle == GamePageStyle::Focus);
    assert(parseSettings(R"({"content_urls":{"games":""}})").gamePageStyle == GamePageStyle::Focus);
    for (unsigned i = 0; i < 4; ++i) {
        ui.settings.gamePageStyle = static_cast<GamePageStyle>(i);
        assert(parseSettings(serializeSettings(ui.settings)).gamePageStyle == ui.settings.gamePageStyle);
    }
    char tmp[] = "/tmp/psgi-style-XXXXXX"; assert(mkdtemp(tmp));
    ui = Ui{}; ui.screen = Screen::GameStyle; ui.draft = ui.settings;
    for (unsigned i = 1; i < 4; ++i) {
        ui.gameStyleIndex = i; ui.handle(Button::Cross);
        assert(ui.take(command) && command.type == CommandType::Save);
        saveSettings(tmp, *command.configuration);
        ui.settings = loadSettings(tmp); ui.draft = ui.settings;
        assert(static_cast<unsigned>(ui.settings.gamePageStyle) == i);
    }
    for (unsigned i = 0; i < 6; ++i) {
        ui.settings.notificationPosition = static_cast<NotificationPosition>(i);
        saveSettings(tmp, ui.settings);
        assert(static_cast<unsigned>(loadSettings(tmp).notificationPosition) == i);
    }
    ui = Ui{}; ui.screen = Screen::Settings; ui.settingsTab = 1; ui.settingsIndex = 8; ui.draft = ui.settings;
    ui.handle(Button::Right);
    assert(ui.take(command) && command.type == CommandType::Save && command.configuration->notificationPosition == NotificationPosition::TopLeft);
    std::filesystem::remove_all(tmp);
    std::puts("Settings, game tabs, installation guards and automatic saving passed");
}
