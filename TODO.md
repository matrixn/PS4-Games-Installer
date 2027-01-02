- [x] Verify **Playarr-Loader** (`sceSystemServiceLoadExec("/data/PS4-Game-Installer/Playarr.self", nullptr)`) boot on PS4 11.00 + GoldHEN (`r50.55` confirmed loading 23 installed games + 190 remote packages).
- [ ] Verify r50.93 **Source filter** (`Available` toolbar + `Filters & View` drawer) and ungrouped per-card source badge with **Playarr Server `v0.2.91`** (`18e2a4d`) **Source filter**, **`🎯 Match IGDB`** manual overwrite modal, and retro/emulator scan fallback on PS4 11.00 + GoldHEN.
- [ ] Verify r50.91 **`Square` (`□`) speed test** on `GamePage`, **hidden empty `INSTALL NOTES` tab**, **synced `group_by_game`** toggle from Playarr Server `v0.2.90` (`da1eb33`), and **aggregated Download Log sessions** (1 row per IP/game/session with `min–max` speed, duration, and `Completed`/`Incomplete` status) on PS4 11.00 + GoldHEN.
- [ ] Verify r50.89 **3-step Setup Wizard** (Welcome + Language + disclaimer, Server URL + Test + Scan LAN + Public Test Server, Link Console), URL normalization / `localhost` warning, **`Run Setup Wizard`**, **`Reset All Settings`**, and **`L2+R2`** boot shortcut on PS4 11.00 + GoldHEN.
- [ ] Verify r50.88 **restored classic ocean bubbles background** (keeping enlarged Draco logo, rounded diamond ring, and all `r50.86`/`r50.87` optimizations) live `[● XX FPS]` on PS4 11.00 + GoldHEN.
- [x] Check r50.87 performance on PS4 11.00 + GoldHEN (user reported noticeably smoother performance, requested restoring pre-redesign background for now).
- [x] Measure r50.86 **Pillow `GaussianBlur` glow sprites + pre-scaled `image()`/`imageRounded()` caches + division-free `blend()`** live FPS on PS4 11.00 + GoldHEN (**`Settings 44 FPS`**, **`Dashboard 37 FPS`**, **`Installed`/`Available 12 FPS`**).
- [x] Measure r50.85 **cached background + integer-blit sprites** real **FPS** readout on PS4 11.00 + GoldHEN (`Dashboard > 30 FPS`, game pages `13 FPS` — fixed in `r50.86`).
- [ ] Fix `tests/artwork_test.cpp:106` pre-existing expectation (`loaded->width == 384` vs `512×512` `assets/icon.png` decoded at `maximum=768` since `r50.79`).
- [ ] Verify r50.85 **softly rounded outer diamond ring** and **TV-readable `[● XX FPS]` pill** on PS4 11.00 + GoldHEN.
- [ ] Verify r50.81 **diamond-shaped 4-color spinning logo ring** on PS4 11.00 + GoldHEN.
- [ ] Verify r50.80 **HD SDF lighting & full-petal Andesite Sun Disc** framerate and **`114×114` logo + 4-color spinning gradient ring** on PS4 11.00 + GoldHEN.
- [ ] Verify r50.79 **clean-cropped enlarged transparent logo** (header, `Settings`, `Splash`, `Playarr-Loader`) and opaque `assets/icon0.png` on PS4 11.00 + GoldHEN.
- [ ] Verify r50.77 **embedded Sarmizegetusa Draco logo**, new `PLYR00001` `.pkg` home-screen `icon0.png`, animated **Geto-Dacian motifs** (wolf-teeth, meanders, spirals, Andesite Sun Disc), mystic aura, and framerate on PS4 11.00 + GoldHEN.
- [ ] Verify r50.76 **screen-adaptive sanctuary background** (`BgLayout`), curved button/card cradles, under-panel pulses, and organic **random flicker** comfort & framerate on PS4 11.00 + GoldHEN.
- [ ] Verify r50.75 **etched steel circuit background**, neon pulses, zero-fog glass cards, and **Gold + Neon Blue** styling (including framerate check on real PS4 hardware) on PS4 11.00 + GoldHEN.
- [ ] Verify r50.73 **new `PLYR00001` Title ID**, official **Sarmizegetusa Draco Hybrid** home-screen icon (`icon0.png`), unified **Dacian Gold & Electric Slate** UI + animated electric pulse background, and `Playarr-Loader` on PS4 11.00 + GoldHEN.
- [ ] Verify r50.71 header (`Linked`/`Not linked`, HDD free/total progress bar, header count pill), `L1/R1` cycling (`Dashboard`→`Installed`→`Available`→`Settings`), redesigned game tiles, hidden media apps (`YouTube`, etc.), and reordered Settings tabs on PS4 11.00 + GoldHEN.
- [ ] Verify r50.69 **TorBox** direct `HTTP 302` CDN download and updated **`About`** text on PS4 11.00 + GoldHEN with Playarr Server `v0.2.82+`.
- [ ] Verify r50.68 **`INSTALL NOTES`** tab on `Screen::GamePage` (displaying live server `install_notes`, scrolling, and `* INSTALL NOTES` badge) on PS4 11.00 + GoldHEN with Playarr Server `v0.2.81+`.
- [ ] Verify r50.67 **`Screen::PairConsole`** large pairing code modal, live expiry countdown bar, auto-refresh on expiry, `Square` new code, and `X` confirm on PS4 11.00 + GoldHEN.
- [ ] Verify r50.66 **Settings → Account** `Linked` status badge, `Square` sync shortcut, and `Unlink` confirmation dialog on PS4 11.00 + GoldHEN.
- [ ] Verify r50.65 **`O` back** inside the `Filters & View` drawer and **`L1 + O`** exit chord on PS4 11.00 + GoldHEN.
- [ ] Verify r50.64 borderless UI + unified subtle **left accent bar** focus styling across all screens on PS4 11.00 + GoldHEN.
- [ ] Verify r50.63 redesigned **Available** filter chips + right-side **`Options` filter drawer** and full-screen **Settings** (tabs, ON/OFF switches, inline URL keyboard edit) on PS4 11.00 + GoldHEN.
- [ ] Verify r50.62 redesigned **Playarr-Loader** `Canvas` + FreeType + `icon.png` startup/update screen on PS4 11.00 + GoldHEN (preloading `/app0/assets/font.ttf` and `/app0/assets/icon.png` before `prepareConsole()`).
- [x] Verify r50.60 **Playarr-Loader** native `libSceVideoOut` progress screen (including clean close before `sceSystemServiceLoadExec`) and one-shot `updated.notice` startup toast on PS4 11.00 + GoldHEN (`r50.60` → `r50.61` live from GitHub).
- [x] Verify r50.58 **direct GitHub** `Playarr.self` hot auto-update (`YR1` + `YR2` TLS trust on `release-assets.githubusercontent.com`, inline API `digest`, and GitHub-first `Check for Playarr update`) on PS4 11.00 + GoldHEN against GitHub-only release `r50.59` (`loader.log`: `github: updated Playarr.self (1888608 bytes, r50.59)`, SHA-256 `2cd96de74e5f...`).

