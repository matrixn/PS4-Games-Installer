# Changelog

## r50.93

- **Source Filter on `Available` (`src/ui.hpp`, `src/library.hpp`, `src/library.cpp`, `src/ui.cpp`, `src/render.cpp`)**:
  - Added **`Source: All`** (or any single server source: `local`, `cloud-feral`, `cloud-torbox`, `cloud-<host>`) chip in the `Available` toolbar and top row of the **`Options` → `Filters & View` drawer**.
  - Works seamlessly with both `group_by_game = true` (keeps games present on the selected source and highlights that source) and `false`.
- **Ungrouped Source Badges & Drawer Fix (`src/ui_details.cpp`, `src/render.cpp`)**:
  - When `group_by_game` is `false`, each separate card now shows only its own source tag rather than all sources sharing the `Title ID`.
  - Replaced fragile hardcoded row indices in the `Filters & View` drawer renderer with row-label checks so `Not installed only`, `Reset filters`, and `More options` align cleanly.

## r50.91

- **Speed Test Moved to `Square` (`□`) (`src/ui_details.cpp`, `src/render.cpp`)**:
  - Replaced `TouchPad` speed-test trigger on `GamePage` tabs `0..2` with **`Button::Square`** (`□`).
  - Replaced `Touch: Test` pill with a crisp pink square icon + `Test`, updated `SELECTED PACKAGE` copy to `Speed not tested (Square)`, and updated bottom hints to `□ Speed test`.
- **Hide Empty `INSTALL NOTES` Tab (`src/ui_details.cpp`, `src/render.cpp`)**:
  - `INSTALL NOTES` tab is now hidden when a game has no server `install_notes` (`5` evenly spaced tabs instead of `6`; `L1`/`R1` skips tab `5`).
- **Synced `group_by_game` & Source Pill Priority (`src/ui.hpp`, `src/library.hpp`, `src/library.cpp`, `src/ui.cpp`, `src/app.cpp`, `src/render.cpp`)**:
  - Reads `group_by_game` from Playarr Server `v0.2.90` feed JSON and `/api/v1/speedtest/sources` (configured next to the `[RUS]` filter in Admin Settings → Scanning).
  - Prioritizes `local` first on 3+ source tiles (`local`, `cloud-feral`, `+1`).

## r50.90

- **Source Tags & `Both`-Storage Grouping (`src/catalog.hpp`, `src/catalog.cpp`, `src/library.cpp`, `src/render.cpp`)**:
  - Parsed `source_id`, `source_name`, `source_provider`, and `source_label` from catalog feeds (with URL/hostname fallback: `local`, `cloud-feral`, `cloud-torbox`, `cloud-<host>`).
  - Grouped duplicate base-game entries sharing the same `titleId` into a **single card** in `Available` (preferring `local` representative) while displaying color-coded source pill(s) on every card and keeping all variants selectable on `GamePage`.
  - Expanded **`GamePage` Tab 0 (`SYNOPSIS`)** to show all available base-game sources side-by-side when a game exists on multiple sources so users can choose source X or Y directly to download.
- **Per-Source Speed Test & Touchpad Shortcut (`src/ui.hpp`, `src/pad_native.hpp`, `src/video.cpp`, `src/http.cpp`, `src/app.cpp`, `src/ui_details.cpp`, `src/render.cpp`)**:
  - Added **`Button::TouchPad`** (`ORBIS_PAD_BUTTON_TOUCH_PAD` / `0x00100000u` on PS4, `SDLK_f` on desktop) and a crisp **`TOUCH`** hint icon.
  - Added **`Settings → Connection → Source Speed Test`** (always visible) and **`Touch: Test`** / **`XX.X MB/s`** pills next to every downloadable source row on `GamePage` (plus `Source` and `Speed` in the right-hand package panel).
  - Implemented zero-buffer Range/redirect `httpSpeedTestDownload()` (host libcurl + native `sceHttp`), local `speedtests.json` persistence, and `POST /api/v1/speedtest/report` telemetry to **Playarr Server `v0.2.89`**.

## r50.89

- **3-Step First-Run Setup Wizard (`src/ui.hpp`, `src/ui.cpp`, `src/app.cpp`, `src/render.cpp`, `src/main.cpp`)**:
  - Auto-opens on **non-branded** builds when `wizard_completed` is `false` and no server URL is configured (skipped on branded builds).
  - **Step 1 — Welcome**: Language toggle (`English` / `Romana`), 3 concise summary cards, and subtle open-source / ban / misuse disclaimer.
  - **Step 2 — Server URL & Test**: Editable URL field (`X`), `Test Connection`, `Scan Local Network`, and a **`PUBLIC TEST / DEMO SERVER`** card (`https://playarr.raduta.synology.me/feeds/games`) with one-press **`Use Server`** auto-fill & test.
  - **Step 3 — Link Console (Optional)**: Benefits overview, auto-generated pairing code + server-specific `/activate` URL when configured (or friendly skip/back message when no server is set).
  - Consistent **`Back` / `Cancel` / `Skip` / `Next` (`Finish`)** controls across all 3 steps, persisting `wizard_completed: true`.
- **Smart URL Normalization & `localhost` Guard (`src/settings.hpp`, `src/settings.cpp`, `src/app.cpp`)**:
  - Auto-normalizes bare origins (`https://host`, `http://ip:port`) and web UI paths (`/library`, `/login`, `/guide`, `/admin`) to `/feeds/games`, with automatic `/games` fallback in `TestSource` and `Refresh`.
  - Detects `localhost` / `127.0.0.1` / `[::1]` and shows a clear PS4-specific warning.
- **Wizard Re-run & Settings Reset (`Settings → Account` & Boot Shortcut)**:
  - Added **`Run Setup Wizard`**, **`Reset All Settings`** (with confirmation modal `Screen::ConfirmResetSettings` deleting `config.json` and unlinking the console token while preserving games/ratings/history), and **`L2 + R2`** hold shortcut during `Splash`.

## r50.88

- **Restore Pre-Redesign Classic Ocean Background (`src/canvas.cpp`, `src/render.cpp`)**:
  - Reverted `Canvas::background()` from the sanctuary/circuit/Dacian motif experiment back to the original clean ocean gradient + 18 gently drifting AA bubbles (`r50.32`), optimized with a cached static gradient buffer (`std::memcpy`) and pre-baked per-bubble fill/ring alpha masks.
  - Removed unused `src/glow_sprites_embed.hpp` (preserved in git history at `r50.87`).
  - Kept the enlarged transparent Sarmizegetusa Draco logo + softly-rounded 4-color spinning diamond ring, `PLYR00001`, `[● XX FPS]` pill + Debug timing, and all `r50.86`/`r50.87` rendering optimizations.
  - Updated the `Background Animation` setting description to match the restored bubbles.

## r50.87

- **`Installed` / `Available` Performance Pass (`src/canvas.hpp`, `src/canvas.cpp`, `src/render.cpp`)**:
  - Fixed `interiorOpaque` detection in `buildScaledImage()` so `std::memcpy` executes for interior rows of rounded covers (`8x imageRounded(warm)`: `0.46 ms → 0.30 ms`).
  - Added `Canvas::roundedWithHole()` to avoid blending `~418k` hidden card pixels underneath opaque covers in `Tiles` view.
  - Switched `Installed` / `Available` tile covers and `Dashboard` banner cover from `fullSize=true` (`1920×1080`) to `fullSize=false` (`768px` max) and avoided redundant `previousBackground` draws in `Summary` mode.
  - Pre-baked `stars()` into cached `uint8_t` alpha masks per size (zero trig, sort, or per-scanline `rectangle()` calls per frame).
- **Optional Debug Frame Breakdown (`src/ui.hpp`, `src/render.cpp`, `src/main.cpp`)**:
  - Added lightweight `b:X u:X p:Xms` (`bg` / `ui` / `present`) timing displayed beside the FPS pill only when **`Debug Mode`** is enabled.

## r50.86

- **Real Pillow `GaussianBlur` Glow Sprites (`src/glow_sprites_embed.hpp`, `src/canvas.cpp`)**:
  - Replaced analytical radial disk and comet masks with **pre-rendered raw grayscale alpha masks** generated offline via Pillow `ImageFilter.GaussianBlur` (`comet` `320×36` halo + core, `disk48`, `disk96`, `disk160`; `60,160` bytes total in `.rodata` with zero runtime decode and zero `stb_image` link dependency in `Playarr-Loader`).
  - Upgraded sun auras, spiral glows, ray tips, comet trails, and jewel nodes to softer optical bloom using pure integer additive blits.
- **Game-Page FPS Optimizations (`src/canvas.cpp`)**:
  - Replaced `/ 255` integer division in `blend()` with fast division-free `>> 8` shifts and added `blendColorSpan()` for `rectangle()` and `rounded()` interior rows.
  - Added **pre-scaled LRU caches** (keyed by pointer, dimensions, and sampled pixel signature) for `Canvas::image()` (up to 3 large `>500k px` backdrops) and `Canvas::imageRounded()` (up to 64 tiles with pre-baked bilinear resampling and SDF rounded-box AA alpha), blitting opaque interior rows with `std::memcpy`.
  - Reused a static `pulseHeads` buffer in `Canvas::background()` to avoid per-frame vector allocation.
  - Host `-O2` full `renderer.draw()` benchmark: `Dashboard` **6.50 ms** (`153.8 FPS`), `Installed` **5.89 ms** (`169.7 FPS`), `Available` **8.32 ms** (`120.2 FPS`), `GamePage` **15.74 ms** (`63.5 FPS`), `Settings` **6.68 ms** (`149.8 FPS`).

