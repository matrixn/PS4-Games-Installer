#include "ui.hpp"
#include <cassert>
#include <cstdio>
using namespace psgi;
int main() {
    Ui ui;
    ui.screen = Screen::Dashboard;
    ui.sidebar = true;
    const auto rows = ui.sidebarRows();
    assert(rows.back().name == "Settings" && rows[rows.size()-2].name == "Updates");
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
    std::puts("Settings sidebar, tabs and automatic saving passed");
}