- Update the 9 legacy host UI tests (`metadata-test`, `features-test`, `maintenance-test`, `browsing-test`, `ui-test`, `artwork-test`, `render-animation-test`, `app-test`, `controller-test`) and `tests/startup_test.py` (`sandbox-assets-hidden/icon.png`) to match the redesigned Playarr UI, then restore full `make test` in `.github/workflows/release.yml`.

- Verify r50.49 `Check for Playarr update` BGFT in-place self-update of `PGIN00001` (clean + `*_branded.pkg` default URL seeding) on PS4 11.00 + GoldHEN with Playarr Server v0.2.57+.

- Verify r50.48 client error reporting emails on PS4 11.00 + GoldHEN with Playarr Server v0.2.48+.

- Verify r50.47 console pairing (`/activate`), live installed game sync, and `/user/home/<uid>/savedata/<TITLE_ID>/` metadata detection on PS4 11.00 + GoldHEN with Playarr Server v0.2.42+.

- Verify r50.46 persistent header queue progress bar, `R2` Trailer shortcut, and `GamePage` responsiveness on PS4 11.00 + GoldHEN.

- Verify the four adaptive themes and screenshot selector on PS4 hardware.

- Update remaining legacy host tests that assume the previous Options menu and game navigation.

- Verify notification placement and hidden Updates navigation on PS4 hardware.