## r50.85

- **Smoothly Rounded Diamond Logo Ring (`src/render.cpp`)**:
  - Increased corner rounding on the spinning 4-color diamond halo ring (`diagRadius=64.0, cornerR=20.5` in main header; `52.0, 16.5` in `Settings`) so it smoothly hugs the curved contour of the Draco serpent.
- **TV-Readable Live FPS Pill (`src/render.cpp`, `src/canvas.cpp`)**:
  - Converted the permanent `FPS` readout into a crisp `[● XX FPS]` pill (`16px` bold on dark background) placed cleanly below the lifted HDD free-space bar (removing the intersecting `y=134` horizontal line beneath the status cluster) and neatly beside `Auto-saved` on `Settings`.

## r50.83

- **Enlarged Outer Spinning Diamond Logo Ring (`src/render.cpp`)**:
  - Expanded the cached 4-color rotating diamond halo ring cleanly outside the Draco serpent silhouette so it glows visibly along all four sides (main header `diagRadius=62.0`, `Settings` `50.5`), increasing ring thickness and bloom (`0.56 → 0.68`) and shifting `"Playarr"` / `"Settings"` labels slightly right for breathing room.

## r50.82

- **Static `BgLayout` Cache & Integer-Blit Glow Sprites (`src/canvas.cpp`, `src/render.cpp`)**:
  - Replaced per-frame pixel-by-pixel SDF math with a **cached `1920×1080` static base per `BgLayout`** (`memcpy` per frame) and **pre-baked `uint8_t` alpha glow sprites** blended with pure integer additive arithmetic (eliminating `sqrt`, `atan2`, `pow`, `sin`, `cos` from per-pixel frame loops).
  - Pre-baked continuous silk comet masks (`320×28`), soft radial aura disks (`28`/`56`/`120`), Andesite Sun petal sprites, wolf-tooth wave layers, meanders, and spiral coils + orbiting luminous points.
  - Optimized the diamond 4-color spinning logo ring (`drawLogoRing`) with a cached pixel offset list + 256-entry RGB LUT (`<0.1 ms/frame`).
  - Host `-O2` background render benchmark: `Settings` **1.81 ms**, `Dashboard` **2.15 ms**, `Grid` **2.41 ms**, `GamePage` **4.04 ms**.
  - Fixed OpenOrbis `-Wc++11-narrowing` casts in `bakeSun`.
- **Permanent Live FPS Counter & 60 FPS Pacing (`src/ui.hpp`, `src/main.cpp`, `src/render.cpp`)**:
  - Added an **always-visible live `FPS` counter** directly beneath the top-right HDD free-space bar (`Settings`: beneath `Auto-saved`), independent of `Debug Mode` (color-coded green ≥ 45, cyan 25–44, gold 15–24, red < 15).
  - Relaxed loop frame pacing from `33 ms` (~30 FPS cap) to `16 ms` (~60 FPS cap).

## r50.81

- **Diamond-Shaped Spinning Gradient Ring (`src/render.cpp`)**:
  - Replaced the circular logo halo ring with a **45°-rotated rounded-diamond SDF** sized directly from `assets/playarr-icon.png` so the spinning **Gold / Light Blue / Dark Gray / Crisp White** glow hugs the exact outer silhouette of the Draco serpent emblem (main header `diagRadius=55.2`, `Settings` `44.5`).
  - Boosted outer bloom slightly (`0.48f → 0.56f`) for clear separation against the steel-slate header.

## r50.80

- **HD Anti-Aliased SDF Lighting & Full-Petal Dacian Motifs (`src/canvas.cpp`)**:
  - Replaced 1-px integer pixel drawing with exact **SDF anti-aliased grooves, arcs, and additive luminous bloom** (eliminating the jagged/8-bit appearance).
  - Rebuilt `pulseAlong` with continuous per-pixel SDF fade (smooth silk comet trails with zero beading).
  - Rebuilt **Sarmizegetusa Andesite Sun Discs** with **full radial-gradient triangular petals**, sweeping gold/white/cyan illumination, and double mystic aura.
  - Thickened and intensified **wolf-tooth chevrons** (with glowing inner triangle waves), **step-meanders**, **Dacian royal spirals**, and **jewel socket nodes** with stronger saturated glow.
  - Fixed OpenOrbis `clang++` `std::clamp` float/double overload deduction in `grooveLine`.
- **Larger Client Logo & Restored 4-Color Spinning Ring (`src/render.cpp`)**:
  - Enlarged the transparent Draco logo to **`114×114`** in the main header (`Settings`: **`92×92`**).
  - Restored the smooth spinning conic-gradient halo ring around both logos using **Dacian Gold (`#d4a857`) → Light Blue (`#38bdf8`) → Dark Gray (`#233042`) → Crisp White (`#fafcff`)**.

## r50.79

- **Clean-Cropped & Enlarged Transparent Logo (Client & Loader)**:
  - Removed all outer dark background and concentric rings from the official **Sarmizegetusa Draco Hybrid** logo (flood-fill with inner-diamond shield protection), cropping tightly so the dragon and `△○×□` symbols fill ~96% of the icon.
  - Updated `assets/playarr-icon.png` (512×512 RGBA), `assets/icon.png` (512×512 RGBA), `assets/icon.svg`, and embedded `src/playarr_logo_embed.hpp` (224×224 RGBA PNG, 82.3 KB) for full transparency directly on the steel-slate UI even after `Playarr.self` hot-updates.
  - Added clean opaque `assets/icon0.png` (512×512 RGB on `#0e1d30`, zero outer rings) for PS4 home-screen `sce_sys/icon0.png` via `scripts/metadata.py`.
  - Preserved alpha (`RGBA`) in `Makefile` `assets/icon.png` rule and pointed `src/loader.cpp` to `/app0/assets/playarr-icon.png`.
  - Enlarged logo rendering without square clipping frames across main header (`96×96` over soft gold+cyan aura), `Settings` header (`82×82`), `Splash` (`260×260`), and `Playarr-Loader` (`168×168`).

## r50.77

- **Embedded Official Logo in `Playarr.self` (`src/playarr_logo_embed.hpp`, `src/render.cpp`)**:
  - Embedded the official **Sarmizegetusa Draco Hybrid** logo (256×256 JPEG q92, 19.9 KB) directly into `Playarr.self` and prioritized it in `Renderer::Renderer()` for both `playarrIcon` and fallback `placeholder`. This fixes missing/old icons when running a hot-updated `Playarr.self` over an older installed `.pkg` whose `/app0/assets/` still contains the previous icon.
  - Note: updating the PS4 home-screen icon (`sce_sys/icon0.png`) and moving to the new `TITLE_ID=PLYR00001` requires installing the `r50.77` `.pkg` once.
