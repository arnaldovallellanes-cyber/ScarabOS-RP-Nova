#include "hw_control.hpp"
#include "launcher.hpp"
#include "models.hpp"
#include "renderer.hpp"
#include "scanner.hpp"
#include "systems_catalog.hpp"

#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <future>
#include <functional>
#include <memory>

using namespace scarab;

namespace {

void sortGameList(std::vector<RomEntry>& games, SortOrder order) {
    std::sort(games.begin(), games.end(), [order](const RomEntry& a, const RomEntry& b) {
        switch (order) {
            case SortOrder::AlphabeticalAsc:  return a.title < b.title;
            case SortOrder::AlphabeticalDesc: return a.title > b.title;
            case SortOrder::FavoritesFirst:
                if (a.isFavorite != b.isFavorite) return a.isFavorite > b.isFavorite;
                return a.title < b.title;
            case SortOrder::PlayCountDesc:
                if (a.playCount != b.playCount) return a.playCount > b.playCount;
                return a.title < b.title;
            case SortOrder::ReleaseYearDesc:
                if (a.releaseYear != b.releaseYear) return a.releaseYear > b.releaseYear;
                return a.title < b.title;
        }
        return a.title < b.title;
    });
}

void showToast(UIState& ui, const std::string& msg, uint32_t durationMs = 2800) {
    ui.toastText = msg;
    ui.toastExpireTick = SDL_GetTicks() + durationMs;
}

void markTestedBit(ControllerLiveState& c, int bit) {
    uint32_t mask = (1u << bit);
    if ((c.testedMask & mask) == 0) {
        c.testedMask |= mask;
        c.totalButtonsTested++;
    }
}

void pushTrail(std::vector<StickPoint>& trail, float x, float y) {
    if (std::fabs(x) < 0.08f && std::fabs(y) < 0.08f) return;
    if (!trail.empty()) {
        float dx = trail.back().x - x;
        float dy = trail.back().y - y;
        if (dx * dx + dy * dy < 0.002f) return;
    }
    trail.push_back({x, y});
    if (trail.size() > 160) trail.erase(trail.begin());
}

} // namespace

