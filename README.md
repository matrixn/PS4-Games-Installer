# Playarr (PS4 Games Installer)

Browse a remote game catalog, install packages, stream 1080p trailers via your
Playarr server, sync your console's installed games & save metadata, and launch
your installed PS4 games from one dashboard. Choose tiles or a summary list,
view game details, track downloads, and organize your collection with local
ratings, categories, tags and notes.

Works only on a **jailbroken PS4**; tested on **PS4 11.00 + GoldHEN**.

## What's New in Playarr Client

- **Playarr Branding & SDF Anti-Aliased UI**: Playarr icon with rotating rainbow glow border, crisp SDF-rounded panels/buttons/cards, and redesigned `01 Aurora Cinema` and `02 Horizon Showcase` game-page themes.
- **Auto-Advancing Dashboard Slider**: featured titles cycle automatically every 6s with a bottom progress bar (`Left`/`Right` to slide, `L1`/`R1` to cycle library).
- **Persistent Header Queue Progress Bar (`r50.46`)**: slim top-edge bar and central pill displaying active download/install progress and speed across Dashboard, Library, and GamePage.
- **Direct Trailer Playback (`r50.45–r50.46`)**: opens trailers through Playarr's HTML5 1080p HLS `/watch/<id>` player (full hardware decode + audio + Prev/Next trailer links). Press **`R2`** directly from any GamePage to launch the first trailer without switching to the `MEDIA` tab.
- **Console Pairing & Save Metadata Sync (`r50.47`)**: open **Settings → Accounts → Link Console / Account (`/activate`)** to pair your PS4 via an 8-character code on Playarr Server, then sync your live installed games and `/user/home/<uid>/savedata/<TITLE_ID>/` save metadata (`hash`, `size`, `files`, `updated_at`) to **`/consoles`**.
- **Debug Mode & Video Debug Console**: toggle `Debug mode` in Settings to inspect live video playback diagnostics.
- **Multi-Language Support (EN / RO)**: switchable live inside Settings.
- **Cloud Storage Support (TorBox & Feral Hosting)**: install `.pkg` files directly from **TorBox** or **Feral Hosting / Remote HTTP** cloud storage configured in Playarr Server (`Settings → Storage`) via direct `HTTP 302` CDN redirects (0 MB NAS traffic).
- **Per-Game `INSTALL NOTES` Tab (`r50.68`)**: displays custom installation steps, backport notes, and warnings synced live from Playarr Server on every game's `GamePage`.
- **GamePage Performance (`r50.46`)**: skips animated background orbs on `Screen::GamePage` where the game backdrop covers the full `1920x1080` screen.