- Verify the four game-page layouts and style persistence on PS4 hardware.

- Verify widescreen artwork, details and media playback on PS4 with a live server.

- Verify game page styles, package navigation and installation guards on PS4 hardware.

- Update existing host tests for the redesigned sidebar, settings sections and automatic saving.
- Verify automatic settings saving and controller navigation on PS4 hardware.

- Verify storage diagnostics, queue recovery and cache scanning on PS4 hardware.

# Work tracker

## r50.3

- [x] Route eligible HTTP packages to BGFT without staging a full client copy.
- [ ] Verify on-console transfer, storage usage, cancellation and completion from a NAS.

## r50.2

- [x] Handle missing Extended Storage and show both destinations before queueing.
- [ ] Verify on a PS4 with and without a mounted Extended Storage device.

## r50.1

- [x] Align the displayed and installed release versions.
- [ ] Verify installation over the existing app on a console.

## Local network discovery

- [x] Discover compatible HTTP catalogs and save the selected games endpoint.
- [ ] Verify on PS4 with Ethernet and Wi-Fi, including cancellation and restart.

## Fork builds

- [x] Package r50 locally and verify its integrity.
- [ ] Run the manual GitHub workflow after pushing the fork changes.
- [ ] Test installation and launch on PS4 hardware.

## r50 release notes draft

- [x] Draft release notes covering features, improvements and fixes since r40.
- [x] Keep `temp_release.md` outside Git and verify r50 package inputs remain unchanged.

## r50 server favorites and catalog exclusions

- [x] Read `is_favorite` from server catalog entries and show a Server favorites sidebar list when populated.
- [x] Omit `is_excluded: true` server entries, including from offline catalog cache loading.
- [x] Run host tests, inspect desktop captures, build and validate the r50 PS4 package.
- [x] Upload r50 to the PS4 FTP target and verify its readback hash.
- [ ] Test favorites, exclusions and refresh behavior on PS4 11.00 + GoldHEN.

## r49 upstream synchronization

- [x] Merge upstream main over the local r48 work using the forwarded SSH agent.
- [x] Preserve the local package retry policy while integrating upstream TLS diagnostics and certificate loading.
- [x] Pass the full host suite and validate the r49 PS4 package.
- [ ] Test r49 HTTPS discovery and package installation on PS4 11.00 + GoldHEN.

## Beginner setup video

- [x] Verify project setup instructions and current public release.
- [x] Record a separate real Compose setup and browser library verification.
- [x] Write beginner narration, source labels and matching consumer commands.
- [x] Finish narration/rendering, inspect captions/screens and validate the movie.
- [x] Export the video, chapters, captions, commands and capture credits.
- [x] Add a README video preview with companion notes immediately underneath.
- [x] Publish and verify the tutorial links on GitHub.
- [ ] Replace illustrated GoldHEN/USB steps with newly filmed PS4 footage if a
  capture/control connection becomes available.

## Readable package URL in queue diagnostics

- [x] Reuse the display decoder while preserving the original encoded URL.
- [x] Finish host tests and desktop capture review for the validated r48 package.
- [x] Deploy r48 through the configured private FTP target.
- [ ] Confirm the readable package path in the PS4 diagnostics dialog.

## Large downloads and one installation at a time

- [x] Retrieve real PS4 failure records and inspect ARK's server/header behavior.
- [x] Keep/recheck partial packages and retry transient transfer interruptions.
- [x] Separate downloads from a persistent, serial PS4 installation queue.
- [x] Complete host/native regressions, package validation and queue visual review.
- [x] Deploy the successful package using the private .env target.
- [ ] Confirm ARK completes and multiple downloaded games install sequentially on PS4.

## Internet Archive authenticated downloads