int main(int argc, char* argv[]) {
    std::string romsDir = "/storage/roms";
    std::string statePath = "/storage/.config/scarab/state.ini";
    std::string screenshotPath;
    std::string startScreen;
    int winW = 1280;
    int winH = 960;
    bool windowed = false, demo = false, skipIntro = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--roms-dir" && i + 1 < argc) romsDir = argv[++i];
        else if (arg == "--state-file" && i + 1 < argc) statePath = argv[++i];
        else if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else if (arg == "--screen" && i + 1 < argc) startScreen = argv[++i];
        else if (arg == "--no-intro") skipIntro = true;
        else if (arg == "--demo") demo = true;
        else if (arg == "--windowed") windowed = true;
        else if (arg == "--width" && i + 1 < argc) winW = std::atoi(argv[++i]);
        else if (arg == "--height" && i + 1 < argc) winH = std::atoi(argv[++i]);
    }

    if (const char* home = std::getenv("HOME")) {
        if (statePath == "/storage/.config/scarab/state.ini" && std::string(home) != "/storage") {
            statePath = std::string(home) + "/.config/scarab/state.ini";
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    // Prefer opengles2 on embedded Wayland/Zink unless caller explicitly overrides SDL_RENDER_DRIVER
    if (!std::getenv("SDL_RENDER_DRIVER") && screenshotPath.empty()) {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
    }

    Uint32 winFlags = SDL_WINDOW_SHOWN;
    if (!windowed && screenshotPath.empty()) {
        winFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    SDL_Window* window = SDL_CreateWindow(
        "ScarabOS // Retroid Pocket Nova",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        winW, winH, winFlags);
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* sdlRen = nullptr;
    const char* reqDrv = std::getenv("SDL_RENDER_DRIVER");
    if (reqDrv && std::string(reqDrv) == "software") {
        sdlRen = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    } else {
        sdlRen = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!sdlRen) {
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "");
            sdlRen = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
        }
        if (!sdlRen) {
            sdlRen = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        }
    }
    if (!sdlRen) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_RendererInfo renInfo{};
    if (SDL_GetRendererInfo(sdlRen, &renInfo) == 0) {
        const char* vdrv = SDL_GetCurrentVideoDriver();
        std::cout << "ScarabOS UI Ready: video=" << (vdrv ? vdrv : "unknown")
                  << " renderer=" << (renInfo.name ? renInfo.name : "unknown") << std::endl;
    }

    SDL_RenderSetLogicalSize(sdlRen, 1280, 960);
    SDL_ShowCursor(windowed ? SDL_ENABLE : SDL_DISABLE);

    auto view = std::make_unique<ScarabRenderer>(sdlRen, 1280, 960);
    auto& renderer = *view;
    RomScanner scanner(romsDir, statePath);
    scanner.loadState();
    if (!renderer.loadFonts(scanner.state().options.fontPercent)) {
        std::cerr << "Warning: No TrueType font found; text will not render.\n";
    }

    auto systems = RomScanner::visibleSystems(scanner.state().options);
    if (systems.empty()) systems = buildDefaultSystemsCatalog();
    std::map<std::string, std::vector<RomEntry>> romsBySystem;
    UIState ui;
    auto focusSystem = [&](const std::string& tag) {
        ui.highlightedSystem = 0;
        for (size_t i = 0; i < systems.size(); ++i)
            if (systems[i].tag == tag) ui.highlightedSystem = static_cast<int>(i);
        ui.carouselAnimIndex = static_cast<float>(ui.highlightedSystem);
    };
    focusSystem("ps2");
    ui.buttons = scanner.state().options.buttons;
    bool libraryDirty = false;
    auto refreshOptions = [&]() {
        const auto& pref = scanner.state().options;
        ui.options = {
            {"font", "Text size", std::to_string(pref.fontPercent) + "%"},
            {"internal", "Scan extra ROM folders", pref.internal ? "ON" : "OFF"},
            {"rescan", "Scan now", pref.internal ? "SD + EXTRA" : "MICROSD"},
            {"reset", "Show all systems and emulators", "RESTORE"}
        };
        for (const auto& sys : buildDefaultSystemsCatalog()) {
            bool hidden = pref.hidden.count(sys.tag);
            ui.options.push_back({sys.tag, sys.name, hidden ? "HIDDEN" : "VISIBLE"});
            for (const auto& emu : sys.emulators) {
                auto key = sys.tag + "/" + emu.id;
                ui.options.push_back({key, emu.displayName,
                    pref.hidden.count(key) ? "HIDDEN" : (hidden ? "SYSTEM OFF" : "VISIBLE"), true});
            }
        }
    };
    refreshOptions();
    ui.carouselAnimIndex = static_cast<float>(ui.highlightedSystem);
    if (!screenshotPath.empty()) {
        ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, demo);
        ui.demoModeActive = demo;
    }

    HardwareController hwCtl;
    HardwareStatus hw;
    hw.amoledPureBlack = scanner.state().pureBlack;
    HardwareController::loadRgb(hw.rgb, "/storage/.config/scarab/rgb.conf");
    if (!screenshotPath.empty()) {
        hwCtl.poll(hw);
    }

    if (startScreen == "folders") {
        ui.quickView = QuickView::Folders;
        ui.folderSystem = systems[ui.highlightedSystem].tag;
        ui.folders = RomScanner::sharedFolders();
    } else if (startScreen == "remap") ui.quickView = QuickView::Remap;
    else if (startScreen == "library") ui.quickView = QuickView::LibraryOptions;
    else if (startScreen == "gamelist") {
        ui.screen = ScreenMode::GameList;
    } else if (startScreen == "quickmenu") {
        ui.quickView = QuickView::Main;
    } else if (startScreen == "network") {
        if (!screenshotPath.empty()) hwCtl.scanWifiNetworks(hw);
        ui.quickView = QuickView::Network;
    } else if (startScreen == "rgb") {
        ui.quickView = QuickView::RgbLights;
    } else if (startScreen == "controls") {
        ui.quickView = QuickView::ControllerTest;
        ui.ctrlLive.leftX = 0.52f; ui.ctrlLive.leftY = -0.34f;
        ui.ctrlLive.rightX = -0.25f; ui.ctrlLive.rightY = 0.48f;
        ui.ctrlLive.trigL2 = 0.72f; ui.ctrlLive.trigR2 = 0.45f;
        ui.ctrlLive.btnA = true; ui.ctrlLive.dpadUp = true;
        ui.ctrlLive.totalButtonsTested = 4;
    } else if (startScreen == "roms") {

        ui.quickView = QuickView::RomImporter;
    } else if (startScreen == "emulators") {
        ui.emuMgrIndex = 5; // PlayStation 2 (ARMSX2 v3.0)
        ui.quickView = QuickView::EmulatorManager;
    } else if (startScreen == "updater") {
        if (!screenshotPath.empty()) hwCtl.checkForUpdates(hw);

        ui.quickView = QuickView::Updater;
    }

    std::vector<SDL_GameController*> controllers;
    auto openControllers = [&]() {
        for (auto* c : controllers) SDL_GameControllerClose(c);
        controllers.clear();
        int n = SDL_NumJoysticks();
        for (int i = 0; i < n; ++i) {
            if (SDL_IsGameController(i)) {
                if (auto* gc = SDL_GameControllerOpen(i)) {
                    controllers.push_back(gc);
                    if (const char* name = SDL_GameControllerName(gc)) {
                        ui.ctrlLive.controllerName = name;
                    }
                }
            }
        }
        hw.gamepadConnected = !controllers.empty();
    };
    openControllers();

    std::vector<RomEntry> activeGames;
    auto rebuildActiveGames = [&]() {
        const auto& sys = systems[ui.highlightedSystem];
        auto it = romsBySystem.find(sys.tag);
        activeGames = (it != romsBySystem.end()) ? it->second : std::vector<RomEntry>{};

        sortGameList(activeGames, ui.sortOrder);
        if (ui.focusedGame >= static_cast<int>(activeGames.size())) {
            ui.focusedGame = std::max(0, static_cast<int>(activeGames.size()) - 1);
        }
    };
    rebuildActiveGames();

    if (!screenshotPath.empty()) {
        renderer.render(ui, systems, romsBySystem, activeGames, hw);
        bool ok = renderer.saveScreenshotBMP(screenshotPath);
        for (auto* c : controllers) SDL_GameControllerClose(c);
        view.reset();
        SDL_DestroyRenderer(sdlRen);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return ok ? 0 : 2;
    }

    struct Library {
        std::vector<GameSystem> systems;
        decltype(romsBySystem) games;
        int count = 0;
        int internal = 0;
        bool available = false, mounted = false, missing = false;
    };
    std::future<Library> scan;
    bool scanAgain = false;
    auto startScan = [&]() {
        if (scan.valid()) {
            scanAgain = true;
            return;
        }
        scanAgain = false;
        showToast(ui, "Scanning library...");
        scan = std::async(std::launch::async, [scanner, systems, demo]() mutable {
            Library result{std::move(systems), {}};
            result.count = scanner.scanAll(result.systems, result.games, demo);
            result.internal = scanner.internalCount;
            result.available = scanner.internalAvailable;
            result.mounted = scanner.sharedMounted;
            result.missing = scanner.folderMissing;
            return result;
        });
    };
    startScan();

    // Keep SDL and UI state on this thread. Workers own their snapshots.
    struct Result {
        HardwareStatus hw;
        std::string message;
        bool rescan = false;
    };
    using Job = std::function<std::string(HardwareController&, HardwareStatus&)>;
    std::future<Result> work;
    bool importing = false;
    bool pollActive = false;
    Job queued;
    bool queuedImport = false;
    auto submit = [&](Job job, bool rescan = false, bool poll = false) {
        if (work.valid()) {
            if (pollActive && !queued) {
                queued = std::move(job);
                queuedImport = rescan;
            } else showToast(ui, "Hardware busy - retry shortly");
            return;
        }
        importing = rescan;
        pollActive = poll;
        if (!poll) showToast(ui, rescan ? "Importing USB games..." : "Working...");
        work = std::async(std::launch::async, [hw, job = std::move(job), rescan]() mutable {
            HardwareController ctl;
            auto message = job(ctl, hw);
            return Result{std::move(hw), std::move(message), rescan};
        });
    };
    auto refreshNetwork = [&]() {
        submit([](auto& ctl, auto& h) { ctl.pollNetwork(h); return ""; });
    };
    auto checkRelease = [&]() {
        submit([](auto& ctl, auto& h) { return ctl.checkForUpdates(h); });
    };
    if (startScreen == "network")
        submit([](auto& ctl, auto& h) { return ctl.scanWifiNetworks(h); });
    if (startScreen == "updater") checkRelease();

    auto updateGame = [&](const RomEntry& game) {
        auto& library = romsBySystem[systems[ui.highlightedSystem].tag];
        for (auto& entry : library) {
            if (entry.id == game.id) {
                entry = game;
                break;
            }
        }
        auto id = game.id;
        rebuildActiveGames();
        for (size_t i = 0; i < activeGames.size(); ++i)
            if (activeGames[i].id == id) ui.focusedGame = static_cast<int>(i);
    };
    auto triggerRumble = [&]() {
        for (auto* gc : controllers) {
            SDL_GameControllerRumble(gc, 0xA000, 0xD000, 450);
        }
        ui.ctrlLive.rumbleActive = true;
        ui.ctrlLive.rumbleExpireTick = SDL_GetTicks() + 480;
    };

    auto cycleSystemEmulator = [&](int delta) {
        auto& sys = systems[ui.highlightedSystem];
        if (sys.emulators.size() <= 1) {
            showToast(ui, sys.shortLogo + ": " + sys.emulators[0].displayName);
            return;
        }
        int sz = static_cast<int>(sys.emulators.size());
        sys.selectedEmulatorIdx = (sys.selectedEmulatorIdx + delta + sz) % sz;
        const auto& emu = sys.emulators[sys.selectedEmulatorIdx];
        scanner.setSystemEmulatorOverride(sys.tag, emu.id);
        showToast(ui, sys.shortLogo + " Engine -> " + emu.displayName);
    };

    auto launchCurrentGame = [&]() {
        if (activeGames.empty() || ui.focusedGame < 0 || ui.focusedGame >= static_cast<int>(activeGames.size())) return;
        const auto& sys = systems[ui.highlightedSystem];
        auto& rom = activeGames[ui.focusedGame];
        const auto& emu = EmulatorLauncher::resolveEmulator(sys, rom);

        if (rom.isDemo) {
            showToast(ui, "Demo Title | Add ROMs in /storage/roms/" + sys.romFolder + " (" + emu.displayName + ")");
            return;
        }

        SDL_HideWindow(window);
        LaunchResult res = EmulatorLauncher::launch(sys, rom);
        SDL_ShowWindow(window);
        SDL_RaiseWindow(window);
        if (res.ok) {
            if (scanner.incrementPlayCount(rom.id)) {
                ++rom.playCount;
                updateGame(rom);
            } else res.message = "Could not save play count";
        }
        showToast(ui, res.message);

    };

    static const std::vector<std::vector<std::string>> kKbLower = {
        {"1","2","3","4","5","6","7","8","9","0","-","_"},
        {"q","w","e","r","t","y","u","i","o","p","@","!"},
        {"a","s","d","f","g","h","j","k","l",".","$","#"},
        {"SHIFT","z","x","c","v","b","n","m","SPACE","DEL","CONNECT"}
    };
    static const std::vector<std::vector<std::string>> kKbUpper = {
        {"!","@","#","$","%","^","&","*","(",")","+","="},
        {"Q","W","E","R","T","Y","U","I","O","P","?","/"},
        {"A","S","D","F","G","H","J","K","L",":",";","~"},
        {"SHIFT","Z","X","C","V","B","N","M","SPACE","DEL","CONNECT"}
    };

    enum class Action { None, Up, Down, Left, Right, Confirm, Back, X, Y, L1, R1, L3, R3, Select, Start };

    bool running = true;
    uint32_t lastHwPoll = SDL_GetTicks() - 6000u;
    uint32_t lastAxisNav = 0;

    enum class Power { None, Reboot, Off, Switch };
    Power pending = Power::None;
    Uint32 requestedAt = 0;
    auto requestPower = [&](Power action) {
        if (queued || importing || queuedImport || scan.valid() || (work.valid() && !pollActive)) {
            showToast(ui, "Wait for current operation");
            return;
        }
        pending = action;
        requestedAt = SDL_GetTicks();
        std::string label = action == Power::Off ? "Power off" :
                            action == Power::Reboot ? "Restart" : "Switch to ES";
        showToast(ui, label + "? A: confirm / B: cancel", 5000);
    };
    auto toggleTheme = [&]() {
        if (!scanner.setPureBlack(!hw.amoledPureBlack)) {
            showToast(ui, "Could not save appearance");
            return;
        }
        hw.amoledPureBlack = scanner.state().pureBlack;
        showToast(ui, hw.amoledPureBlack ? "Pure Black" : "Neon Flow");
    };
    const Action bindings[] = {Action::Confirm, Action::Back, Action::X, Action::Y, Action::L1,
                               Action::R1, Action::L3, Action::R3, Action::Select, Action::Start};
    auto saveButtons = [&](const std::string& map) {
        auto prefs = scanner.state().options;
        prefs.buttons = map;
        ui.listening = false;
        if (!scanner.setOptions(prefs)) { showToast(ui, "Cannot save controls"); return; }
        ui.buttons = map;
        showToast(ui, "ScarabOS controls saved");
    };
    auto rgbFailure = []() -> std::string {
        std::ifstream log("/storage/.config/scarab/rgb.log");
        std::string line;
        std::getline(log,line);
        if (line.find("Missing") == 0) return "RGB: missing or inaccessible LED nodes";
        if (line.find("Brightness mismatch") == 0) return "RGB: brightness readback failed";
        if (line.find("Write failed") == 0) return "RGB: LED write failed";
        if (line.find("Unexpected channel") == 0) return "RGB: unknown LED channel order";
        if (line.find("Lock failed") == 0) return "RGB busy - retry";
        return "RGB command failed - see scarab/rgb.log";
    };
    auto listFolders = [&]() {
        ui.folderIndex = 0;
        ui.folders = RomScanner::sharedFolders(ui.trail.empty() ? "" : ui.trail.back());
    };
    auto handleAction = [&](Action act) {
        if (act == Action::None) return;
        if (pending != Power::None) {
            Power action = pending;
            pending = Power::None;
            if (act != Action::Confirm || SDL_GetTicks() - requestedAt >= 5000 ||
                importing || queuedImport || scan.valid() || (work.valid() && !pollActive)) {
                showToast(ui, "Cancelled");
            } else if (action == Power::Switch) {
                const auto message = hwCtl.switchToEmulationStation();
                showToast(ui, message);
                if (message != "Hardware command failed") running = false;
            } else {
                showToast(ui, action == Power::Off ? hwCtl.triggerShutdown() : hwCtl.triggerReboot());
            }
            return;
        }
        if (ui.quickView == QuickView::Remap) {
            // Keep this screen on factory navigation even after swapping A and B.
            if (ui.listening) {
                if (act == Action::Back || act == Action::Start) ui.listening = false;
                return;
            }
            if (act == Action::Up) ui.bindIndex = (ui.bindIndex + 10) % 11;
            if (act == Action::Down) ui.bindIndex = (ui.bindIndex + 1) % 11;
            if (act == Action::Back || act == Action::Start) ui.quickView = QuickView::Main;
            if (act == Action::Confirm) {
                if (ui.bindIndex == 10) saveButtons("0123456789");
                else ui.listening = true;
            }
            return;
        }
        if (scan.valid() && (act == Action::Select ||
            (ui.quickView == QuickView::None && ui.screen == ScreenMode::GameList &&
             (act == Action::Y || act == Action::Confirm)) ||
            (ui.quickView == QuickView::EmulatorManager && ui.emuMgrIndex >= 2 &&
             (act == Action::Left || act == Action::Right || act == Action::Confirm)))) {
            showToast(ui, "Waiting for library scan");
            return;
        }

        if (ui.quickView == QuickView::Folders) {
            int count = int(ui.folders.size()) + 1;
            int step = act == Action::Up ? -1 : act == Action::Down ? 1 :
                       act == Action::L1 ? -10 : act == Action::R1 ? 10 : 0;
            ui.folderIndex = (ui.folderIndex + step % count + count) % count;
            if (act == Action::Back) {
                if (ui.trail.empty()) ui.quickView = QuickView::LibraryOptions;
                else { ui.trail.pop_back(); listFolders(); }
            } else if (act == Action::Confirm && ui.folderIndex) {
                ui.trail.push_back(ui.folders.at(ui.folderIndex - 1));
                listFolders();
            } else if (act == Action::Confirm) {
                auto pref = scanner.state().options;
                if (ui.trail.empty()) {
                    if (!pref.folders.erase(ui.folderSystem)) { ui.quickView = QuickView::LibraryOptions; return; }
                } else if (ui.trail.size() == 1) {
                    showToast(ui,"Open a subfolder first");
                    return;
                } else {
                    pref.folders[ui.folderSystem] = ui.trail.back();
                    pref.internal = true;
                }
                if (!scanner.setOptions(pref)) { showToast(ui,"Cannot save folder"); return; }
                libraryDirty = true;
                refreshOptions();
                ui.quickView = QuickView::LibraryOptions;
                showToast(ui,"Saved. Close Library to scan.");
            }
            return;
        }
        if (ui.quickView == QuickView::LibraryOptions) {
            const int n = static_cast<int>(ui.options.size());
            if (act == Action::Up || act == Action::Down || act == Action::L1 || act == Action::R1) {
                int step = act == Action::Up ? -1 : act == Action::Down ? 1 : act == Action::L1 ? -10 : 10;
                ui.optionIndex = (ui.optionIndex + step + n) % n;
                return;
            }
            bool close = act == Action::Back || act == Action::Start;
            auto key = ui.options[ui.optionIndex].key;
            if (act == Action::X && ui.optionIndex >= 4 && !ui.options[ui.optionIndex].engine && key != "ports") {
                ui.folderSystem = key;
                const auto& saved = scanner.state().options.folders;
                ui.chosenFolder = saved.count(key) ? saved.at(key) : "";
                ui.trail.clear();
                listFolders();
                ui.quickView = QuickView::Folders;
                return;
            }
            if (!close && act != Action::Confirm &&
                !(key == "font" && (act == Action::Left || act == Action::Right))) return;
            if (close || key == "rescan") {
                ui.quickView = QuickView::Main;
                if (libraryDirty || !close) {
                    const auto focus = systems[ui.highlightedSystem].tag;
                    systems = RomScanner::visibleSystems(scanner.state().options);
                    focusSystem(focus);
                    ui.screen = ScreenMode::SystemCarousel;
                    ui.focusedGame = 0;
                    rebuildActiveGames();
                    libraryDirty = false;
                    startScan();
                }
                return;
            }
            auto pref = scanner.state().options;
            if (key == "font") {
                pref.fontPercent = 100 + (pref.fontPercent - 100 + (act == Action::Left ? 20 : 10)) % 30;
            } else if (key == "internal") pref.internal = !pref.internal;
            else if (key == "reset") pref.hidden.clear();
            else {
                if (!pref.hidden.erase(key)) pref.hidden.insert(key);
                for (const auto& sys : buildDefaultSystemsCatalog()) {
                    if (std::all_of(sys.emulators.begin(), sys.emulators.end(), [&](const auto& e) {
                        return pref.hidden.count(sys.tag + "/" + e.id);
                    })) {
                        showToast(ui, "Keep one emulator or hide the system");
                        return;
                    }
                }
                if (RomScanner::visibleSystems(pref).empty()) {
                    showToast(ui, "Keep one system visible");
                    return;
                }
            }
            if (!scanner.setOptions(pref)) { showToast(ui, "Cannot save settings"); return; }
            if (key == "font") renderer.loadFonts(pref.fontPercent);
            else libraryDirty = true;
            refreshOptions();
            return;
        }

        // 1. Virtual Keyboard for Wi-Fi Password
        if (ui.quickView == QuickView::WifiKeyboard) {
            const auto& rows = ui.kbShift ? kKbUpper : kKbLower;
            int nRows = static_cast<int>(rows.size());
            switch (act) {
                case Action::Up:
                    ui.kbRow = (ui.kbRow - 1 + nRows) % nRows;
                    ui.kbCol = std::min(ui.kbCol, static_cast<int>(rows[ui.kbRow].size()) - 1);
                    break;
                case Action::Down:
                    ui.kbRow = (ui.kbRow + 1) % nRows;
                    ui.kbCol = std::min(ui.kbCol, static_cast<int>(rows[ui.kbRow].size()) - 1);
                    break;
                case Action::Left:
                    ui.kbCol = (ui.kbCol - 1 + static_cast<int>(rows[ui.kbRow].size())) % static_cast<int>(rows[ui.kbRow].size());
                    break;
                case Action::Right:
                    ui.kbCol = (ui.kbCol + 1) % static_cast<int>(rows[ui.kbRow].size());
                    break;
                case Action::X:
                    if (!ui.wifiPasswordBuf.empty()) ui.wifiPasswordBuf.pop_back();
                    break;
                case Action::Y:
                    ui.kbShift = !ui.kbShift;
                    break;
                case Action::Back:
                    ui.quickView = QuickView::Network;
                    break;
                case Action::Start:
                    submit([ssid = ui.wifiTargetSsid, pass = ui.wifiPasswordBuf](auto& ctl, auto& h) {
                            return ctl.connectWifi(h, ssid, pass);
                        });
                    ui.quickView = QuickView::Network;
                    break;
                case Action::Confirm: {
                    const std::string& key = rows[ui.kbRow][ui.kbCol];
                    if (key == "SHIFT") ui.kbShift = !ui.kbShift;
                    else if (key == "SPACE") ui.wifiPasswordBuf += ' ';
                    else if (key == "DEL") { if (!ui.wifiPasswordBuf.empty()) ui.wifiPasswordBuf.pop_back(); }
                    else if (key == "CONNECT") {
                        submit([ssid = ui.wifiTargetSsid, pass = ui.wifiPasswordBuf](auto& ctl, auto& h) {
                            return ctl.connectWifi(h, ssid, pass);
                        });
                        ui.quickView = QuickView::Network;
                    } else {
                        ui.wifiPasswordBuf += key;
                    }
                    break;
                }
                default: break;
            }
            return;
        }

        // 2. Network, Wi-Fi & Airplane Mode Modal
        if (ui.quickView == QuickView::Network) {
            int totalItems = 5 + static_cast<int>(hw.net.networks.size());
            switch (act) {
                case Action::Up:
                    ui.netMenuIndex = (ui.netMenuIndex - 1 + totalItems) % totalItems;
                    break;
                case Action::Down:
                    ui.netMenuIndex = (ui.netMenuIndex + 1) % totalItems;
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickView = QuickView::Main;
                    break;
                case Action::Left:
                case Action::Right:
                case Action::Confirm:
                    if (ui.netMenuIndex == 0) {
                        submit([](auto& ctl, auto& h) { return ctl.setAirplaneMode(h, !h.net.airplaneMode); });
                    } else if (ui.netMenuIndex == 1) {
                        submit([](auto& ctl, auto& h) { return ctl.setWifiEnabled(h, !h.net.wifiEnabled); });
                    } else if (ui.netMenuIndex == 2) {
                        submit([](auto& ctl, auto& h) { return ctl.setBluetoothEnabled(h, !h.net.bluetoothEnabled); });
                    } else if (ui.netMenuIndex == 3 && act == Action::Confirm) {
                        submit([](auto& ctl, auto& h) { return ctl.scanWifiNetworks(h); });
                    } else if (ui.netMenuIndex == 4 && act == Action::Confirm) {
                        submit([](auto& ctl, auto& h) { return ctl.disconnectWifi(h); });
                    } else if (ui.netMenuIndex >= 5 && act == Action::Confirm) {
                        int nIdx = ui.netMenuIndex - 5;
                        if (nIdx >= 0 && nIdx < static_cast<int>(hw.net.networks.size())) {
                            const auto& target = hw.net.networks[nIdx];
                            if (target.security.empty()) {
                                submit([ssid = target.ssid](auto& ctl, auto& h) { return ctl.connectWifi(h, ssid, ""); });
                            } else {
                                ui.wifiTargetSsid = target.ssid;
                                ui.wifiPasswordBuf.clear();
                                ui.kbRow = 1; ui.kbCol = 0; ui.kbShift = false;
                                ui.quickView = QuickView::WifiKeyboard;
                            }
                        }
                    }
                    break;
                default: break;
            }
            return;
        }

        // 3. RGB Joystick Lights Studio Modal
        if (ui.quickView == QuickView::RgbLights) {
            constexpr int kRgbItems = 9;
            if (act == Action::X) {
                submit([rgbFailure](auto& ctl, auto& h) {
                    const auto before = h.rgb;
                    h.rgb = RgbState{};
                    h.rgb.mode = RgbMode::Static;
                    h.rgb.dualTone = true;
                    h.rgb.brightness = 180;
                    h.rgb.presetIndex = -1;
                    h.rgb.lr = 255; h.rgb.lg = 0; h.rgb.lb = 0;
                    h.rgb.r = 0; h.rgb.g = 0; h.rgb.b = 255;
                    auto result = ctl.applyRgb(h);
                    if (result == "Hardware command failed") {
                        h.rgb = before;
                        return rgbFailure();
                    }
                    return std::string("RGB test saved: left RED / right BLUE");
                });
                return;
            }
            switch (act) {
                case Action::Up:
                    ui.rgbMenuIndex = (ui.rgbMenuIndex - 1 + kRgbItems) % kRgbItems;
                    break;
                case Action::Down:
                    ui.rgbMenuIndex = (ui.rgbMenuIndex + 1) % kRgbItems;
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickView = QuickView::Main;
                    break;
                case Action::Left:
                case Action::Right:
                case Action::Confirm: {
                    int dir = (act == Action::Left) ? -1 : 1;
                    submit([index = ui.rgbMenuIndex, dir, rgbFailure](auto& ctl, auto& h) {
                        const auto previous = h.rgb;
                        std::string message;
                        if (index == 1 || (index >= 3 && index <= 6)) {
                            if (h.rgb.mode != RgbMode::Breathing) h.rgb.mode = RgbMode::Static;
                            if (!h.rgb.brightness) h.rgb.brightness = 180;
                            if (index != 1) h.rgb.presetIndex = -1;
                        }
                        switch (index) {
                            case 0: {
                                constexpr int count = int(RgbMode::Count);
                                h.rgb.mode = static_cast<RgbMode>((int(h.rgb.mode) + dir + count) % count);
                                break;
                            }
                            case 1: message = ctl.applyRgbPreset(h, h.rgb.presetIndex + dir); break;
                            case 2:
                                h.rgb.brightness = std::clamp(h.rgb.brightness + dir * 25, 0, 255);
                                if (h.rgb.brightness && h.rgb.mode == RgbMode::Off) h.rgb.mode = RgbMode::Static;
                                break;
                            case 3: h.rgb.r = std::clamp(h.rgb.r + dir * 15, 0, 255); break;
                            case 4: h.rgb.g = std::clamp(h.rgb.g + dir * 15, 0, 255); break;
                            case 5: h.rgb.b = std::clamp(h.rgb.b + dir * 15, 0, 255); break;
                            case 6:
                                h.rgb.dualTone = !h.rgb.dualTone;
                                h.rgb.lr = 157; h.rgb.lg = 78; h.rgb.lb = 221;
                                break;
                            case 7: h.rgb.mode = RgbMode::Off; break;
                        }
                        if (index != 1) message = ctl.applyRgb(h);
                        if (message == "Hardware command failed") { h.rgb = previous; return rgbFailure(); }
                        return message;
                    });
                    break;
                }
                default: break;
            }
            return;
        }

        // 4. ROM & BIOS Importer Modal (USB Auto-Import + Wireless WebDrop :8080)
        if (ui.quickView == QuickView::RomImporter) {
            constexpr int kRomImpItems = 5;
            switch (act) {
                case Action::Up:
                    ui.romImpIndex = (ui.romImpIndex - 1 + kRomImpItems) % kRomImpItems;
                    break;
                case Action::Down:
                    ui.romImpIndex = (ui.romImpIndex + 1) % kRomImpItems;
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickView = QuickView::Main;
                    break;
                case Action::Left:
                case Action::Right:
                case Action::Confirm:
                    switch (ui.romImpIndex) {
                        case 0:
                            submit([](auto& ctl, auto& h) { return ctl.toggleWebDrop(h, !h.webdropRunning); });
                            break;
                        case 1:
                            if (act == Action::Confirm) {
                                submit([](auto& ctl, auto& h) { return ctl.importRomsFromUsb(h); }, true);

                            }
                            break;
                        case 2:
                            if (act == Action::Confirm) {
                                submit([](auto& ctl, auto& h) { return ctl.initRomDirectories(); });
                            }
                            break;
                        case 3:
                            if (act == Action::Confirm) {
                                startScan();

                            }
                            break;
                        case 4:
                            if (act == Action::Confirm) {
                                refreshNetwork();
                                ui.netMenuIndex = 0;
                                ui.quickView = QuickView::Network;
                            }
                            break;
                    }
                    break;
                default: break;
            }
            return;
        }

        // 5. Emulator & Core Manager Modal (24 Systems + RP Nova 4:3 Vulkan Presets)
        if (ui.quickView == QuickView::EmulatorManager) {
            int totalRows = 2 + static_cast<int>(systems.size());
            switch (act) {
                case Action::Up:
                    ui.emuMgrIndex = (ui.emuMgrIndex - 1 + totalRows) % totalRows;
                    break;
                case Action::Down:
                    ui.emuMgrIndex = (ui.emuMgrIndex + 1) % totalRows;
                    break;
                case Action::L1:
                    ui.emuMgrIndex = std::max(0, ui.emuMgrIndex - 5);
                    break;
                case Action::R1:
                    ui.emuMgrIndex = std::min(totalRows - 1, ui.emuMgrIndex + 5);
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickView = QuickView::Main;
                    break;
                case Action::Left:
                case Action::Right:
                case Action::Confirm: {
                    int dir = (act == Action::Left) ? -1 : 1;
                    if (ui.emuMgrIndex == 0) {
                        int nextScale = ((hw.rpNovaScale - 1 + dir + 4) % 4) + 1;
                        submit([nextScale](auto& ctl, auto& h) { return ctl.setRpNovaScale(h, nextScale); });
                    } else if (ui.emuMgrIndex == 1) {
                        if (act == Action::Confirm) {
                            submit([](auto& ctl, auto& h) { return ctl.applyRpNovaPresets(h); });
                        }
                    } else {
                        int sysIdx = ui.emuMgrIndex - 2;
                        if (sysIdx >= 0 && sysIdx < static_cast<int>(systems.size())) {
                            auto& sys = systems[sysIdx];
                            if (sys.emulators.size() > 1) {
                                int sz = static_cast<int>(sys.emulators.size());
                                sys.selectedEmulatorIdx = (sys.selectedEmulatorIdx + dir + sz) % sz;
                                const auto& emu = sys.emulators[sys.selectedEmulatorIdx];
                                scanner.setSystemEmulatorOverride(sys.tag, emu.id);
                                showToast(ui, sys.shortLogo + " -> " + emu.displayName);
                            } else {
                                showToast(ui, sys.shortLogo + ": " + sys.emulators[0].displayName + " (Sole Engine)");
                            }
                        }
                    }
                    break;
                }
                default: break;
            }
            return;
        }

        // 6. Read-only release check
        if (ui.quickView == QuickView::Updater) {
            constexpr int kUpdItems = 2;
            switch (act) {
                case Action::Up:
                    ui.updaterIndex = (ui.updaterIndex - 1 + kUpdItems) % kUpdItems;
                    break;
                case Action::Down:
                    ui.updaterIndex = (ui.updaterIndex + 1) % kUpdItems;
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickView = QuickView::Main;
                    break;
                case Action::Confirm:
                    switch (ui.updaterIndex) {
                        case 0:
                            checkRelease();
                            break;
                        case 1:
                            refreshNetwork();
                            ui.netMenuIndex = 0;
                            ui.quickView = QuickView::Network;
                            break;
                    }
                    break;
                default: break;
            }
            return;
        }

        // 7. Main Quick Menu (16 items, scrollable)
        if (ui.quickView == QuickView::Main) {
            constexpr int kMenuItems = 18;
            switch (act) {
                case Action::Up:
                    ui.quickMenuIndex = (ui.quickMenuIndex - 1 + kMenuItems) % kMenuItems;
                    break;
                case Action::Down:
                    ui.quickMenuIndex = (ui.quickMenuIndex + 1) % kMenuItems;
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickView = QuickView::None;
                    break;
                case Action::Left:
                case Action::Right:
                case Action::Confirm: {
                    int dir = (act == Action::Left) ? -1 : 1;
                    switch (ui.quickMenuIndex) {
                        case 3:
                            ui.optionIndex = 0;
                            ui.quickView = QuickView::LibraryOptions;
                            break;
                        case 0:
                            refreshNetwork();
                            ui.romImpIndex = 0;
                            ui.quickView = QuickView::RomImporter;
                            break;
                        case 1:
                            ui.emuMgrIndex = 0;
                            ui.quickView = QuickView::EmulatorManager;
                            break;
                        case 2:
                            ui.updaterIndex = 0;
                            ui.quickView = QuickView::Updater;
                            if (hw.update.status == "NOT CHECKED") {
                                checkRelease();
                            }
                            break;
                        case 4:
                            refreshNetwork();
                            ui.netMenuIndex = 0;
                            ui.quickView = QuickView::Network;
                            break;
                        case 5:
                            ui.rgbMenuIndex = 0;
                            ui.quickView = QuickView::RgbLights;
                            break;
                        case 6:
                            ui.ctrlLive.leftTrail.clear();
                            ui.ctrlLive.rightTrail.clear();
                            ui.ctrlLive.testedMask = 0;
                            ui.ctrlLive.totalButtonsTested = 0;
                            ui.quickView = QuickView::ControllerTest;
                            break;
                        case 7:
                            ui.bindIndex = 0;
                            ui.listening = false;
                            ui.quickView = QuickView::Remap;
                            break;
                        case 8: {
                            int p = (static_cast<int>(hw.powerProfile) + dir + 4) % 4;
                            submit([p](auto& ctl, auto& h) { return ctl.setPowerProfile(h, static_cast<PowerProfile>(p)); });
                            break;
                        }
                        case 9:
                            submit([](auto& ctl, auto& h) { return ctl.setRefreshRate(h, h.refreshHz == 120 ? 60 : 120); });
                            break;
                        case 10: {
                            int f = (static_cast<int>(hw.fanProfile) + dir + 4) % 4;
                            submit([f](auto& ctl, auto& h) { return ctl.setFanProfile(h, static_cast<FanProfile>(f)); });
                            break;
                        }
                        case 11:
                            submit([dir](auto& ctl, auto& h) { return ctl.adjustBrightness(h, dir * 10); });
                            break;
                        case 12:
                            submit([dir](auto& ctl, auto& h) { return ctl.adjustVolume(h, dir * 10); });
                            break;
                        case 13:
                            toggleTheme();
                            break;
                        case 14:
                            startScan();

                            break;
                        case 15:
                            if (act == Action::Confirm) {
                                requestPower(Power::Switch);

                            }
                            break;
                        case 16:
                            if (act == Action::Confirm && !importing && !queuedImport && !scan.valid()) {
                                showToast(ui, hwCtl.triggerSleep());
                                ui.quickView = QuickView::None;
                            }
                            break;
                        case 17:
                            if (act == Action::Left) requestPower(Power::Reboot);
                            else if (act == Action::Right) requestPower(Power::Off);

                            break;
                    }
                    break;
                }
                default: break;
            }
            return;
        }

        // 5. Normal Carousel / GameList Navigation
        if (act == Action::Start) {
            ui.quickView = QuickView::Main;
            return;
        }
        if (act == Action::Select) {
            cycleSystemEmulator(1);
            return;
        }

        if (ui.screen == ScreenMode::SystemCarousel) {
            int n = static_cast<int>(systems.size());
            switch (act) {
                case Action::Left:
                    ui.highlightedSystem = (ui.highlightedSystem - 1 + n) % n;
                    rebuildActiveGames();
                    break;
                case Action::Right:
                    ui.highlightedSystem = (ui.highlightedSystem + 1) % n;
                    rebuildActiveGames();
                    break;
                case Action::L1:
                    ui.highlightedSystem = (ui.highlightedSystem + n - (4 % n)) % n;
                    rebuildActiveGames();
                    break;
                case Action::R1:
                    ui.highlightedSystem = (ui.highlightedSystem + 4) % n;
                    rebuildActiveGames();
                    break;
                case Action::Confirm:
                    ui.focusedGame = 0;
                    ui.screen = ScreenMode::GameList;
                    rebuildActiveGames();
                    break;
                case Action::X:
                    startScan();

                    break;
                case Action::R3:
                    toggleTheme();
                    break;
                default: break;
            }
        } else {
            int cnt = static_cast<int>(activeGames.size());
            switch (act) {
                case Action::Back:
                    ui.screen = ScreenMode::SystemCarousel;
                    break;
                case Action::Up:
                    if (cnt > 0) ui.focusedGame = (ui.focusedGame - 1 + cnt) % cnt;
                    break;
                case Action::Down:
                    if (cnt > 0) ui.focusedGame = (ui.focusedGame + 1) % cnt;
                    break;
                case Action::L1:
                    if (cnt > 0) ui.focusedGame = std::max(0, ui.focusedGame - 6);
                    break;
                case Action::R1:
                    if (cnt > 0) ui.focusedGame = std::min(cnt - 1, ui.focusedGame + 6);
                    break;
                case Action::Confirm:
                    launchCurrentGame();
                    break;
                case Action::Y:
                    if (cnt > 0) {
                        auto& game = activeGames[ui.focusedGame];
                        if (scanner.setFavorite(game.id, !game.isFavorite)) {
                            game.isFavorite = !game.isFavorite;
                            showToast(ui, game.isFavorite ? "Pinned to Favorites" : "Removed from Favorites");
                            updateGame(game);
                        } else showToast(ui, "Could not save favorite");

                    }
                    break;
                case Action::L3: {
                    int next = (static_cast<int>(ui.sortOrder) + 1) % 5;
                    ui.sortOrder = static_cast<SortOrder>(next);
                    rebuildActiveGames();
                    ui.focusedGame = 0;
                    showToast(ui, "Sort Order Updated");
                    break;
                }
                case Action::R3:
                    toggleTheme();
                    break;
                case Action::X:
                    startScan();

                    break;
                default: break;
            }
        }
    };

    ui.introActive = !skipIntro && startScreen.empty() && !hw.amoledPureBlack;
    ui.introStart = SDL_GetTicks();
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            // An input dismisses the overlay and is handled normally in this frame.
            if (ev.type == SDL_KEYDOWN || ev.type == SDL_CONTROLLERBUTTONDOWN ||
                (ev.type == SDL_CONTROLLERAXISMOTION && std::abs(int(ev.caxis.value)) > 18000 &&
                 (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)))
                ui.introActive = false;
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED || ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                openControllers();
            } else if (ui.quickView == QuickView::ControllerTest) {
                // Dedicated low-level live capture for Controller Validator (every button tested cleanly)
                auto& c = ui.ctrlLive;
                if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
                    bool down = (ev.type == SDL_KEYDOWN);
                    switch (ev.key.keysym.sym) {
                        case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_AC_BACK:
                            c.btnBack = down;
                            if (down && !ev.key.repeat) {
                                if (ev.key.keysym.sym == SDLK_ESCAPE && (c.testedMask & (1u << 17)))
                                    ui.quickView = QuickView::Main;
                                markTestedBit(c, 17);
                            }
                            break;
                        case SDLK_UP:    c.dpadUp = down;    if (down) markTestedBit(c, 0); break;
                        case SDLK_DOWN:  c.dpadDown = down;  if (down) markTestedBit(c, 1); break;
                        case SDLK_LEFT:  c.dpadLeft = down;  if (down) markTestedBit(c, 2); break;
                        case SDLK_RIGHT: c.dpadRight = down; if (down) markTestedBit(c, 3); break;
                        case SDLK_z: case SDLK_RETURN: c.btnA = down; if (down) markTestedBit(c, 4); break;
                        case SDLK_x: c.btnX = down; if (down) markTestedBit(c, 6); break;
                        case SDLK_y: c.btnY = down; if (down) markTestedBit(c, 7); break;
                        case SDLK_b: c.btnB = down; if (down) markTestedBit(c, 5); break;
                        case SDLK_F2: c.btnM1 = down; if (down) markTestedBit(c, 15); break;
                        case SDLK_F3: c.btnM2 = down; if (down) markTestedBit(c, 16); break;
                        case SDLK_t: if (down) triggerRumble(); break;
                        default: break;
                    }
                } else if (ev.type == SDL_CONTROLLERBUTTONDOWN || ev.type == SDL_CONTROLLERBUTTONUP) {
                    bool down = (ev.type == SDL_CONTROLLERBUTTONDOWN);
                    switch (ev.cbutton.button) {
                        case SDL_CONTROLLER_BUTTON_DPAD_UP:       c.dpadUp = down;    if (down) markTestedBit(c, 0); break;
                        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     c.dpadDown = down;  if (down) markTestedBit(c, 1); break;
                        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     c.dpadLeft = down;  if (down) markTestedBit(c, 2); break;
                        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    c.dpadRight = down; if (down) markTestedBit(c, 3); break;
                        case SDL_CONTROLLER_BUTTON_A:             c.btnA = down;      if (down) markTestedBit(c, 4); break;
                        case SDL_CONTROLLER_BUTTON_B:             c.btnB = down;      if (down) markTestedBit(c, 5); break;
                        case SDL_CONTROLLER_BUTTON_X:             c.btnX = down;      if (down) markTestedBit(c, 6); break;
                        case SDL_CONTROLLER_BUTTON_Y:             c.btnY = down;      if (down) markTestedBit(c, 7); break;
                        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  c.btnL1 = down;     if (down) markTestedBit(c, 8); break;
                        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: c.btnR1 = down;     if (down) markTestedBit(c, 9); break;
                        case SDL_CONTROLLER_BUTTON_LEFTSTICK:     c.btnL3 = down;     if (down) markTestedBit(c, 10); break;
                        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    c.btnR3 = down;     if (down) markTestedBit(c, 11); break;
                        case SDL_CONTROLLER_BUTTON_MISC1: c.btnBack = down; if (down) markTestedBit(c, 17); break;
                        case SDL_CONTROLLER_BUTTON_BACK:          c.btnSelect = down; if (down) markTestedBit(c, 12); break;
                        case SDL_CONTROLLER_BUTTON_START:         c.btnStart = down;  if (down) markTestedBit(c, 13); break;
                        case SDL_CONTROLLER_BUTTON_GUIDE:         c.btnHome = down;   if (down) markTestedBit(c, 14); break;
                        default: break;
                    }
                    if (c.btnL1 && c.btnR1) triggerRumble();
                    if (c.btnStart && c.btnSelect) {
                        c.btnStart = false;
                        c.btnSelect = false;
                        ui.quickView = QuickView::Main;
                    }
                } else if (ev.type == SDL_CONTROLLERAXISMOTION) {
                    float norm = static_cast<float>(ev.caxis.value) / 32767.0f;
                    switch (ev.caxis.axis) {
                        case SDL_CONTROLLER_AXIS_LEFTX:  c.leftX = norm;  pushTrail(c.leftTrail, c.leftX, c.leftY); break;
                        case SDL_CONTROLLER_AXIS_LEFTY:  c.leftY = norm;  pushTrail(c.leftTrail, c.leftX, c.leftY); break;
                        case SDL_CONTROLLER_AXIS_RIGHTX: c.rightX = norm; pushTrail(c.rightTrail, c.rightX, c.rightY); break;
                        case SDL_CONTROLLER_AXIS_RIGHTY: c.rightY = norm; pushTrail(c.rightTrail, c.rightX, c.rightY); break;
                        case SDL_CONTROLLER_AXIS_TRIGGERLEFT:  c.trigL2 = std::max(0.0f, norm); break;
                        case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: c.trigR2 = std::max(0.0f, norm); break;
                        default: break;
                    }
                }
            } else if (ev.type == SDL_KEYDOWN) {
                if (ev.key.repeat && (ui.quickView == QuickView::Main || pending != Power::None)) continue;
                Action act = Action::None;
                switch (ev.key.keysym.sym) {
                    case SDLK_UP: case SDLK_w: act = Action::Up; break;
                    case SDLK_DOWN: case SDLK_s: act = Action::Down; break;
                    case SDLK_LEFT: case SDLK_a: act = Action::Left; break;
                    case SDLK_RIGHT: case SDLK_d: act = Action::Right; break;
                    case SDLK_RETURN: case SDLK_SPACE: case SDLK_z: act = Action::Confirm; break;
                    case SDLK_AC_BACK: case SDLK_ESCAPE: case SDLK_BACKSPACE: act = Action::Back; break;
                    case SDLK_x: act = Action::X; break;
                    case SDLK_y: act = Action::Y; break;
                    case SDLK_q: act = Action::L1; break;
                    case SDLK_e: act = Action::R1; break;
                    case SDLK_l: act = Action::L3; break;
                    case SDLK_r: act = Action::R3; break;
                    case SDLK_TAB: act = Action::Select; break;
                    case SDLK_F2: case SDLK_m: act = Action::Start; break;
                    case SDLK_F3: act = Action::Select; break;
                    case SDLK_F10: running = false; break;
                    default: break;
                }
                handleAction(act);
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                Action act = Action::None;
                switch (ev.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_DPAD_UP: act = Action::Up; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: act = Action::Down; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: act = Action::Left; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: act = Action::Right; break;
                    case SDL_CONTROLLER_BUTTON_A: act = Action::Confirm; break;
                    case SDL_CONTROLLER_BUTTON_MISC1: case SDL_CONTROLLER_BUTTON_B: act = Action::Back; break;
                    case SDL_CONTROLLER_BUTTON_X: act = Action::X; break;
                    case SDL_CONTROLLER_BUTTON_Y: act = Action::Y; break;
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: act = Action::L1; break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: act = Action::R1; break;
                    case SDL_CONTROLLER_BUTTON_LEFTSTICK: act = Action::L3; break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: act = Action::R3; break;
                    case SDL_CONTROLLER_BUTTON_BACK: act = Action::Select; break;
                    case SDL_CONTROLLER_BUTTON_START:
                    case SDL_CONTROLLER_BUTTON_GUIDE: act = Action::Start; break;
                    default: break;
                }
                const bool fixed = ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE ||
                                   ev.cbutton.button == SDL_CONTROLLER_BUTTON_MISC1;
                const auto pos = std::find(std::begin(bindings), std::end(bindings), act);
                if (!fixed && pos != std::end(bindings)) {
                    auto other = ui.buttons.find(char('0' + (pos - std::begin(bindings))));
                    if (ui.quickView == QuickView::Remap && ui.listening) {
                        auto map = ui.buttons;
                        std::swap(map[ui.bindIndex], map.at(other));
                        saveButtons(map);
                        continue;
                    }
                    if (ui.quickView != QuickView::Remap) act = bindings[other];
                }
                handleAction(act);
            } else if (ev.type == SDL_CONTROLLERAXISMOTION) {
                uint32_t now = SDL_GetTicks();
                if (now - lastAxisNav > 170) {
                    if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                        if (ev.caxis.value < -18000) { handleAction(Action::Left); lastAxisNav = now; }
                        else if (ev.caxis.value > 18000) { handleAction(Action::Right); lastAxisNav = now; }
                    } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                        if (ev.caxis.value < -18000) { handleAction(Action::Up); lastAxisNav = now; }
                        else if (ev.caxis.value > 18000) { handleAction(Action::Down); lastAxisNav = now; }
                    }
                }
            }
        }

        float targetIdx = static_cast<float>(ui.highlightedSystem);
        float diff = targetIdx - ui.carouselAnimIndex;
        const float total = float(systems.size());
        diff -= std::round(diff / total) * total;
        if (std::fabs(diff) > 0.005f) ui.carouselAnimIndex += diff * 0.22f;
        else ui.carouselAnimIndex = targetIdx;

        if (SDL_GetTicks() - ui.introStart >= UIState::introMs) ui.introActive = false;
        renderer.render(ui, systems, romsBySystem, activeGames, hw);

        using namespace std::chrono_literals;
        const auto now = SDL_GetTicks();
        if (pending != Power::None && now - requestedAt >= 5000) pending = Power::None;
        if (scan.valid() && scan.wait_for(0ms) == std::future_status::ready) {
            try {
                auto result = scan.get();
                if (scanAgain) { startScan(); continue; }
                systems = std::move(result.systems);
                romsBySystem = std::move(result.games);
                ui.totalScannedRoms = result.count;
                ui.demoModeActive = demo;
                rebuildActiveGames();
                std::string message = "Library: " + std::to_string(result.count) + " games";
                if (scanner.state().options.internal)
                    message += " / " + (ui.storageStatus = result.missing ? "Saved folder unavailable" :
                        result.available ? "Extra games: " + std::to_string(result.internal) :
                        result.mounted ? "No matching folders. Choose a folder below." : "No extra storage visible");
                else ui.storageStatus.clear();
                showToast(ui, message, 4200);
            } catch (const std::exception& e) {
                std::cerr << "Scan failed: " << e.what() << std::endl;
                showToast(ui, "Scan failed - check storage");
            }
        }
        if (scanAgain && !scan.valid()) startScan();
        if (work.valid() && work.wait_for(0ms) == std::future_status::ready) {
            importing = pollActive = false;
            lastHwPoll = now;
            try {
                auto result = work.get();
                result.hw.gamepadConnected = hw.gamepadConnected;
                result.hw.amoledPureBlack = hw.amoledPureBlack;
                hw = std::move(result.hw);
                if (result.rescan) startScan();
                if (!result.message.empty()) showToast(ui, result.message, 4200);
            } catch (const std::exception& e) {
                std::cerr << "Controller failed: " << e.what() << std::endl;
                showToast(ui, "Hardware operation failed");
            }
            if (queued) {
                auto next = std::move(queued);
                queued = {};
                submit(std::move(next), queuedImport);
                queuedImport = false;
            }
        }
        if (!work.valid() && now - lastHwPoll >= 6000) {
            submit([](auto& ctl, auto& h) { ctl.poll(h); return ""; }, false, true);
        }
        if (!(renInfo.flags & SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(8);

    }

    view.reset();
    for (auto* c : controllers) SDL_GameControllerClose(c);
    SDL_DestroyRenderer(sdlRen);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