- **Animated Geto-Dacian Motifs & Mystic Aura (`src/canvas.cpp`, `src/render.cpp`)**:
  - Added **pulse-activated wolf-tooth chevron friezes (`/\/\/\`)** along the header, `Dashboard` divider, and `GamePage` header that flare with golden/cyan mystic aura as light pulses sweep past them.
  - Added **Sarmizegetusa Regia Andesite Sun Discs** (solar rosettes with sweeping illuminated rays) in the lower sidebar, cradling the `GamePage` cover medallion, and on the `Generic`/`Splash` screen.
  - Added **Dacian royal spirals** with animated luminous beads and radial aura halos flanking `Settings`, below the sidebar sun disc, beneath the `GamePage` cover pedestal, and on the `Grid` edge.
  - Added **step-meander friezes** matching the logo frame motif in header/footer corners (tucked cleanly between `y=134` and `y=146` under the HDD bar), and updated the `Background Animation` description.

## r50.76

- **Screen-Adaptive Mystic Sanctuary Background (`src/canvas.hpp`, `src/canvas.cpp`, `src/render.cpp`)**:
  - Replaced the generic high-tech circuit pattern with layout-specific carved steel-slate engravings (`BgLayout::Generic`, `Dashboard`, `Grid`, `Settings`, `GamePage`) that mirror the interior diamond emblem of the Playarr logo by **accompanying the actual UI geometry**:
    - **Header**: straight dual horizontal rails with inlaid antique Dacian gold chevron ticks and a curved cradle around the top-right status cluster.
    - **Sidebar**: narrow vertical sanctuary rails with curved button brackets and flickering diamond/round jewel dots aligned to each menu button, plus a subtle segmented ring seal below the list.
    - **Dashboard**: curved corner brackets around the `Featured` banner and 4 `Top Genres` cards, vertical gap channels, clean horizontal rail break around `"TOP GENRES"`, and pulses flowing beneath the translucent boxes.
    - **Installed / Available Grid**: horizontal channels flowing underneath rows and through the exact card gaps, vertical column gap rails with curved cross-intersection brackets, and outer frame brackets.
    - **Settings**: full-width header/tab gap dividers, tall left/right bracket spines, and row-aligned horizontal grooves flowing beneath every setting card (removed redundant second `background()` call).
    - **GamePage**: curved sanctuary medallion arcs cradling the cover poster box, exact gap spines between Cover / `SYNOPSIS` / `SELECTED PACKAGE`, and horizontal rails passing under the translucent panels.
  - Added deterministic **organic random flicker** to glowing cyan/gold segments, brackets, and junction jewels, plus smooth looping light-blue and subtle Dacian gold pulses underneath translucent UI surfaces.
  - Updated the `Background Animation` description to match.

## r50.75

- **Etched Steel Circuit Background (`src/canvas.cpp`)**:
  - Replaced dark concentric circles with a brighter, crisp steel-slate backdrop (`#102033` → `#1d3550`) matching the interior of the official Playarr diamond emblem.
  - Added **3D etched dark grooves** (deep `#050b12` line + bevel shadow + `#355c82` highlight) in balanced horizontal, vertical, 45° diagonal, and diamond circuit patterns.
  - Added **animated electric light-blue neon pulses** traveling smoothly in loops along the dark grooves (plus subtle occasional Dacian gold pulses) and **organic randomly-igniting nodes & groove segments**.
- **Zero Fog & Subtle Glass Transparency (`src/render.cpp`)**:
  - Removed heavy dark fog overlays from `Dashboard`, `Installed`, `Available`, `Settings`, and `GamePage` so the etched animated background reads crystal-clear everywhere.
  - Applied subtle glass transparency (`alpha 178–214`) to game cards, `Dashboard` panels, `Settings` tabs/cards, and `GamePage` panels, removing the redundant overlapping lower card fill on `Installed`/`Available` tiles to eliminate double-alpha seams.
  - Updated the `Background Animation` description to reflect the animated steel circuit grooves and electric pulses.
  - Strengthened the **Dacian Gold (`#d4a857`) + Neon Light Blue (`#38bdf8`)** pairing on focused buttons, tabs, toggles, badges, and glowing `leftAccentBar()`.

## r50.74

- Finish unifying all remaining legacy blue surface tints (`src/render.cpp`) — menus, toasts, Settings tabs/rows, Filter drawer, and `PairConsole` modal — onto the **Obsidian Slate + Dacian Gold + Electric Cyan** palette.
- Update `Background Animation` and `Game Page Style` descriptions to match the new unified design system, and update `README.md` project/release links to `matrixn/PS4-Games-Installer` & `matrixn/PS4-Games-Server` (retaining upstream attribution).

## r50.73

- **Official Sarmizegetusa Draco Hybrid Logo & Complete Title ID Separation**:
  - Replaced `assets/icon.png`, `assets/playarr-icon.png`, and embedded `assets/icon.svg` with the new **Sarmizegetusa Draco Ouroboros** diamond logo (`sce_sys/icon0.png` on PS4 home screen, header logo, Splash, Settings, About, and Playarr-Loader).
  - Separated fully from upstream: changed **`TITLE_ID`** from `PGIN00001` to **`PLYR00001`** and **`CONTENT_ID`** from `IV0000-PGIN00001_00-PS4GAMEINSTALLER` to **`IV0000-PLYR00001_00-PLAYARRINSTALLER`** across `Makefile`, `scripts/package.py`, `src/app.cpp`, `src/console.cpp`, `src/installed.cpp`, and all unit tests. User console data remains in `/data/PS4-Game-Installer`.
- **Unified Mature UI Redesign — "Sarmizegetusa Gold & Electric Slate"** (`src/canvas.cpp`, `src/render.cpp`, `src/loader.cpp`):
  - Replaced floating bokeh circles with a deep obsidian-slate backdrop (`#060b12` → `#0d1826`), subtle **Sarmizegetusa concentric sanctuary rings**, and **animated electric cyan & Dacian gold pulses** traveling along arcs and horizontal circuit rails.
  - Added soft 3-layer **electric glow** around `leftAccentBar()` on all focused items (sidebar, tiles, cards, tabs, settings, drawer, modals, toasts).
  - Replaced the rainbow icon ring with a **Dacian Gold frame with traveling Electric Cyan pulse**.
  - Removed dynamic per-game cover-color accent adaptation on `Screen::GamePage`: every screen and game now uses the unified mature **Dacian Gold (`#d4a857`) + Electric Cyan (`#38bdf8`) + Obsidian Slate (`#0d1624`)** design system.

## r50.72 (final polished build of r50.71 redesign)

- **Top-right Header Status Cluster** (`src/storage.hpp`, `src/storage.cpp`, `src/filesystem_native.cpp`, `src/ui.hpp`, `src/app.cpp`, `src/render.cpp`):
  - Added live console link badge (**`● Linked`** green / **`● Not linked`** red) above the header line.
  - Moved the active screen counter (`60 pkgs` / `24 titles` / `14 titles`) into a crisp header pill next to link status.
  - Added **HDD Free / Total progress bar** (`freeBytes / totalBytes` populated from real `statfs`/`statvfs` capacity).
- **Cleaner Sidebar & `L1 / R1` Cycling** (`src/render.cpp`, `src/ui.cpp`):
  - Removed the `LIBRARY` label and raised `Dashboard` to align flush with the right-hand `Dashboard` title (`y=206`).
  - **`L1 / R1`** now cycles cleanly through **`Dashboard` → `Installed` → `Available` → `Settings`** (hint updated to `Navigate`).
- **Redesigned Game Tiles (`Installed` & `Available`)** (`src/render.cpp`):
  - Larger `355 × 342` elevated 4×2 cards with full-width rounded cover artwork (`343 × 210`), bottom scrim gradient for crisp year/added chips, status pill, bold title, scrolling category, footer divider, size, and star rating with clean left accent bar focus.
- **Hide Media/Utility Apps from Installed Games** (`src/installed.cpp`):
  - Filters well-known PS4 streaming/media/utility apps (`YouTube`, `Netflix`, `Spotify`, `Plex`, `Twitch`, `Disney+`, `Prime Video`, `Media Player`, `SHAREfactory`, `Internet Browser`, `PS Store`, `Remote Play`, etc.) that share `CATEGORY="gd"` and `CUSA` prefixes with games.
- **Settings Reordering** (`src/ui.cpp`):
  - **Connection**: removed `Connection setup helper`; `Test Connection` is now shown **only when `Debug Mode` is ON**; ordered **`Search Local Network` → `Games JSON URL` → (`Test Connection`) → `Additional Catalog Sources` → `Server Profiles`**.
  - **Display**: ordered **`Background Animation` → `Refresh on Startup` → `Language` → `Game Page Style` → `Notification Position` → `Debug Mode`**.

## r50.70

- Update **`Screen::About`** (`src/render.cpp`) credits to list **Raduta Alex-Radu (`matrixn`)**, co-development with **Antigravity (Google DeepMind AI)**, and upstream attribution (`e1z0 / Vintage2000.org`).

## r50.69

- Update **`Screen::About`** (`src/render.cpp`) and **`README.md`** to list **TorBox** and **Feral Hosting** cloud storage support alongside internal NAS libraries (via Playarr Server `v0.2.82+` direct `HTTP 302` CDN redirects) and the **`INSTALL NOTES`** tab.

## r50.68

- Add a dedicated **`INSTALL NOTES`** tab (tab index `5`) on **`Screen::GamePage`** displaying per-game custom installation steps/warnings sent from Playarr Server (`install_notes` in catalog JSON):
  - Parsed and round-trip cached in `src/catalog.hpp` / `src/catalog.cpp` (16 KB max, excluded from duplicate `entry.metadata`), with unit coverage in `tests/catalog_test.cpp`.
  - Shows a highlighted `*  INSTALL NOTES` tab label when notes exist, a `From Server` badge, UTF-8-safe word wrapping preserving blank lines/paragraphs, `Up / Down` scrolling with scroll indicator, and a friendly empty state when no notes are set.
  - Added `"Install notes"` row to legacy `Screen::Details` when present.

## r50.67

- Add a dedicated **`Screen::PairConsole`** glass modal when linking the PS4 to a Playarr account (`src/ui.hpp`, `src/ui.cpp`, `src/render.cpp`, `src/app.cpp`):
  - Giant centered pairing code display (`86px` bold) with subtle left accent bar and status pill (`Waiting`, `Expired`, `Generating...`).
  - Live expiry countdown progress bar (`Expires in MM:SS`, turning amber under 60s), exact `verification_url` from `/api/v1/device/code`, and numbered 3-step instructions.
  - Smooth animated shimmer loader during code generation and automatic regeneration countdown after expiry (`4s` visual loader).
  - Clean controller actions: **`X` Check / Confirm** (auto-closes modal & syncs once paired), **`Square` New code**, **`O` Back**.

## r50.66

- Show live **`Linked`** status badge (green dot + linked email/account name) on **Settings → Account → Link Console / Account** when the console holds a pairing token (`src/ui.hpp`, `src/ui.cpp`, `src/render.cpp`, `src/app.cpp`).
- Add **`Unlink`** action with confirmation modal (**`Screen::ConfirmUnlink`**, `X Confirm unlink` / `O Cancel`) that clears the local pairing token and account metadata via `CommandType::UnlinkConsole`, while keeping **`Square`** for manual sync when linked.

## r50.65

- Fix pressing **`O`** inside the **Available → Filters & View** right-side drawer opening **Exit Playarr?**: `O` now closes the drawer cleanly first, then returns from sub-views to **Dashboard** Home / sidebar instead of prompting exit on a single tap.
- Require **`L1 + O`** (or **Options → Exit**) to trigger the **Exit Playarr?** confirmation (`Button::ExitCombo` in `src/controller.cpp` and `src/ui.cpp`). Update the bottom hint bar to `Back (L1+O Exit)`.

## r50.64

- Remove all wrap-around `strokeRounded` selection/outline borders across the entire UI (`src/render.cpp` and `src/loader.cpp`) and standardize focus feedback on a crisp, subtle rounded **left accent bar** (`leftAccentBar`) — covering `Settings` tabs/cards/controls, `Available` tiles/chips/filter drawer, `Sidebar`, `Dashboard` banner and genre cards, `GamePage` tabs/rows, `menu()` lists, toast notifications, queue pill, modals, and `Playarr-Loader`.

## r50.63

- Remove the expandable genre list (`[+] / [-]`) under **Available** in the sidebar for cleaner navigation (`Dashboard`, `Installed`, `Available`, `Server favorites`, `Settings`).
- Move **Available** display & filter controls (`Genre`, `View`, `Grouping`, `Sort by`, `Order`, `Not installed only`) out of **Settings → Display** into a compact top chip bar on the **Available** screen and a slide-in right-side filter drawer toggled with **`Options`** (`Square` resets, `More options` opens the global menu).
- Redesign **Settings** as a full-screen 1920×1080 page (no sidebar) with 4 modern horizontal tabs (`Connection`, `Display`, `Storage`, `Account`), rounded setting cards with muted descriptions below each title, visual sliding **ON/OFF** toggle switches, cycle pills (`< Value >`), inline **Games JSON URL** input field (`X` opens the virtual keyboard directly), action pills, and fixed `< / >` controller hint badges.

## r50.62

- Redesign the **Playarr-Loader** startup & update progress screen (`src/loader.cpp`) to match the main Playarr UI: reuses `Canvas` (`src/canvas.cpp`, FreeType `assets/font.ttf`, anti-aliased SDF rounded glass card, ocean-blue bokeh backdrop, bundled `assets/icon.png` in a glowing rounded frame, pill-shaped progress bar, MB transfer progress, and subtle launcher footer).

## r50.61

- Update the **About** screen auto-update description to mention startup toast notifications (`Direct GitHub + SHA-256 + Toast`) — GitHub-only release to test the `r50.60` **Playarr-Loader** progress screen and startup toast live on PS4 11.00 + GoldHEN.

## r50.60

- Add a lightweight native **Playarr-Loader** status & download progress screen (`libSceVideoOut`, 1920×1080 double-buffered, zero external font/asset dependencies) showing live startup update checks and streaming download progress (`httpTransfer`) before launching `Playarr.self`.
- Add a one-shot startup toast notification (`updated.notice`) displayed after leaving the splash screen whenever `Playarr-Loader` installs a new `Playarr.self` from GitHub or Playarr Server.

## r50.59

- GitHub-only test release to verify live direct GitHub `Playarr.self` hot update (`r50.58` → `r50.59`) on PS4 11.00 + GoldHEN: appends `[LIVE]` to the **About** screen auto-update line.

## r50.58

- Fix direct GitHub `Playarr.self` download TLS trust failure (`0x8095F00C` / `verify=0x00000020`) on `release-assets.githubusercontent.com`: load **both** Let's Encrypt compatibility intermediates (`YR1` and `YR2`) from `assets/letsencrypt-gen-y.pem` in `src/http.cpp` instead of only `letsEncryptCert.front()` (`YR1`).
- Read `assets[].digest` (`sha256:...`) inline from GitHub Releases API JSON in `parseGitHubReleaseJson()` (`src/account.cpp`) to avoid an extra HTTPS download for `Playarr.self.sha256` (falling back to `.sha256` asset if missing).
- Update **Settings → Accounts → Check for Playarr update** (`CommandType::CheckUpdate` in `src/app.cpp`) to check **GitHub Releases (`api.github.com`) directly first** (matching `Playarr-Loader`), falling back to Playarr Server (`/api/v1/client/release`) only if GitHub is unreachable.

## r50.57

- Show `Auto-update: Playarr-Loader (Direct GitHub + SHA-256).` on the **About** screen to verify direct GitHub hot self-updates on PS4 11.00 + GoldHEN.

## r50.56

- Fix direct GitHub auto-update failing with `0x80431073` (`SCE_HTTP_ERROR_TOO_LARGE_RESPONSE_HEADER` — GitHub's CSP header is 5.5 KB vs `libSceHttp`'s 5 KB default):
  - Bind `sceHttpSetResponseHeaderMaxSize(r.tmpl, 32768)` (best-effort) in `src/http.cpp`.
  - Switch `Playarr-Loader` (`src/loader.cpp`) to **GitHub-first** via `https://api.github.com/repos/matrixn/PS4-Games-Installer/releases/latest` (~1.2 KB headers), downloading `Playarr.self` + `Playarr.self.sha256` directly with SHA-256 check and downgrade guard; fall back to Playarr Server local mirror if GitHub is unreachable.

## r50.55

- Fix **Playarr-Loader** false `FATAL: no Playarr.self available to launch` on PS4 11.00 after writing `Playarr.self`: replace `stat()` with `open()` + `lseek(SEEK_END)` (avoiding OpenOrbis `struct stat` ABI mismatch).
- Trim whitespace on `pkgver`/`tag` markers and guard against downgrading a newer bundled/installed `Playarr.self` to an older mirrored release on the server (`compareClientTags`).

## r50.54

- Fix **Playarr-Loader** failing on PS4 11.00 with `bundled Playarr.self not found`: read `/app0/Playarr.self` into memory **before** `prepareConsole()` (`libjbc`) alters the sandbox root, then write it atomically to `/data/PS4-Game-Installer/Playarr.self`.
- Add explicit `self_local_ready` and bundled-size logging in `/data/PS4-Game-Installer/loader.log`.

## r50.53

- Introduce **Playarr-Loader** (`src/loader.cpp` + header-only FIPS 180-4 `src/sha256.hpp`), a Store-Loader-style 2-stage bootloader (`eboot.bin`) that hot-updates `/data/PS4-Game-Installer/Playarr.self` without reinstalling the `.pkg`:
  - Checks Playarr Server (`<origin>/api/v1/client/release` → HTTP LAN `Playarr.self`) first, then falls back directly to **GitHub Releases** (`Playarr.self` + `Playarr.self.sha256`).
  - Verifies **SHA-256** before atomic rename; keeps bundled `/app0/Playarr.self` as offline / first-boot fallback (and refreshes on newer `.pkg` install via `assets/self-version.txt`).
  - Seeds branded `config.json` with `PSGI_DEFAULT_SERVER_URL` on first boot, then calls `restoreConsoleCredentials()` and `sceSystemServiceLoadExec("/data/PS4-Game-Installer/Playarr.self", nullptr)`.
- Export `dist/Playarr.self` + `dist/Playarr.self.sha256` in `scripts/package.py` and attach them to GitHub Releases in `.github/workflows/release.yml`.

## r50.52

- Build **both** clean (`PS4Game_installer-r*.pkg`) and branded (`PS4Game_installer-r*_branded.pkg`) packages automatically in `build-local.sh` and `scripts/deploy.py` (with `BRANDED_SERVER_URL` defaulting to `https://playarr.raduta.synology.me`).
- Upload both packages atomically in `scripts/deploy.py` while removing older `PS4Game_installer-*.pkg` releases from FTP.
- Fall back to `release_name(revision)` in `scripts/package.py --branded-url` when `revision.json` omits `version`.

## r50.50

- Fix host `-Werror` compilation errors in `src/account.cpp` (check `read()` return value, guard PS4-only helpers `isoTime`/`fnv1aUpdate` with `#ifndef PSGI_HOST`).
- Fix `startup-test` and `app-test` linking in `Makefile` (add `src/video_player.cpp`) and add `httpPostJson` stub in `tests/app_test.cpp`.
- Add `make test-core` target (16 passing core/native/security C++ tests + HTTP integration tests) and use it in `.github/workflows/release.yml` so GitHub Releases publish **both** clean (`PS4Game_installer-r50.50.pkg`) and branded (`PS4Game_installer-r50.50_branded.pkg`) packages.

## r50.49

- Add **Check for Playarr update** in **Settings → Accounts** (`CommandType::CheckUpdate`): checks `GET /api/v1/client/release` on the configured Playarr server, compares tags (`compareClientTags`), selects clean vs `*_branded.pkg` (`bgft_download_url` / `bgft_branded_download_url`), and queues the update `.pkg` directly via `libSceBgft` (Direct HTTP mode).
- Add dual **clean + branded** build support (`Makefile` `DEFAULT_SERVER_URL`, `scripts/package.py --branded-url <url>`, and `PSGI_DEFAULT_SERVER_URL` first-boot seeding in `src/settings.cpp`).
- Update `.github/workflows/release.yml` to build and publish **both** `PS4Game_installer-r*.pkg` (clean) and `PS4Game_installer-r*_branded.pkg` (hardcoded default URL via `vars.BRANDED_SERVER_URL` or `https://playarr.raduta.synology.me`) on every release tag.

## r50.48

- Add throttled, non-blocking client error reporting (`buildClientErrorJson()` → `POST /api/v1/client/error`) triggered on critical errors logged in `App::log()` (max 1 report per 60s, ignores `POST failed` to prevent loops).

## r50.47

- Add console identity and pairing state (`src/account.hpp`, `src/account.cpp`, stored at `/data/PS4-Game-Installer/account.json`).
- Add `httpPostJson()` helper with optional Bearer token support for both host (`libcurl`) and native PS4 (`libSceHttp`).
- Add **Link Console / Account (`/activate`)** in **Settings → Accounts**: requests a unique `XXXX-XXXX` pairing code from Playarr Server, polls for confirmation, saves the scoped `ps4_dev_...` token, and syncs live installed games plus save metadata from `/user/home/<uid>/savedata/<TITLE_ID>/`.

## r50.46

- Add a persistent top-edge progress bar and top-center status pill showing active download/install progress (prioritizing active `Downloading` jobs with speed and `+N` count) across Dashboard, Library, and GamePage.
- Add a direct `R2` `Trailer` shortcut on GamePage (opens the first video via Playarr's `/watch/<id>` HTML5 player without switching to the `MEDIA` tab; disabled when scrolling the Video Debug Console).
- Add dedicated `R2` button badge rendering in the footer hint helper.
- Skip animated SDF background orbs in `Renderer::draw` on `Screen::GamePage`, where every game-page style paints over the full `1920x1080` framebuffer.

## r50.45

- Remove experimental `libSceAvPlayer` frame decoding path and switch video playback to Playarr's native HTML5 1080p HLS `/watch/<id>` player (`libSceWebBrowserDialog` with clean fallback to `openMediaUrl`). Confirmed working smoothly on PS4 11.00 + GoldHEN.

## r50.37–r50.44

- Experimental `libSceAvPlayer.sprx` integration iterations (Direct Memory allocation, contiguous NV12 decoding, audio draining, event callbacks, read-ahead buffering). Replaced in r50.45 by `/watch/<id>` HTML5 player due to undocumented `sceAvPlayerStart` `0x806A0002` limitation.

## r50.36

- Avoid `getaddrinfo` and stack buffers in `HttpRangeReader`; add step logging to `video-debug.log`.
- Update `scripts/deploy.py` to remove older `PS4Game_installer-*.pkg` releases after FTP deploy and guard cleanup when FTP socket is unavailable.

## r50.34–r50.35

- Keep Dashboard slider auto-advancing continuously and unify SDF rounded boxes/borders across panels, menus, notifications, sidebar, and tiles.
- Pre-open `HttpRangeReader` with virtual local stream path.

## r50.32–r50.33

- Upgrade `Canvas` (`src/canvas.hpp`, `src/canvas.cpp`) to SDF anti-aliased `rounded()`, `strokeRounded()`, bilinear+SDF `imageRounded()`, and anti-aliased background orbs.
- Redesign themes `01 Aurora Cinema` and `02 Horizon Showcase`, fix pill tab borders, add auto-advancing Dashboard slider (6s) with bottom progress bar, and restore `L1`/`R1` for library cycling (`Left`/`Right` for slider).
- Regenerate `assets/theme-preview-0..3.png`.

## r50.28–r50.31

- Add **Debug Mode** setting and scrollable **Video Debug Console** overlay (`L2`/`R2` scroll).
- Move video buffering off the UI thread and switch to direct HTTP streaming proxy (`/video/play/<id>.mp4`).

## r50.23–r50.27

- Rename PS4 app title, window, splash, about, and logs to **Playarr**, and set LiveArea `icon0.png`.
- Launch video playback directly from the `MEDIA` tab without intermediate popup redirection.

## r50.17

- Include the Playarr PNG icon in the PS4 package, so the header can load the asset introduced in r50.15.

## r50.16

- Add release-year and first-recorded-installed date tags to the Installed and Available game views.

## r50.15

- Add an anti-aliased Playarr PNG icon asset and a soft rotating rainbow glow in the application header.
- At this revision, the package manifest did not include the new PNG. The renderer falls back to the existing icon when that asset is unavailable.

## r50.14

- Organize Dashboard selections around game genres, including fallback handling for uncategorized titles.
- Update the Playarr header icon and its rotating rainbow border.

## r50.13

- Add a dedicated Dashboard view at startup with featured titles and genre navigation.
- Separate Dashboard rendering from Installed and Available lists to avoid overlapping content.

## r50.12

- Unify Playarr naming and labels across the client interface.

## r50.11

- Add Playarr branding, an animated header border, a featured-game slider and top-category navigation.

## r50.10

- Add helpers for selecting Dashboard banner games and top categories.

## r50.9 — local build

- Add four adaptive game-page themes, named Cinematic Glassmorphism, Tactical Cyber-HUD, Editorial Minimalist and Adaptive OLED Glow.
- Extract and cache an accent color from game cover art, with a fallback for neutral or unavailable covers and contrast-aware text colors.
- Generate client-rendered screenshots for the theme selector and add a queue shortcut from game pages.
- The local package manifest identifies r50.9 and matches the source fingerprint at commit 6133ecd. That commit retains r50.8 in revision.json, so the manifest records the build version.

## r50.8

- Give the four game-page styles distinct layouts and add a blurred cover or artwork backdrop, package counts, status badges and a prominent installation action.
- Show selected-package version, available-space and minimum-firmware information when available.
- Hide the separate Updates sidebar entry while retaining update and DLC tabs on each game page.
- Move status messages to configurable temporary pop-ups with six screen positions.
- Retain the Vintage2000.org attribution in About.

## r50.7

- Display panoramic artwork, cover art, synopsis, ratings and other available metadata on game pages and in Summary view.
- Add media and extended-information sections, including access to screenshots and videos.
- Use server-provided cover thumbnails when available and preserve artwork fallbacks.

## r50.6

- Open a full-screen game page with Details, Updates and DLC tabs, package selection and installation confirmation.
- Add four selectable page layouts and a preview screen in Settings.
- Require the matching base game to be installed before an update or DLC can be added for installation.

## r50.5

- Move Settings into a dedicated sidebar page with sections and automatic saving.
- Reorganize library actions and keep game-list controller shortcuts separate from Settings controls.

## r50.4

- Add storage diagnostics and queue recovery from the Storage cleanup page.
- Preserve damaged queue data and its temporary file before attempting recovery.
- Update cache-directory inspection for PS4.

## r50.3

- Add Automatic, Direct Network Install and Download then Install. Preserve the selected mode in the queue and track remote transfers through the system task ID.

## r50.2

- Choose storage before confirming installation, with free space, temporary storage and install estimates. Save the preference and retain per-package destinations across restarts.

## r50.1

Use PS4 APP_VER and VERSION 50.01 for r50.1. Keep the existing application identity.

## Local network discovery

- Add Search Local Network above Games JSON URL. Show compatible catalogs as
  they arrive and save the selected URL through the active profile settings.
- Keep manual entry, existing secondary sources and cancellation available.

## Fork packaging

- Add a WSL build script with manifest verification and a GitHub Actions
  workflow for manual validation and revision-tagged PKG releases.
- Preserve LF input bytes across checkouts and exclude local binaries and packages.

## r50 release documentation — 2026-11-15

- Draft temporary, Git-ignored release notes for features and fixes since r40.
  Application sources and the validated r50 package remain unchanged.

## r50 — Server favorites and catalog exclusions — 2026-11-15

- Show a Server favorites sidebar list when the remote catalog marks base games
  with `is_favorite: true`; preserve the selected view across restarts.
- Omit server packages marked `is_excluded: true` from catalog lists and caches.
  Older caches that stored these flags as strings remain readable.
- Full host suite and 19 Python tests passed. Desktop favorites and Updates
  captures were inspected. The PS4 package built and validated, then uploaded
  to the configured FTP target with a matching SHA-256 readback.
- Console behavior still needs testing on PS4 11.00 + GoldHEN.

## r49 — Upstream synchronization — 2026-11-15

- Merge upstream HTTP, certificate, build-tool and installation-documentation updates
  with the local r48 download recovery and diagnostic changes.
- Repair host logging and native/startup certificate fixtures exposed by the merge.
- Full host suite, 19 Python tests, PS4 package build and package validation passed.
  Hardware HTTPS and installation behavior remain untested on PS4 11.00 + GoldHEN.

## Beginner setup video — 2026-10-19

- Add a visible README video preview with companion commands and a downloadable
  notes pack directly underneath; include the reviewed media in the repository.
- Create a 15:48 English Ubuntu setup movie with real Compose/browser recordings,
  desktop settings captures, narration, captions, chapters and companion commands.
- Clearly label existing PS4 photographs and desktop previews; USB/GoldHEN
  installation is explained without claiming a newly filmed console installation.
- Validate full media decoding and chapter/caption timing. App revision stays r48.

## r48 — Readable queue package URLs — 2026-10-19

- Decode percent-escaped package URLs in Package progress and diagnostics, with
  a Package URL label. Downloads and queue records retain their original URL.
- Host tests, package validation and desktop visual review passed; deployed r48.

## r47 — Download recovery and serial installation — 2026-10-19

- Tolerate longer package-server stalls and retry transient download interruptions.
- Keep partial downloads for retry; verify saved bytes before appending so servers
  ignoring Range cannot corrupt a package. Reuse complete downloaded packages.
- Download packages to staging, then install one at a time. Show Waiting to install
  for completed downloads, preserve waiters across restart and retain cancellation.
- Console logs identify ARK's reported failure as a staging timeout. Host/native
  regressions, all 19 Python integrations, package validation and queue visual
  review passed. Deployed r47; full ARK and sequential-installation hardware
  acceptance remain pending.

## r46 — Internet Archive sign-in — 2026-10-19

- Add a masked Archive.org account sign-in/sign-out screen for downloads that
  require an account with access to the file.
- Save login cookies in a separate private console session file and attach them
  only to verified HTTPS Archive.org package requests, including CDN redirects.
- Reuse existing package staging/local installation; keep credentials out of
  catalogs, queue records, backups and diagnostics. Passwords are not saved.
- Full host/native suite and 19 Python integrations passed, with UI captures and
  package validation. Console account login and full installation remain pending.

## r45 — GoDaddy HTTPS chain compatibility — 2026-10-19

- Load GoDaddy's exact published G2 issuing certificate alongside the unchanged
  Mozilla roots, addressing the documented legacy cross-signed-chain limitation.
- Pin the asset, verify its signature/CA constraints and package it with provenance.
  Catalog/package certificate checks remain enabled; no trust bypass is added.
- Firmware 9.00 hardware comparison: r44 fails unknown CA; the same request on r45
  reaches HTTP 401 from the file host. Desktop probes confirm upstream 401/500
  responses. TLS is working for that request; full installation remains unverified.

## r44 — PS4 HTTPS compatibility follow-up — 2026-10-19

- Select the native keepalive connection mode documented to retain custom HTTPS
  trust. Keep the existing CA bundle and certificate checks unchanged.
- Show the failing hostname and redirect count on send errors, without exposing
  signed paths/queries. Describe unknown-CA errors as certificate trust failures.
- Record SSL/verification errors, errno and CA-load metadata through the existing
  app.log error path, preserving the original failure if diagnostics are unavailable.
- Replace the misleading download sentence shown for every installation error.
- r42 failed verified package HTTPS on a user's PS4 9.00; r44 needs a console
  retest and is not yet a hardware-confirmed fix.

## r42 — HTTPS compatibility — 2026-10-19

- Load a pinned Mozilla CA bundle for verified native HTTPS catalogs/packages.
- Follow up to five HTTP(S) redirects while rejecting HTTPS downgrades.
- Stage HTTPS packages through the app before local installation; keep remote
  BGFT installation for resolved HTTP URLs with Range support.
- Retain catalog URL identity and complete staging reuse across redirects/retries.
- Full host suite (including 18 Python tests), native HTTP regressions and PS4
  package validation passed. Hardware acceptance on PS4 11.00 + GoldHEN remains
  pending.

## Release documentation — 2026-10-18

- Prepare concise r40 release highlights in a temporary, Git-ignored notes file.
- User confirms r40 is released and the temporary notes have been removed.


## r40 — 2026-10-18

- Add Show screenshots immediately after Details in game Actions when images are
  supplied. Open the existing gallery directly and return to Actions with O.
- UI/metadata regressions and native package validation passed; console shortcut
  acceptance remains pending on PS4 11.00 + GoldHEN.


## r39 — 2026-10-18

- Reduce the selected title/category scrolling pause from 1.25 to 0.35 seconds.
  Keep the scrolling speed and clipping unchanged.
- The ASan/UBSan pixel regression confirms motion by 0.9 seconds. Renderer
  animation checks and native package validation passed; PS4 timing needs retesting.


## r38 — 2026-10-18

- Show actual screenshot failures and retry instructions instead of an endless
  Loading image message. Record bounded artwork outcomes in app.log by cache key.
- Add a console HTTPS compatibility path limited to public IGDB artwork. Catalogs,
  packages and other artwork origins keep their existing certificate verification.
- Complete host suite (including 15 Python tests), native package validation and
  desktop gallery/error capture review passed. Actual PS4 screenshot display
  remains pending hardware acceptance.


## r37 — 2026-10-18

- Avoid the OpenOrbis allocator shrink path in JSON output after a kernel-log
  investigation of r36 refresh/startup crashes. Add large-JSON allocator regression
  coverage and startup/refresh phase logging; preserve existing saved data.
- Remove local labels from records, editing, searching and every game layout.
  Legacy label keys are ignored while other personal information is retained.
- Give categories the full row; scroll overflowing selected title/category text
  inside its tile. Separate Genres and manually assigned Tags in Details, followed
  by game modes, offline/online player counts and split-screen support.
- Full host suite (including the allocator regression and 15 Python tests) and
  OpenOrbis package validation passed. PS4 startup/refresh and UI acceptance
  remain pending on PS4 11.00 + GoldHEN.

## r36 — 2026-10-18

- Rework Game Details with ordered bold keys, one personal-or-remote description,
  collapsed Details/Tech. details and readable package URLs.
- Read/cache the embedded IGDB tree: publisher, release, plot, genres/themes,
  user ratings, languages, multiplayer and other supplied metadata. Keep local
  descriptions, categories, ratings and tags separate from server updates.
- Add an in-app screenshot gallery with full-size caching and video links through
  the PS4 browser. Save library position before browser handoff.
- Expand Available into remembered genre filters with wraparound and scrollbars.
  Explicit package_type routes updates/DLC to Updates, including mixed feeds and
  queue restart/install-slot handling. Existing game-launch flags are unchanged.
- Full host suite (including 15 Python tests) and OpenOrbis package validation
  passed. New UI/media and mixed-feed installation
  acceptance remains pending on PS4 11.00 + GoldHEN.

## r35 — 2026-10-17

- Show the remote catalog's description directly after Version in Game Details,
  instead of after all other metadata. Keep local notes separate and omit the
  catalog description row when the source supplies no text.
- Model regressions, native package validation and desktop screenshot review
  passed. PS4 display acceptance is pending; native launch/installation is unchanged.

## r34 — 2026-10-17

- Revert r33's skip-launch-check flag after the user reported a console crash on
  game launch. Restore the exact r32 launcher and native test expectations, using
  only the original skip-system-update flag and the normal PS4 close confirmation.
- Keep r32 verification/launch-access fixes, queue actions and the documentation
  reorganization with its screenshot gallery.
- Native launcher/uninstall and App regressions passed; r34 package built and
  validated. User confirmed launching works after the rollback (2026-10-17,
  PS4 11.00 + GoldHEN session).

## Documentation — 2026-10-17

- State explicitly that the app works only on a jailbroken PS4 and recommend the
  companion catalog server for generating/hosting the JSON game library.
- Reduce README from 793 to 114 lines, keeping program description, setup and
  everyday consumer instructions.
- Add EXPERT.md for catalog hosting, configuration, profiles, organization,
  storage, downloads, data recovery and troubleshooting.
- Add DEVELOPMENT.md for Linux/Docker builds, deployment, testing, package
  revisions, PS4 integration and release procedures.
- Include all 11 supplied PS4 captures from Screenshots/ as linked 30%-width
  README thumbnails. Preserve the original image files.
- Validate local links/anchors, JSON examples and gallery markup. Documentation
  only; the successful application revision remains r33.

## r33 — 2026-10-17 (withdrawn)

- Request direct game handoff with the SDK skip-launch-check flag, retaining the
  existing system-update-check bypass. Intended to suppress the PS4 prompt asking
  to close this installer; console acceptance is pending.
- Preserve session/launch-record saving before handoff and error handling if launch
  fails. No queue, download, installer or renderer changes.
- Native launch/uninstall and App session regressions passed; r33 package built
  and validated. Subsequent hardware feedback reports a console crash on launch;
  the prompt bypass is reverted in r34.

## r32 — 2026-10-17

- Fix completed base-game installations timing out when the catalog version differs
  from the actual installed package. Require native completion and a fresh installed
  Title ID match; keep update-version and missing-title checks.
- Recheck verification-timeout failures with saved native completion against fresh
  installed evidence, recovering confirmed installs without another download.
- Allow Installed games to launch when the package task has been released and only
  verification remains. Keep active/tracked task and duplicate-install guards.
- Retain r28 progress labels, r31 cancellation actions and native installer code.
- Feature/UI/App regression suites, native package validation and screenshot review
  passed. Updated consumer documentation; console acceptance of r32 remains pending.

## r31 — 2026-10-17

- Restore r28 queue reporting and verification; preserve historical results instead
  of automatically reclassifying them. Resume temporary r30 unverified records
  through the original verifier. Native download/installation code is unchanged.
- Fix the Triangle queue action: cancel active/waiting/owned tasks, or remove
  inactive history without touching installed games, local records or saved packages.
- Confirm actions against the selected package identity, preserve history on save
  failure, and clear pending cancellation if a concurrent poll releases the task.
- Keep menu wrapping, overflow indicators and Downloads/Collections in Options.
- Host/native-service regressions and all 15 Python integrations passed. Built
  and validated `PS4Game_installer-r31.pkg`; console cancellation acceptance
  remains pending. Screenshot review and consumer documentation are updated.

## r30 — 2026-10-16

- Add scrollbar thumbs and directional overflow arrows to paginated menus,
  including additional sources and scrollable progress/details dialogs.
- Keep Downloads and Collections in Options; remove their sidebar shortcuts.
  Retain Installed, Available and Updates, with migration of old saved positions.
- Preserve native PS4 installation success as Completed despite catalog/version
  or library-scan discrepancies. Repair old verification-timeout records on load;
  distinguish genuinely unverified outcomes from installation failures.
- Show completed/released task tracking clearly and omit transfer percentages
  from completed queue rows. Keep real errors and owned-task cleanup checks.
- User confirmed uninstall works on PS4 11.00 + GoldHEN (2026-10-16).
- Clarification: the reported Failed Data records were historical; fresh r28
  installs are confirmed working. Native installer/download code remains unchanged
  from r28, while r30's queue completion policy still needs console acceptance.
- Host/native regressions, package validation and screenshot review passed.
  New r30 behavior still needs console acceptance; see PROGRESS.md and TODO.md.

## r29 — 2026-10-16

- Wrap Up/Down selection between the first and last entries in all menus,
  including sidebar, options, settings, actions, ratings, categories/tags,
  collections, downloads, USB pickers, source setup, letters and server profiles.
- Wrap Summary game lists and top/bottom tile rows, keeping the column where
  possible across short/grouped rows. Keep the sidebar reachable with Left.
- Handle empty, single-entry and changing lists without invalid selections;
  retain primary-source protection in the additional-source picker.
- Host/native regressions, PS4 package validation and desktop screenshot review
  passed. Console acceptance of wraparound navigation remains pending.

## r28 — 2026-10-16

- Recover local installation blocked by an old failed BGFT task, including the
  reported 0x80990086 / 0x80991404 case. Identify it from the validated PKG Content
  ID/subtype, recheck its identity/error, release it and retry registration once.
- Keep active/unknown tasks and installed titles; preserve the downloaded package
  on refusal and report cleanup errors. Preserve ownership of a newly registered
  task when starting it and cleanup both fail. Host regressions and native package
  validation passed. User confirmed the reported installation failure is resolved
  on PS4 11.00 + GoldHEN after r28 (2026-10-16); other task-state checks remain open.

## Console installation investigation — 2026-10-16

- Confirm from fresh console logs that the complete Back to Bed package is
  already saved locally and reused. Installation is refused with 0x80990086;
  exact Content ID lookup reports existing failed task 268435469 / 0x80991404.
  Record the unresolved native-task conflict and manual recovery check without
  deleting console tasks or rebuilding the application.

## r27 — 2026-10-16

- Add L2/R2 page jumps in both layouts, native/SDL trigger bindings and desktop
  Page Up/Page Down keys. Add a letter picker from Options or Square on the sidebar,
  with counts from the current filtered view and preserved sort/group settings.
- Add a search menu with 12 recent terms, deduplication, immediate reuse, clear
  current search and confirmed history clearing. Persist history in session.json
  independently of personal records and report session-write failures.
- Add 16 named server profiles storing complete source sets, with save-copy,
  rename, confirmed delete and explicit Settings Save/discard. Keep existing
  settings compatible, preserve active-profile URL edits and show the active name.
- Keep separate caches per source set, migrate the legacy cache for an existing
  setup, and reject old in-flight catalog results after switching sources. Preserve
  queued tasks and local Title ID records while clearing stale remote enrichment.
- Host/native validation and screenshots are tracked in PROGRESS.md. New controller
  bindings/profile behavior still need console acceptance.

## r25 — 2026-10-16

- Add sidebar Downloads, Collections and Updates with contextual back navigation
  and saved Updates/sidebar state. Show newer patches for installed Title IDs and
  installed-to-available versions in both layouts.
- Add rating, last launch here and first recorded install sorting alongside name
  and size, with ascending/descending order, unknown values last and migration of
  existing size-sort preferences. Paginate expanded Settings.
- Check update/DLC base-game requirements before enqueue, on Retry and against a
  fresh console scan immediately before network/registration work. Persist queued
  base dependencies, wait for verified installation and explain failed dependencies.
  Support optional catalog `required_base_version`; firmware remains advisory.
- Add confirmed staging/artwork cleanup and measured cache/staging/protected usage.
  Preserve active jobs, unknown legacy packages and ambiguous ownership via durable
  staging leases. Retain task IDs and the Failed state when a failed start cannot
  unregister its task; allow explicit cancellation without losing file ownership.
- Add USB diagnostic reports containing allowlisted counts, stages, Title IDs and
  selected error codes. Exclude raw logs, URLs, credentials and personal records;
  recheck the drive, use unique files and verify the written report.
- Package checksum verification was excluded as requested. New console flows still
  require hardware acceptance; host/native validation is recorded in PROGRESS.md.

## r24 — 2026-10-16

- Distinguish PS4-managed background downloads from direct staging and local
  installation copies. Show Downloading while background bytes are arriving,
  Installing after transfer, then verification; persist transfer mode and phase.
- Keep completed/verified stages stable while awaiting system task release.
  Preserve existing queue files whose transfer mode is unknown.

## r23 — 2026-10-16

- Add a persistent 200-item download queue with waiting, checking, downloading,
  registration, installation, verification, completion, failure and cancellation
  stages. Show transfer bytes/rate/estimated time, diagnostics, retry, confirmed
  cancellation of owned tasks and finished-history cleanup.
- Verify base-title/update presence through fresh installed scans. Report an
  unconfirmed installation after two minutes instead of treating transfer 100%
  or a vanished task as success. Keep DLC/system completion distinct from tiles.
- Add bulk category assignment and add/remove/clear tags with Title ID selection,
  all-or-nothing writes, cancel and failed-save retry.
- Add 64 named saved collections combining search, category/tag, star ranges,
  launch history and installation rules. Read old profiles and write schema 3.
- Add USB profile export/readback and confirmed validated restore, retaining a
  pre-restore recovery copy. Include personal records and saved collections.
- Add related base/update/DLC views, Title ID grouping and numeric version
  comparison. Base-game presence no longer marks its DLC installed.
- Add a source setup helper with staged URLs, catalog validation, counts, missing
  ID warnings, HTML/HTTP/format diagnostics and explicit use/save.
- Native compilation and host validation do not establish PS4 hardware acceptance
  for the new queue, installation verification, task cancellation or USB flows.

## r22 — 2026-10-16

- Add Triangle > Assign category and Assign tags in both libraries. Reuse an
  existing name or enter a new one directly, without the full local-info editor.
- X saves a category; X toggles tags and Square saves them together. O cancels.
  Failed saves retain the picker and draft for retry, with a visible error.
- Focus the current assignment on entry and newly entered names after typing.
  Paginate game actions so every action, including Uninstall, remains reachable.

## r21 — 2026-10-16

- Add local category, label, description and up to 16 tags per Title ID through
  Triangle > Edit local info in Installed and Available, with explicit Save and
  discard handling. Failed saves keep the draft for retry.
- Always show category/label on tiles and summary rows; show the selected game's
  local description preview and include the full local info in Details/search.
- Browse/filter by local category or tag from Options. Create, rename and delete
  local names, including names not assigned to a game yet. Renames update game
  assignments; deletion keeps games, ratings, notes and history.
- Add local-category and multi-tag grouping, unique-game counts and persisted
  filters/selection within tag groups. Keep catalog package types independent.
- Read existing player records and write schema 2 atomically. Older app versions
  preserve this file rather than stripping fields they do not understand.

## r20 — 2026-10-16

- Correct local installation paths for BGFT's system namespace: translate this
  app's `/data/...` staging paths to `/user/data/...`.
- Validate the downloaded PKG header, Content ID, Title ID and actual 64-bit file
  size before registration; submit the real package identity and length.
- Reuse complete staged downloads using descriptor seeking instead of the SDK's
  incompatible stat size field. Retrying a registration does not download again.
- Distinguish package-download progress from PS4 installation. Show registration
  and task errors in a persistent dialog with Retry and Close.
- Diagnose duplicate-content errors by looking up the matching BGFT task, retaining
  the error code and package. Never cancel unrelated tasks or remove installed games.
- Console evidence: r19 downloaded Back to Bed completely but BGFT rejected
  registration with `0x80990086`; no installation occurred. New registration behavior
  still requires a hardware retest.

## r19 — 2026-10-16

- Save library, search and both selected games before launching; restore by Title
  ID/package URL when reopening, including after catalog reordering.
- Add Installed > Triangle > Uninstall with confirmation; preserve local history.
- Add local 1–5 star ratings and installation/launch records keyed by Title ID in
  `player.json`, independent of remote catalogs. Show stars and Was installed.
- Keep the footer count specific to the active library, including Available's
  installable package count.
- Replace the SDK's non-populating statvfs wrapper with a native capacity query;
  distinguish an unreadable capacity from a full drive.
- Remove large HTTP stack buffers and provide explicit 512 KiB native worker
  stacks. Add download-stage logging. These address a stack-overflow hazard in
  the reported download-crash path; the exact CE-34878-0 dump is not yet available.
- Restore the softer r17 bubbles requested by the user.
- User confirmed r17 launching, controller navigation and complete Installed
  discovery work on PS4 11.00 + GoldHEN. New behavior needs console acceptance.

## r18 — 2026-10-16

- Make dashboard bubbles visibly brighter, with soft rims, highlights and faster
  upward movement. Cache the six bubble sprites instead of recomputing their
  shading every frame.
- Draw bubbles above summary artwork and its dimmer, behind game cards and
  controls, so they remain visible in both dashboard layouts.
- Preserve the Background animation setting, including its Settings preview.
  Add full-renderer checks for visible motion, artwork layering and paused frames,
  plus paired dashboard captures for inspecting movement.

## r17 — 2026-10-16

- Include patched-game (`gp`) app metadata in Installed. The previous filter hid
  GTA V, Minecraft, DOOM, DIRT 5 and other updated titles on the reported console.
- Link the packed LncUtil launcher library to SystemService instead of resolving
  it through default-library dlsym, which failed with `0x80020003`. Validate the
  generated Orbis ELF's library/module imports during packaging.
- Replace the informational storage panel with an Internal / External USB selector
  that changes the PS4 Application Install Location preference. Check the drive,
  reject unknown values, verify writes and restore the previous value on mismatch.
- Check package URLs and signatures before BGFT registration. Servers without
  Range support use bounded-memory direct downloads to internal staging, followed
  by local BGFT installation. Show progress and handle cancellation, short files,
  invalid responses, missing content lengths and insufficient staging space.
- Let BGFT read package sizes from metadata. Retire only failed or fully completed
  owned tasks; keep active tasks and staging files when completion is uncertain.
- User confirmed remote artwork downloads work in r16. The new launch,
  destination selector and installation paths still need console acceptance.

## Console confirmation — 2026-10-16

- User confirmed the application works on real PS4 11.00 + GoldHEN hardware.
- User confirmed source URL entry through the PS4 keyboard and saving settings
  both work on the console.
- User confirmed the reported end-of-app CE-34878-0 crash is fixed. The exact
  installed revision and exit path were not specified. Documentation/tracker
  update only; no package revision increment.

## r16 — 2026-10-16

- Added left analog stick navigation to the PS4 app and desktop preview for games,
  sidebar, menus, settings and details. Previously only the D-pad was read.
- Filter stick drift with separate activation/release thresholds, stabilize
  diagonal movement and repeat held directions after a short delay. D-pad input
  takes priority; action buttons still emit once per press.
- Suppress held controls after closing the keyboard until buttons are released
  and the stick is centered. Handle controller disconnect/reconnect in the preview.
- Added native pad-sample, navigation-state and SDL virtual-controller coverage.

## r15 — 2026-10-16

- Use one explicitly resolved HTTP module for initialization, templates, request
  settings, transfers and cleanup, addressing the recurring pre-request
  `Disable redirects (0x80431001)` report. Removed the linked HTTP stub dependency.
- Keep redirect rejection, certificate verification, timeouts and download limits
  enabled. Errors from request setup still stop the transfer and preserve cache.
- Native tests now provide HTTP functions only through the module resolver, so
  accidentally mixing linked HTTP calls into the adapter fails to link. Added
  missing-module/symbol, null-function and retry coverage.

## r14 — 2026-10-16

- Fixed the reported `Load game launcher: 0x80020002` failure by resolving LncUtil
  exports from `libSceSystemService.sprx`, their actual containing module.
- Check launcher initialization errors, accept its already-initialized result,
  reject a missing foreground user and retain retry after a failed module load.
- Added native-adapter tests for the module lookup, launch parameters, positive
  app IDs, failed calls and retry. A successful PS4 launch still needs retesting.

## r13 — 2026-10-16

- Standardized console storage on `/data/PS4-Game-Installer` for settings, catalog,
  tasks, artwork and logs. This app's existing data is moved there on first launch
  when the destination does not exist.
- Removed the unrelated application importer and inherited branding/repository
  references from application sources, About, README and packaged credits.
- Added data-directory tests for preservation, repeated launches, destination
  precedence, fresh installs and blocked paths.

## r12 — 2026-10-16

- Kept Settings open after saving, with a visible config-file confirmation, inline
  connection results and write errors. Accepting the keyboard is explicitly labeled
  as a draft; failed writes preserve the draft for retry.
- Save commands capture the selected settings when pressed. Acknowledgement follows
  writing and checking the resulting `config.json`; successful saves are logged.
- Corrected native HTTP/SSL bindings to use the initialized imports rather than
  loading extra service modules for redirect/time-out and SSL cleanup functions.
  This addresses the console-reported `Disable redirects (0x80431001)` failure.
- Added real App/UI persistence tests covering restart and failed-save retry, and
  native HTTP adapter tests for initialization, policies, streaming and cleanup.

## r10 — 2026-10-16

- Fixed installed-title icon lookup: read public `/user/appmeta` artwork separately
  from `/system_data/priv/appmeta` title metadata, including both external subtrees.
- Keep a fallback for layouts with icons beside their metadata, skip empty or
  unreadable icon files, and retain titles whose artwork is missing.
- Added an offline discovery-to-image-loading regression for internal and external
  titles, duplicate metadata, missing artwork and co-located icon fallback.

## r9 — 2026-10-16

- Removed the artificial three-second splash minimum. Startup shows the dashboard
  as soon as the initial library scan finishes, and errors appear without a delay.
- Replaced written controller button names with drawn PS4 button symbols and
  keycaps alongside action labels throughout the dashboard and dialogs.
- Corrected package metadata to request X confirm / O cancel for the native PS4
  keyboard, matching application controls. Previously O selected characters and
  X closed the keyboard. The system keyboard is retained.
- Updated keyboard guidance and added a regression that generates and reads real
  SFO metadata to check the common-dialog button assignment.

## r8 — 2026-10-16

- Changed native termination to request exit through the PS4 system service after
  application resources and worker threads have been cleaned up. Both normal exit
  and closing an error screen use this path instead of returning through libc.
- Restore the original process credentials and sandbox directories before the exit
  request, including recovery after a partially failed privilege setup.
- Added native lifecycle regressions for successful shutdown, startup/restore
  failures and an unsuccessful shell exit request. The user subsequently confirmed
  the reported end-of-app CE-34878-0 crash is fixed (2026-10-16).

## r7 — 2026-10-16

- Fixed the reported startup failure opening `/app0/assets/icon.png`: load bundled
  artwork before homebrew privilege setup changes the process filesystem root.
- Retained the bundled font in memory so later glyph loading does not depend on
  sandbox asset paths after privilege setup.
- Kept the splash visible for at least three seconds from its first presented
  frame, including startup failures and early controller input.
- Added real-application startup regressions that hide the asset directory at the
  privilege boundary and check both successful and failed startup timing.

## r6 — 2026-10-15

- Added a Settings installation-storage panel with internal/PS4 Extended Storage
  availability, free space and manual refresh after USB connection changes.
- Added guidance for the PS4's Application Install Location setting. In-app
  destination selection is still pending verification of the native control API;
  the panel does not change the installation destination.
- Added storage mount checks, controller coverage and connected/disconnected USB
  desktop captures.

## r4 — 2026-10-15

- Added `make deploy` to build, verify and upload the current package to the FTP
  target configured in the private `.env` file.
- Added an example target configuration and consumer deployment instructions.
- Excluded private environment files from Docker build contexts as well as Git.
- Added local FTP integration tests for uploads, failed transfers, remote size
  checks, package integrity and configuration parsing without shell evaluation.

## r3 — 2026-10-15

Native PS4 Games Installer redesign (hardware validation pending).

- Replaced the inherited repository with an independent native OpenOrbis project.
- Moved application sources to `src/` and builds to the root Makefile.
- Added new application identity, original SVG icon, and licensed Noto Sans font.
- Added persistent, input-based package revisions and Docker-managed tools.
- Added settings persistence/migration, full catalog details and installed-title matching.
- Added installed metadata discovery, game launching and BGFT progress adapters.
- Added tile and summary views, installed/available libraries, grouping, and controller menus.
- Added graphical source configuration, game details, splash, About and Circle exit confirmation.
- Added animated bubbles, asynchronous cover caching, offline libraries and task tracking.
- Added desktop preview, sample covers, screenshots and controller navigation tests.

- Added transaction tests for failed/concurrent builds and input changes while packaging.
- Added artwork/Unicode/clipping checks under AddressSanitizer and UBSan.
- Added 50,000-entry library navigation coverage and reusable screenshot captures.
- Resolved launcher functions from LncUtil and loaded private installed-title services after privilege setup.
- Bundled dependency notices and added consumer setup, server integration and troubleshooting docs.
- Verified unchanged builds retain their revision; r3 supersedes the intermediate r2 package.