- [x] Confirm the same file downloads when the user signs into Archive.org.
- [x] Reuse the verified HTTP/staging path with a private, host-scoped session.
- [x] Add masked account sign-in/sign-out without changing the public catalog.
- [x] Validate authentication, redirects, storage, UI and r46 package build.
- [ ] Verify account sign-in and complete installation on the user's PS4 9.00.

## GoDaddy G2 chain compatibility

- [x] Retrieve r44 logs showing the initial host/unknown CA with successful CA loading.
- [x] Load only the pinned CA-published G2 intermediate alongside existing roots.
- [x] Validate certificate pins/signature, native prewarming and r45 packaging.
- [x] Confirm package HTTPS on firmware 9.00: r45 reaches HTTP responses; file hosts return 401/500.

## PS4 9.00 HTTPS follow-up

- [x] Record the r42 console failure and distinguish artwork from package TLS.
- [x] Preserve custom trust through the documented keepalive connection mode.
- [x] Correct the misleading failure dialog and add host/redirect/TLS diagnostics.
- [x] Validate focused native/host regressions, error-screen capture and r44 package.
- [x] Retest on firmware 9.00: r44 still failed trust; the r45 compatibility anchor passes TLS.

## HTTPS compatibility

- [x] Reproduce redirect and trust failures with local package fixtures.
- [x] Package pinned CA roots and load them before native HTTPS requests.
- [x] Follow bounded redirects and keep TLS verification enabled for packages/catalogs.
- [x] Reuse staging/local installation for HTTPS; retain direct HTTP BGFT handling.
- [x] Complete host/native regressions and compile/validate the r42 PS4 package.
- [ ] Verify HTTPS catalogs and redirected HTTPS installation on PS4 11.00 + GoldHEN.

## r40 release preparation

- [x] Write concise temporary realease_notes.md for the GitHub release page.
- [x] Ignore the notes in Git and retain the existing r40 package/revision.
- [x] User published r40 and removed the temporary release notes; verify absence.


## Current implementation: screenshot shortcut in game Actions

- [x] Add Show screenshots after Details when the game has supplied images.
- [x] Open the existing gallery at the first image and return to Actions with O.
- [x] Run UI/metadata regressions, build/validate and inspect action-menu captures.
- [x] Commit the successful revision and updated documentation locally.
- [ ] Confirm the direct shortcut and return behavior on PS4 11.00 + GoldHEN.


## Current implementation: quicker selected-title scrolling

- [x] Shorten the marquee pause to 0.35 seconds for selected titles/categories.
- [x] Verify motion before one second, build/validate and inspect captures.
- [x] Commit the successful revision and progress locally.
- [ ] Confirm the shorter perceived delay on PS4 11.00 + GoldHEN.


## Current implementation: screenshot download recovery

- [x] Inspect PS4 r37 logs, catalog URLs and screenshot disk-cache evidence.
- [x] Add visible failures/retry and bounded artwork diagnostics.
- [x] Separate the IGDB artwork HTTPS compatibility path from catalogs/packages.
- [x] Run relevant regressions, native build/validation and visual review.
- [x] Commit the successful revision and updated manuals locally.
- [ ] Retest IGDB screenshot display/reload/navigation on PS4 11.00 + GoldHEN.


## Current implementation: label removal and refresh/startup recovery

- [x] Pull the PS4 app/system logs and cached state without modifying console data.
- [x] Reproduce or narrow the refresh/startup failure and add recovery/regressions.
- [x] Remove local label editing/storage/rendering while accepting older records.
- [x] Use the full category row and scroll overflowing game/category text in tiles.
- [x] Separate Genres and assigned Tags; show modes, players and split screen.
- [x] Complete host/native checks, screenshot review, docs and a local revision commit.
- [ ] Retest startup, cached/remote refresh, tile text and revised Details on PS4.


## Current implementation: rich game details and genre browsing

- [x] Inspect actual embedded IGDB schema and package_type fields.
- [x] Implement ordered bold-key details, local overrides and collapsed sections.
- [x] Add media screens, IGDB category/theme/rating fallbacks and genre sidebar.
- [x] Route explicit update/DLC packages to Updates and persist queue types.
- [x] Finish host regressions, native browser ABI checks and package validation.
- [x] Generate/inspect screenshots and document the resulting controls/schema.
- [x] Commit the successful revision locally.
- [ ] Verify rich details, gallery, browser video handoff, genre persistence and
  mixed-feed update/DLC installation on PS4 11.00 + GoldHEN.


