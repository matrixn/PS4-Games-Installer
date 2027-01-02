#pragma once
#include "library.hpp"
#include "storage.hpp"
#include "userdata.hpp"
#include "queue.hpp"
#include "backup.hpp"
#include "source.hpp"
#include "maintenance.hpp"
#include <deque>
#include <optional>

namespace psgi {
enum class Button { Up, Down, Left, Right, Cross, Circle, Square, Triangle, Options, L1, R1, L2, R2, ExitCombo, TouchPad };
// Selectable lists wrap at both ends; first supports lists with reserved rows.
void moveMenuSelection(Button button, size_t& selection, size_t count, size_t first = 0);
enum class Screen { Splash, Dashboard, Options, Settings, GameStyle, GamePage, Sources, Storage, Details, Actions, Rating, LocalInfo, PickCategory, PickTags, DiscardLocal, Collections, ConfirmDeleteCollection, About, ConfirmExit, ConfirmInstall, InstallError, ConfirmUninstall, Discard, Keyboard,
    BulkMenu, ConfirmBulkClear, SavedCollections, EditSaved, ConfirmDeleteSaved, Queue, QueueDetails, ConfirmCancelQueue, Backups, BackupFiles, ConfirmRestore, SourceSetup, Packages, Cleanup, ConfirmCleanup, Diagnostics, Search, ConfirmClearSearches, JumpLetter, ServerProfiles, ConfirmDeleteProfile, Screenshots, Videos, ArchiveAccount, Discovery, ConfirmUnlink, PairConsole, Wizard, ConfirmResetSettings };
enum class CommandType { Refresh, Save, Test, Storage, SetStorage, ClearArtwork, RefreshArtwork, Install, Uninstall, Rate, SaveLocalInfo, CreateCollection, RenameCollection, DeleteCollection, Launch, Keyboard, Quit,
    BulkAssign, SaveSavedCollection, DeleteSavedCollection, ScanBackups, ExportBackup, RestoreBackup, TestSource, RetryQueue, CancelQueue, ClearQueue, RefreshQueue, ScanUsage, RunStorageDiagnostics, RepairStorage, CleanStaging, ExportDiagnostics, SaveSession, RemoveQueue, OpenMedia, ArchiveSignIn, ArchiveSignOut, Discover, PairConsole, UnlinkConsole, CheckUpdate, ResetSettings, RunSpeedTest };
struct SourceSpeedResult {
    std::string sourceId, sourceName, provider, label, testUrl, error;
    double mbps = 0.0;
    uint64_t bytes = 0;
    int64_t durationMs = 0;
    int64_t testedAt = 0;
};
struct Command {
    CommandType type; Entry entry; size_t source = 0; std::string text;
    std::optional<Settings> configuration = {}; std::optional<LocalInfo> personal = {}; std::string previous = {};
    bool returnToActions = false;
    std::set<std::string> titles = {};
    std::optional<SavedCollection> collection = {};
    std::optional<Source> candidate = {};
    std::string archiveEmail = {}, archivePassword = {};
};
struct DetailRow { std::string key, value; unsigned action = 0; };
struct SidebarRow { std::string name, genre; unsigned kind = 0; };
struct TileRow { std::string group; std::vector<size_t> items; };
enum class EditKind { SourceUrl, SourceCategory, Search, GameCategory, GameTag, GameDescription, CreateCategory, CreateTag, RenameCategory, RenameTag, SavedName, SavedQuery, SetupUrl, ProfileName, RenameProfile, ArchiveEmail, ArchivePassword };
size_t keyboardMaximum(EditKind kind);
std::string keyboardTitle(EditKind kind);

class Ui {
    std::deque<Command> commands;
    std::vector<TileRow> grid;
    std::vector<size_t> gridRowByPosition;
    std::string selectionKey() const;
    void emit(CommandType type, const Entry& entry = {});
    void beginEdit(EditKind kind, size_t index, const std::string& text);
    void quickSave();
    void saveDraft();
    void saveLocalDraft();
    bool handleFeatures(Button button);
    void beginAssignment(bool tags, bool bulk = false);
    void testSetupSource();
    bool hasServerFavorites() const;
    size_t uniqueShown = 0, installable = 0;
    std::vector<std::string> genreNames;
    std::vector<std::string> sourceNames;
    bool handleBrowsing(Button button);
    bool handleDetails(Button button);
    void applySearch(const std::string& text);
public:
    Settings settings, draft;
    std::vector<std::string> discovered;
    size_t discoveryIndex = 0;
    bool discovering = false;
    std::string discoveryNotice;
    Screen discoveryReturn = Screen::Settings;
    size_t wizardStep = 0;
    size_t wizardFocus = 0;
    bool wizardForceRun = false;
    bool wizardPairRequested = false;
    std::string wizardNotice;
    static constexpr const char* kPublicTestServerUrl = "https://playarr.raduta.synology.me/feeds/games";
    void openWizard(size_t step = 0);
    void finishWizard(bool refreshIfConfigured);
    PlayerData player;
    std::vector<Entry> installed, available;
    std::set<std::string> queued;
    std::vector<VisibleEntry> visible;
    Library library = Library::Installed;
    Screen screen = Screen::Splash, detailReturn = Screen::Dashboard, mediaReturn = Screen::Details;
    size_t selected[2] = {0, 0}, menuIndex = 0, settingsIndex = 0, sourceIndex = 0, detailScroll = 0;
    size_t ratingIndex = 0, settingsTab = 0, gameTab = 0, gamePackageIndex = 0, gameStyleIndex = 0;
    Entry gameEntry;
    bool sidebar = false, loading = true, updatesOnly = false, serverFavoritesOnly = false;
    bool filterDrawer = false;
    size_t filterDrawerIndex = 0;
    bool homeDashboard = true, dashboardOnCategories = false;
    size_t dashboardCatIndex = 0, dashboardCatItem = 0;
    double bannerTimer = 0.0;
    static constexpr double BannerInterval = 6.0;
    size_t sidebarIndex = 0;
    bool genresExpanded = false, detailsExpanded = false, technicalExpanded = false;
    std::string remoteGenre;
    std::string remoteSource;
    size_t detailIndex = 0, mediaIndex = 0;
    Screen featureReturn = Screen::Options, maintenanceReturn = Screen::Options;
    StorageUsage usage;
    bool cleanupArtwork = false;
    bool storageDiagnostics = false, storageRepairAvailable = false;
    uint64_t freeBytes = 0;
    uint64_t totalBytes = 0;
    float fps = 0.0f;
    float profBgMs = 0.0f;
    float profUiMs = 0.0f;
    float profPresMs = 0.0f;
    InstallStorage storage;
    bool storageChecked = false;
    size_t storageIndex = 0;
    InstallDestination installChoice = InstallDestination::Unknown;
    InstallDestination selectedDrive() const;
    void confirmInstall();
    std::string status = "Loading your library...", query, keyboardText;
    std::string settingsNotice;
    std::string archiveEmail, archivePassword, archiveNotice;
    bool archiveSignedIn = false, archiveBusy = false;
    bool consoleLinked = false;
    std::string consoleLinkedEmail, consoleLinkedName, consolePairingCode;
    std::string consolePairingUrl, consolePairingNotice;
    int64_t consolePairingExpiresAt = 0;
    int64_t consolePairingTotalSec = 600;
    bool consolePairingBusy = false;
    std::vector<SourceSpeedResult> sourceSpeeds;
    bool speedTesting = false;
    bool serverGroupByGame = true;
    std::string speedTestNotice;
    size_t archiveIndex = 0;
    std::vector<std::string> recentSearches;
    size_t searchIndex = 0, jumpIndex = 0, profileIndex = 0;
    Screen jumpReturn = Screen::Options, profileReturn = Screen::Settings;
    std::string browseNotice;
    LocalInfo localDraft;
    size_t localIndex = 0, pickerIndex = 0, collectionIndex = 0;
    bool collectionTags = false;
    bool quickAssignment = false;
    bool bulkMode = false, bulkEditing = false;
    unsigned bulkOperation = 0;
    std::set<std::string> markedTitles;
    size_t bulkIndex = 0, savedIndex = 0, savedEditIndex = 0, queueIndex = 0, backupIndex = 0, backupFileIndex = 0, setupIndex = 0, packageIndex = 0;
    SavedCollection savedDraft;
    std::string savedOriginal, featureNotice, packageTitle, restoreFilename, restoreDevice;
    Screen actionReturn = Screen::Dashboard, setupReturn = Screen::Settings;
    Screen installReturn = Screen::Dashboard;
    std::string queueActionUrl;
    bool removingQueueEntry = false;
    std::vector<QueueItem> downloads;
    std::vector<BackupDevice> backupDevices;
    Source setupSource;
    size_t setupSourceIndex = 0;
    SourceReport sourceReport;
    bool sourceTesting = false;
    std::string localNotice, collectionNotice, collectionOriginal;
    LocalFilter filter;
    std::string installError;
    Entry failedInstall;
    EditKind editKind = EditKind::SourceUrl;
    size_t editSource = 0;
    Screen keyboardReturn = Screen::Settings;
    Entry pending;
    size_t position() const;
    const std::vector<Entry>& entries() const;
    const Entry* current() const;
    const std::vector<TileRow>& tileRows() const { return grid; }
    size_t tileRowIndex() const { return gridRowByPosition.empty() ? 0 : gridRowByPosition[position()]; }
    std::vector<std::string> details() const;
    std::vector<DetailRow> detailRows() const;
    std::vector<std::string> installNoteLines(size_t maxChars = 54) const;
    void openDetails(Screen from);
    void openGamePage(const Entry& entry);
    std::vector<size_t> gamePackages() const;
    std::vector<std::string> entrySourceLabels(const Entry& entry) const;
    const SourceSpeedResult* findSourceSpeed(const Entry& entry) const;
    std::string speedTestSummaryText() const;
    Entry screenshot() const;
    std::vector<std::string> videoRows() const;
    std::vector<std::string> genres() const;
    std::vector<std::string> sources() const;
    std::vector<SidebarRow> sidebarRows() const;
    size_t activeSidebarIndex() const;
    void rebuild();
    void setLibraries(std::optional<std::vector<Entry>> local, std::optional<std::vector<Entry>> remote);
    ViewState captureView() const;
    void restoreView(const ViewState& state);
    std::string librarySummary() const;
    void handle(Button button);
    void finishEdit(const std::optional<std::string>& text);
    bool take(Command& command);
    std::vector<std::string> options() const;
    std::vector<std::pair<std::string, std::string>> filterDrawerRows() const;
    void resetAvailableFilters();
    std::vector<std::string> settingRows() const;
    std::vector<size_t> settingIndices() const;
    std::vector<std::string> archiveRows() const;
    std::string keyboardDisplayText() const;
    std::vector<std::string> actionRows() const;
    size_t shownGames() const { return uniqueShown; }
    std::vector<std::string> termChoices(bool tags, bool draft = false) const;
    std::vector<std::string> collectionRows() const;
    std::vector<std::string> localRows() const;
    std::string filterDescription() const;
    std::vector<std::string> bulkRows() const;
    std::vector<std::string> savedRows() const;
    std::vector<std::string> savedEditRows() const;
    std::vector<std::string> packageRows() const;
    std::vector<std::string> queueRows() const;
    std::vector<std::string> queueDetails() const;
    InstallRequirements requirements() const;
    std::vector<std::string> searchRows() const;
    std::vector<std::pair<char,size_t>> letters() const;
    std::vector<std::string> letterRows() const;
    std::vector<std::string> profileRows() const;
    void pageJump(bool forward);
    std::vector<size_t> dashboardBannerGames(size_t maxCount = 12) const;
    std::vector<std::pair<std::string, std::vector<size_t>>> dashboardTopCategories(size_t maxCats = 5, size_t maxGamesPerCat = 5) const;
    std::pair<size_t, size_t> relatedPackageCounts(const std::string& titleId) const;
    size_t bannerIndex = 0;
    std::vector<std::string> videoDebugLogs;
    size_t videoDebugScroll = 0;
    bool videoPlaying = false;
    int videoFrameW = 0, videoFrameH = 0;
    std::vector<uint32_t> videoFrame;
    bool localDirty() const { return !sameInfo(localDraft, pending.info); }
};
std::string layoutName(Layout layout);
std::string groupName(Grouping group);
}
