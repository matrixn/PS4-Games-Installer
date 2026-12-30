#include "render.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <thread>

using namespace psgi;
int main() {
    char temporary[] = "/tmp/psgi-animation-XXXXXX";
    assert(mkdtemp(temporary));
    {
        Canvas canvas("assets/font.ttf"); Renderer renderer("assets"); ArtworkCache artwork(temporary);
        Ui ui; ui.screen = Screen::Dashboard; ui.loading = false; ui.library = Library::Available;
        Entry entry; entry.name = "Animation fixture"; entry.titleId = "CUSA00001";
        entry.localIcon = "assets/icon.png"; entry.url = "http://fixture/game.pkg";
        std::shared_ptr<Image> loaded;
        for (int i = 0; i < 200 && !loaded; ++i) {
            loaded = artwork.request(entry, true);
            if (!loaded) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        assert(loaded);
        ui.setLibraries({}, std::vector<Entry>{entry});
        for (auto layout : {Layout::Tiles, Layout::Summary}) {
            ui.settings.layout = layout; ui.settings.animations = true;
            renderer.draw(canvas, ui, artwork, 0); // Settle the artwork crossfade first.
            renderer.draw(canvas, ui, artwork, 10); const auto before = canvas.pixels;
            renderer.draw(canvas, ui, artwork, 12);
            size_t visibleChanges = 0; unsigned contrast = 0;
            // Measure exposed dashboard regions, outside game cards and text.
            for (int y = 0; y < Canvas::Height; ++y) for (int x = 0; x < Canvas::Width; ++x) {
                const size_t index = y * Canvas::Width + x;
                if (canvas.pixels[index] != before[index]) ++visibleChanges;
                for (unsigned shift : {0u, 8u, 16u}) {
                    int delta = int((canvas.pixels[index] >> shift) & 255) - int((before[index] >> shift) & 255);
                    contrast = std::max(contrast, unsigned(std::abs(delta)));
                }
            }
            // Keep the requested subtle background style while verifying that
            // its clock still moves particles in both dashboard layouts.
            assert(visibleChanges > 1000 && contrast > 0);
            if (layout == Layout::Tiles) {
                for (int y = 280; y < 380; ++y) for (int x = 450; x < 550; ++x)
                    assert(canvas.pixels[y * Canvas::Width + x] == before[y * Canvas::Width + x]);
            }
            ui.settings.animations = false;
            renderer.draw(canvas, ui, artwork, 20); const auto paused = canvas.pixels;
            renderer.draw(canvas, ui, artwork, 30); assert(canvas.pixels == paused);
            std::printf("%s: %zu exposed pixels moved; peak channel contrast %u; disabled animation stays still\n",
                        layout == Layout::Tiles ? "Tiles" : "Summary", visibleChanges, contrast);
        }
        ui.screen = Screen::GamePage; ui.gameEntry = entry; ui.gameTab = 1; ui.settings.animations = false; ui.status.clear();
        std::vector<std::vector<uint32_t>> styles;
        for (unsigned i = 0; i < 4; ++i) {
            ui.settings.gamePageStyle = static_cast<GamePageStyle>(i);
            renderer.draw(canvas, ui, artwork, 31); styles.push_back(canvas.pixels);
        }
        for (size_t i = 0; i < styles.size(); ++i) for (size_t j = i+1; j < styles.size(); ++j) {
            size_t changed = 0;
            for (size_t k = 0; k < styles[i].size(); ++k) if (styles[i][k] != styles[j][k]) ++changed;
            assert(changed > 100000);
        }
        ui.screen = Screen::Dashboard;
        const int xs[] = {1245,55,1245,55,650,650};
        const int ys[] = {55,55,901,901,55,901};
        for (unsigned i = 0; i < 6; ++i) {
            ui.settings.notificationPosition = static_cast<NotificationPosition>(i);
            const double moment = 100 + i*10;
            renderer.draw(canvas, ui, artwork, moment); const auto before = canvas.pixels;
            ui.status = "Position test " + std::to_string(i);
            renderer.draw(canvas, ui, artwork, moment+1);
            const size_t pixel = size_t(ys[i]+10)*Canvas::Width+xs[i]+10;
            assert(canvas.pixels[pixel] != before[pixel]);
            renderer.draw(canvas, ui, artwork, moment+7);
            assert(canvas.pixels[pixel] == before[pixel]);
        }
        ui.screen = Screen::GameStyle; ui.status.clear(); ui.gameStyleIndex = 0;
        renderer.draw(canvas, ui, artwork, 200); const auto preview0 = canvas.pixels;
        ui.gameStyleIndex = 1; renderer.draw(canvas, ui, artwork, 201);
        size_t previewChanges = 0;
        for (int y=205; y<727; ++y) for (int x=700; x<1630; ++x)
            if (canvas.pixels[size_t(y)*Canvas::Width+x] != preview0[size_t(y)*Canvas::Width+x]) ++previewChanges;
        assert(previewChanges > 10000);
        ui.screen = Screen::Settings; ui.draft = ui.settings;
        ui.settings.animations = true; ui.draft.animations = false;
        renderer.draw(canvas, ui, artwork, 40); const auto paused = canvas.pixels;
        renderer.draw(canvas, ui, artwork, 50); assert(canvas.pixels == paused);
    }
    std::filesystem::remove_all(temporary);
}