## Current implementation: r35 catalog description placement

- [x] Show the catalog description immediately after Version in Game Details.
- [x] Preserve local descriptions, existing wrapping and scroll navigation.
- [x] Run relevant host checks, build/validate the package and inspect screenshots.
- [x] Update expert documentation and commit the successful revision.
- [ ] Verify a refreshed catalog description appears in Details on PS4 for remote
  and matching installed titles, with scrolling for long text.

## Documentation: consumer guide and reference manuals

- [x] State the jailbroken-PS4 requirement and link the recommended JSON catalog server.
- [x] Shorten README to program description, setup and everyday consumer usage.
- [x] Move detailed configuration/recovery guidance to EXPERT.md.
- [x] Move build/deploy/testing/release guidance to DEVELOPMENT.md.
- [x] Show all supplied Screenshots/ captures as linked 30%-width thumbnails.
- [x] Validate links, gallery markup, JSON examples and unchanged package inputs.
- [x] Update progress/changelog and commit documentation without a package revision.

## Current implementation: r34 launch regression rollback

- [x] Record the reported r33 console crash when launching a game.
- [x] Restore the exact r32 native launch adapter and regression-test expectations.
- [x] Keep r32 verification fixes and the revised consumer/expert/development manuals.
- [x] Run launcher/uninstall/session regressions and build/validate r34.
- [x] Commit the successful revision and updated progress/changelog.
- [x] Game launching works after the r34 rollback; reported console launch crash
  resolved in the user's test (2026-10-17, PS4 11.00 + GoldHEN session).
- [x] Verify reopening r34 restores the saved selection after the game handoff.

## Current implementation: r32 verification and launch recovery

- [x] Inspect current queue/log evidence and external installed SFO through read-only FTP.
- [x] Confirm completed base packages with fresh installed Title ID despite catalog version differences.
- [x] Reconcile proven verification-timeout failures without downloading again.
- [x] Allow Installed launch while a released task only awaits verification.
- [x] Complete relevant host regressions, native build/validation and visual review.
- [x] Update documentation and commit the successful revision.
- [x] Retest r32 on PS4: Bonfire Peaks resolves to Completed/Installed on startup
  or refresh and X launches it; fresh installs and task cancellation still work.
- [ ] Retest an update whose installed version is below the expected update version;
  it must not be confirmed just because its base title exists.

## Current implementation: r28 reporting and queue actions

- [x] Restore r28 completion verification, progress labels and saved-history behavior.
- [x] Keep r29 wrapping, r30 menu scrollbars and Options-only Downloads/Collections.
- [x] Make Triangle cancel active/waiting/owned tasks or remove inactive history.
- [x] Confirm a stable package identity and retain records when saving fails.
- [x] Clear pending cancellation when a concurrent poll releases its task.
- [x] Complete host regressions, native build/validation, screenshot review and docs.
- [x] Commit the completed r31 change.
- [x] Retest r31 on PS4: cancel a waiting item, direct transfer and native task;
  confirm cancellation failure keeps ownership, retry works, and O keeps the task.
- [x] Retest r31: remove a historical Failed/Completed/Cancelled entry, restart,
  and confirm installed games/local records/saved packages remain intact.
- [x] Retest retained menu overflow, wrap boundaries and sidebar migration.
  Fresh r28 installs are already confirmed; no automatic history repair is included.

## Current implementation: wraparound navigation

- [x] Share Up/Down wrapping across all selectable menus and the sidebar.
- [x] Wrap Summary lists and tile rows while preserving sidebar access.
- [x] Cover menu boundaries, shrinking/empty lists, ragged grids and native stick input.
- [x] Complete host tests, native package validation, screenshots and local commit.
- [x] Retest r29 on PS4: Up at first / Down at last in menus, paginated pickers,
  source/profile lists, sidebar and both game layouts, including held-stick repeat.

## Current implementation: failed native-task recovery