[Project](https://github.com/matrixn/PS4-Games-Installer) ·
[Releases](https://github.com/matrixn/PS4-Games-Installer/releases)

## Setup video

A beginner guide to setting up the Docker Compose library server on Ubuntu,
installing the app through GoldHEN, and connecting your PS4.

[![Watch the PS4 Games Installer setup tutorial](docs/video/media/setup-preview.jpg)](https://youtu.be/kz_xksno-nM)
**Companion notes:** [Read the setup commands](docs/video/commands.txt) ·

Click the preview to open the full video.

## Screenshots

PS4 captures. Click a picture to open it at full size.

<p>
  <a href="Screenshots/20261017_001035_00608253.jpg"><img src="Screenshots/20261017_001035_00608253.jpg" alt="Available games" width="30%"></a>
  <a href="Screenshots/20261017_001051_00880498.jpg"><img src="Screenshots/20261017_001051_00880498.jpg" alt="Installed games" width="30%"></a>
  <a href="Screenshots/20261017_001111_00700425.jpg"><img src="Screenshots/20261017_001111_00700425.jpg" alt="Options menu" width="30%"></a>
</p>

<p>
  <a href="Screenshots/20261017_001141_00874224.jpg"><img src="Screenshots/20261017_001141_00874224.jpg" alt="Game details" width="30%"></a>
  <a href="Screenshots/20261017_001202_00676251.jpg"><img src="Screenshots/20261017_001202_00676251.jpg" alt="Game actions and ratings" width="30%"></a>
  <a href="Screenshots/20261017_001231_00636497.jpg"><img src="Screenshots/20261017_001231_00636497.jpg" alt="Installation confirmation" width="30%"></a>
</p>

<p>
  <a href="Screenshots/20261017_001249_00743509.jpg"><img src="Screenshots/20261017_001249_00743509.jpg" alt="Base game, updates and DLC" width="30%"></a>
  <a href="Screenshots/20261017_001259_00052288.jpg"><img src="Screenshots/20261017_001259_00052288.jpg" alt="Download progress" width="30%"></a>
  <a href="Screenshots/20261017_001335_00459221.jpg"><img src="Screenshots/20261017_001335_00459221.jpg" alt="Download queue and history" width="30%"></a>
</p>

<p>
  <a href="Screenshots/20261017_001351_00816238.jpg"><img src="Screenshots/20261017_001351_00816238.jpg" alt="Package installation progress" width="30%"></a>
  <a href="Screenshots/20261017_002539_00456334.jpg"><img src="Screenshots/20261017_002539_00456334.jpg" alt="Completed installations and active downloads" width="30%"></a>
</p>

## Install and set up

Works best with [Playarr Server](https://github.com/matrixn/PS4-Games-Server) (fork of [PS4 Games Server](https://github.com/e1z0/PS4-Games-Server)) or [FPKGi-node-server](https://github.com/e1z0/FPKGi-node-server) (legacy),
which generates and hosts the JSON game library. Follow its setup guide, then use
the generated library URL in the steps below.

1. Enable GoldHEN and install `PS4Game_installer-rN.pkg` using your PS4 package installer.
2. Open **PS4 Games Installer**, then **Settings** in the sidebar.
3. Choose **Search Local Network**. Select a server with Up/Down and press X to save
   your settings and load the catalog. Circle cancels. Triangle repeats a finished search.
4. For manual setup, enter the **Games JSON URL** below the search option, then choose
   **Test connection**. Changes are saved automatically.

Discovery checks HTTP /games on ports 3000, 8080, 8081, 8090 and 8091 on the
console's private IPv4 subnet (at most its local /24). Only valid catalogs appear.
For Docker, use the published host port. For example, a mapping of 3000:8099
appears as http://192.168.0.10:3000/games on a NAS at 192.168.0.10.
Use manual setup for HTTPS, other subnets, ports or paths.

Use the HTTP or HTTPS JSON address supplied by your catalog server. The server and its
package/artwork URLs must be reachable from the PS4. Settings also lets you add
other catalog sources, choose a layout, and turn background bubbles on or off.
In Settings > Display, choose one of four game-page styles and the notification position.
Editorial Minimal is the default for new configurations, and existing saved style preferences are kept.
Notifications appear temporarily in the selected corner or at the top or bottom center.
Game page themes use an accent derived from the cover, with a fallback color for neutral or unavailable covers.
The style picker shows captures rendered by the client. Triangle opens the download queue from a game page.
The Updates sidebar page is hidden. Updates and DLC remain available inside each game page.

HTTPS catalogs and packages use bundled trusted root certificates. Up to five
redirects are supported; redirects from HTTPS to HTTP are rejected. HTTPS packages
download to internal storage before installation, so keep the app open and allow
space for the package copy plus installation. Other hosts requiring authentication
still need a directly accessible package URL.

For Internet Archive files that download only after signing in, open **Options >
Settings > Archive.org account**, enter your email and password, then choose
**Sign in**. Return to **Options > Downloads**, select the failed package and retry.
Your account must already have access to that file; signing in does not grant new
permissions or increase the host's download speed.

The password is masked and is not saved. The login session is saved privately on
the console in `/data/PS4-Game-Installer/archive-session.json`, outside the catalog,
settings, queue, backups and diagnostics. Requests send it only over verified
HTTPS to Archive.org and its subdomains. **Sign out** removes that local session;
sign in again if Archive.org expires it. Privileged console software can still
read local files, so do not share this session file.

## Controls

| Button | Action |
| --- | --- |
| D-pad / left stick | Navigate games and menus |
| X | Open the game page, select a package or confirm an action |
| Square | Game details |
| Triangle | Game actions, ratings, categories, tags and Uninstall |
| Options | Search, Downloads, Collections and library actions |
| O | Back or cancel; on the dashboard, open exit confirmation, then O exits |
| L1 / R1 | Switch Installed / Available, or change tabs on a game page |
| R2 | Open first trailer directly on a game page (via Playarr `/watch/<id>`) |
| L2 / R2 | Previous / next page (in library lists) |

Move left from the first game column to reach the sidebar. Menus wrap at both
ends; scrollbars show when more entries are above or below. The PS4 keyboard uses
X to select characters or Done, and O to cancel.

## Browse, install and play

- **Installed and Available:** press **X** to open a full-screen game page.
  Browse Details, Updates, DLC, Media and All Info with **L1/R1**.
- **Available sidebar:** press **Right** to expand genres and **Left** to collapse them.
- **Server favorites:** appears when the server marks games as favorites.
  Excluded games stay out of catalog lists.
- **Updates and DLC:** select a package on its game page. Install the matching base game first.
- **Triangle:** open actions for the selected game, including launch, ratings and local information.
- **Media:** open screenshots or videos supplied by the catalog.

**Square** opens Game Details. Local notes replace the remote description;
Genres and assigned Tags are separate, followed by game modes, player counts
and split-screen support. IGDB ratings fill in missing personal ratings. Use **X**
to expand Details or Tech. details, **Triangle** for screenshots and **Square**
for videos (opened in the PS4 browser), when the catalog provides them.
In the screenshot viewer, use **L1/R1** to browse and **Triangle** to retry a failed image.

Open **Options > Downloads** to check progress. X opens an entry's diagnostics;
X there retries a failed/cancelled item. Triangle offers **Cancel task** for an
active task or **Remove entry** for inactive history, with confirmation.
Removing history keeps the installed game.

Open **Settings > Storage > Installation mode**. Use Left/Right to choose a mode,
Changes save automatically. New jobs and retries use the saved mode.

- **Automatic** (default) checks the PKG header and HTTP byte ranges. Compatible
  HTTP URLs go to the PS4 download service. HTTPS and servers that ignore ranges
  use a temporary internal copy.
- **Direct Network Install** requires HTTP byte ranges and never downloads a
  full package into the app's cache. The PS4 may still need temporary space.
- **Download then Install** always uses internal staging. Keep the app open
  during downloads. Interrupted copies can be reused on retry.

The PS4 must be able to reach the final URL without client credentials. If the
system refuses a direct task, check Notifications before switching to Download
then Install and retrying. No second registration is attempted automatically.
Reopen the app to advance waiting packages.
Reaching 100% downloaded does not mean installation has finished; wait for
**Completed**. Use **PS4 Notifications > Downloads** for system task details.

Before installing, use Left/Right to choose Internal storage or Extended Storage.
X queues the package and remembers the selection. Circle cancels. If USB storage
is missing, Internal storage is preselected. Each queued package keeps its own
destination. Reconnect a disconnected drive before retrying an external job.

The dialog shows free space and estimates installation size from the catalog.
In staged mode the temporary package also needs internal space, even with a USB destination.
The installer checks actual space again after downloading. The PS4 can require
additional space for updates. To change the default separately, open
**Settings > Storage > Installation destination**.
External USB installation requires a connected **PS4 Extended Storage** drive;
an ordinary USB file-storage drive is used for backups instead. Changing the
destination also changes the PS4's default location for new installations.

## Organize your games

Use **Options** to search, switch Tiles/Summary, group, sort and filter the library.
Selected long game names and categories scroll inside their tile when animation is on.
Choose **Triangle > Rate game** for 1–5 stars, **Assign category** for a category,
or **Assign tags** to toggle tags with X and save them with Square.
**Edit local info** edits your category, tags and personal notes. These records stay on your
PS4 and survive catalog refreshes and uninstalling a game.

**Options > Collections** saves reusable views. **Select multiple games** applies
categories/tags to several titles. **USB backup / restore** exports personal
records to a writable FAT/exFAT USB drive; it does not back up game files.
To remove a game, select **Triangle > Uninstall** and confirm.

## Help and manuals

If Available is empty, check the JSON URL, test the connection and refresh the
library. If an install or launch fails, read the displayed error, check storage
and PS4 Downloads, and refresh Installed. **Options > Storage cleanup** frees
released package/cache files; **Export diagnostics to USB** helps investigate errors.

- [Expert manual](EXPERT.md): catalog servers, advanced configuration, profiles,
  backups, storage and troubleshooting.
- [Development manual](DEVELOPMENT.md): Linux/Docker builds, testing and deployment.
- [Changelog](CHANGELOG.md) · [License](LICENSE) · [Credits](THIRD_PARTY.md)