- [x] Compare upstream native installer flow and duplicate-conflict handling.
- [x] Recheck and release only failed exact-content tasks identified by a local PKG.
- [x] Retry local registration once while preserving staging and new task ownership.
- [x] Complete host regressions, native build/package validation and local commit.
- [x] Reported installation failure resolved after r28 (user confirmation on
  PS4 11.00 + GoldHEN, 2026-10-16).
- [x] Separately verify r28's active-task preservation, resumed/changed task
  handling and cleanup-error recovery on hardware; inspect post-fix task logs.

## Current implementation: faster browsing and server profiles

- [x] L2/R2 page jumps and a letter picker for the current filtered view.
- [x] Remembered searches with controller selection and confirmed history clearing.
- [x] Named profiles for complete catalog source sets, with create/rename/delete and explicit Save.
- [x] Separate offline caches and rejection of results from previously selected sources.
- [x] Host tests, native package validation, screenshots, consumer docs and local commit for r27.

## Current implementation: navigation and maintenance

- [x] Sidebar Downloads, Collections and Updates shortcuts with correct back navigation.
- [x] Rating, last-launch, first-recorded-install, name and size sorting with both directions.
- [x] Updates view showing newer catalog versions for installed titles.
- [x] Base-game/version dependency checks at enqueue and immediately before installation.
- [x] Storage usage and confirmed cleanup of safely released staging/artwork files.
- [x] USB diagnostic export with credentials, URLs/tokens and personal notes excluded.
- [x] Host tests, PS4 package validation, screenshots, docs and local commit for r25.

## Current implementation: library and installer improvements

- [x] Persistent queue with distinct transfer, registration, installation and verification stages.
- [x] Bulk category/tag changes by Title ID with atomic save and cancellation.
- [x] USB backup/restore of personal records, including a pre-restore recovery copy.
- [x] Named saved collections with rating, launch-history and installation filters.
- [x] Base game/update/DLC grouping and installed/available version comparison.
- [x] Source setup helper with validation, counts and actionable connection/format errors.
- [x] Regression tests, PS4 package validation, screenshots and consumer docs for r23.
- [x] Refine/persist background-transfer phases, run full tests, validate r24 and refresh screenshots.

- [x] Remove Unity files and initialize independent repository.
- [x] Root Makefile, application identity, assets, and revision packaging.
- [x] Library metadata, installed discovery, settings persistence, and offline cache.
- [x] Tile/list dashboard, dialogs, controller navigation, splash, and About.
- [x] Artwork loading, background animation, desktop preview, and screenshots.
- [x] Restore the user's preferred r17 bubble style; retain animation toggle and motion checks.
- [x] Console URL keyboard, game launching, and installation monitoring.
- [x] Host tests, PS4 package build/validation, and consumer documentation.
- [x] Private `.env` FTP target configuration and `make deploy` with local FTP tests.
- [x] Settings installation-storage availability/free-space panel and manual refresh.
- [x] Fix startup asset loading across privilege setup; show the splash only while loading.
- [x] Route native shutdown through the PS4 shell after cleanup and credential restoration.
- [x] Draw PS4 controller button symbols next to action labels.
- [x] Request X confirm / O cancel for native dialogs in package metadata.
- [x] Resolve installed icons independently from title metadata, including Extended Storage.
- [x] Visible config-save confirmation/errors, draft snapshots and restart persistence tests.
- [x] Bind native HTTP policies to the same imported service initialized for downloads.
- [x] Canonical `/data/PS4-Game-Installer` storage and removal of inherited branding/imports.
- [x] Import the packed LncUtil launcher library from SystemService; validate the generated import table.
- [x] Resolve the entire HTTP client through one handle, including init and cleanup.
- [x] Left-stick/D-pad navigation with deadzone, repeat, dialog suppression and SDL hotplug tests.
- [x] Include patched (`gp`) game metadata in Installed discovery.
- [x] Add Internal / External USB selection using the PS4 Application Install
  Location preference, with connected-drive and registry readback checks.
- [x] Probe PKG URLs and stream a direct-download fallback for servers without
  range support; retain staging until BGFT releases the package.
- [x] Clean up failed/completed owned BGFT tasks before retrying; preserve active tasks.
- [x] Save both library selections before game launch and restore by title/URL after restart.
- [x] Add confirmed Installed > Uninstall through the native application service.
- [x] Store local Title ID ratings, installation history and launch request statistics separately from catalogs.
- [x] Show star ratings, Installed / Was installed badges and library-specific footer counts.
- [x] Replace the SDK's empty statvfs output with a native filesystem-capacity query.
- [x] Move HTTP transfer buffers to the heap and give native background workers explicit 512 KiB stacks.
- [x] Correct BGFT's system-visible staging path and submit validated PKG identity/size.
- [x] Reuse complete packages despite the SDK stat size mismatch.
- [x] Keep registration/task errors visible; distinguish downloading from installing.
- [x] Add local Title ID categories, labels, descriptions and tags, with drafts and explicit save results.
- [x] Create/rename/delete local categories/tags and browse/filter/group by them.
- [x] Show category/label on both layouts and selected local description previews.
- [x] Direct category/tag assignment from game actions, with existing-name pickers and new-name entry.
- [x] Remote artwork downloads work (user report for r16, 2026-10-16).
- [x] Application confirmed working on real PS4 11.00 + GoldHEN (user report, 2026-10-16).
- [ ] Complete the individual console acceptance checks below.

## Console acceptance checks

- [x] Retest r24: a PS4-managed remote transfer changes Downloading → Installing → Verifying → Completed; staged local copying stays Installing.
- [x] Retest r23: enqueue several packages, monitor stages, retry failures and restore queue state after closing/reopening.
- [ ] Retest r23: cancel a waiting transfer, a direct transfer and an owned BGFT task; cancellation failure keeps ownership/staging.
- [x] Retest r23: a completed transfer without the title/version stays unconfirmed; actual installation is confirmed by a fresh scan.
- [ ] Retest r23: export to ordinary USB, disconnect/reconnect, restore a valid backup and inspect the pre-restore recovery copy.
- [ ] Retest r23: bulk category/add/remove/clear tags in both libraries, including cancellation and failed-save retry.
- [ ] Retest r23: create/edit/delete saved rules, restart and verify rating, launch and installed-status filters.
- [ ] Retest r23: base/update/DLC grouping, version comparison, package details and O back navigation.
- [ ] Retest r23: source helper with a valid/empty catalog, HTML/404/unreachable source and PS4 IME; use/save only the tested URL.
- [x] Retest r22: Triangle > Assign category with X; Assign tags with X toggles / Square save, in both libraries.
- [ ] Retest r22: create names through IME, cancel with O, retry a failed write and scroll all game actions.
- [x] Retest r21: use PS4 IME for category, label, tags and description from both libraries.
- [x] Retest r21: save, refresh/restart and uninstall; personal metadata stays by Title ID.
- [x] Retest r21: browse/filter/group local categories and tags, including names with no assigned games.
- [x] Retest r21: rename/delete a category/tag; assignments update, notes/ratings/history remain.
- [ ] Retest r21: cancel an edit and retry a failed save without losing the draft.
- [x] Initial console launch reaches the splash and readable startup-error screen
  (user report, 2026-10-16; failed opening the icon in the previous build).
- [x] PS4 keyboard opens and correctly accepts source URL input (user confirmation,
  2026-10-16, PS4 11.00 + GoldHEN).
- [x] Saving the source URL/settings works on the console (user confirmation, 2026-10-16).
- [x] Console shows Installed game tiles and names (user report, 2026-10-16;
  icons were missing in the previous package).
- [x] Read-only FTP check confirmed a saved games URL before the data-directory
  correction (2026-10-16).
- [x] Retest r13: data moves to `/data/PS4-Game-Installer`, settings and caches are
  preserved, and About displays only the current application's identity.
- [x] Verify the saved source/settings survive app restart and library refresh,
  and the config-file confirmation is displayed.
- [x] r16 FTP log shows 44 packages loaded/refreshed and a successful connection
  test; user confirms remote artwork downloads work (2026-10-16).
- [x] Retest r27: L2/R2 pages both layouts without unintended repeats; Square on
  sidebar opens the letter picker, including filtered/grouped and empty views.
- [x] Retest r27: PS4 search keyboard cancellation, recent reuse, history clearing
  and restart persistence; O returns from the new dialogs correctly.
- [ ] Retest r27: create/rename/delete/switch profiles, explicit Save/discard,
  offline cache isolation and switching while a catalog request/transfer runs.
- [x] Retest r30: Downloads/Collections open from Options and O returns there;
  the three library sidebar entries wrap correctly. Retest Updates and selected
  game after launch/reopen; filters and both sort directions work.
- [ ] Retest r25: missing-base update/DLC is blocked; queued base completes and
  verifies before dependents; cancelling/failing the base explains dependent failure.
- [ ] Retest r25: staging/artwork sizes match the console; cleanup confirmation
  preserves active and unknown files, removes released/partial files, and refreshes usage.
- [ ] Retest r25: USB diagnostic export/readback, disconnect/read-only recovery,
  and absence of private URLs/credentials; report opens on a desktop.
- [x] Retest r10: Installed tiles, summary backgrounds and details show local icons
  for internal/external titles, including offline startup without a server.
- [x] Retest r9: loading ends without a forced splash delay.
- [x] Reported end-of-app CE-34878-0 resolved (user confirmation, 2026-10-16).
- [x] Separately verify closing startup/runtime error screens returns to the PS4
  shell without an error report; this path was not specified in the confirmation.
- [x] Splash, bubbles, controller repeat and both layouts render smoothly on the PS4.
- [x] Retest r19: restored r17 bubbles flow upward in Tiles and Summary;
  Settings > Background animation pauses/resumes them without affecting artwork.
- [x] Manipulator navigation works perfectly (user confirmation for r17, 2026-10-16).
- [x] Circle closes each window and Circle twice exits; Options opens its menu.
- [x] O cancels PS4 keyboard URL edits without changing the saved source.
- [x] Companion source loads real metadata (44 packages in r16 log) and remote
  artwork (user confirmation, 2026-10-16).
- [x] Internal and connected external titles appear with correct local metadata/sizes.
- [x] X launches games correctly in r17 (user confirmation, 2026-10-16).
- [x] r17 lists all installed games (user confirmation, 2026-10-16).
- [x] Retest r19: reopen after launching a game; same library/title/search restored.
- [x] Retest r19: rate 1–5 stars, refresh/restart and confirm ratings remain by Title ID.
- [x] Uninstall removes games successfully (user confirmation and FTP log, 2026-10-16).
- [x] Separately verify Uninstall cancellation, Was installed, ratings and history
  after restart; those outcomes were not specified in the confirmation.
- [x] Retest r19: Available footer shows the installable package count when switching libraries.
- [x] Package installation works after r28 (user confirmation, 2026-10-16).
- [ ] A submitted installation task survives closing the application.
- [x] r19 direct download reaches completion on hardware without the reported crash
  in the observed Back to Bed attempts (user report and FTP log, 2026-10-16).
- [x] Resolve the reported local-registration refusal 0x80990086 with failed
  task 268435469 / 0x80991404; user confirms installation works after r28
  (2026-10-16). No post-fix task log was collected for internal-state verification.
- [x] Retest r20: Retry reuses the complete staged file, and a persistent dialog
  shows an actual registration error if the system still refuses the request.
- [ ] Storage panel detects a PS4 Extended Storage drive and updates after disconnect.
- [x] Install to each PS4 system destination and verify the resulting game location.
- [x] Retest r17: X in Installation destination changes the selected PS4 default;
  disconnect Extended Storage and verify the unavailable drive cannot be selected.
- [x] Continue large-package/repeated-transfer stability checks after r19's stack repair;
  no r17 crash dump was available to establish its exact fault.
- [x] Retest r19: internal/external capacities are correct, including disconnect and full/unknown states.
- [x] Clear failed r16 downloads once, then install through the direct fallback,
  observe progress, retry an error, and verify staging cleanup.
- [x] Returning/restarting refreshes installed state and reconciles tracked tasks.
- [x] Offline startup retains Installed and the cached remote library.
- [ ] Missing/corrupt artwork, unavailable storage and connection failures recover.
