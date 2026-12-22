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
#include <string>
#include <vector>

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
    bool windowed = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--roms-dir" && i + 1 < argc) romsDir = argv[++i];
        else if (arg == "--state-file" && i + 1 < argc) statePath = argv[++i];
        else if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else if (arg == "--screen" && i + 1 < argc) startScreen = argv[++i];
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

    ScarabRenderer renderer(sdlRen, 1280, 960);
    if (!renderer.loadFonts()) {
        std::cerr << "Warning: No TrueType font found; text will not render.\n";
    }

    auto systems = buildDefaultSystemsCatalog();
    std::map<std::string, std::vector<RomEntry>> romsBySystem;
    RomScanner scanner(romsDir, statePath);
    scanner.loadState();

    UIState ui;
    ui.highlightedSystem = 3; // Default focus: PlayStation 2 (ARMSX2 v3.0)
    ui.carouselAnimIndex = static_cast<float>(ui.highlightedSystem);
    ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
    ui.demoModeActive = (ui.totalScannedRoms == 0);

    HardwareController hwCtl;
    HardwareStatus hw;
    if (!screenshotPath.empty()) {
        hwCtl.poll(hw);
    }

    if (startScreen == "gamelist") {
        ui.screen = ScreenMode::GameList;
    } else if (startScreen == "quickmenu") {
        ui.quickView = QuickView::Main;
    } else if (startScreen == "network") {
        hwCtl.scanWifiNetworks(hw);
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
        hw.net.activeSsid = "Scarab_5GHz";
        hw.net.ipAddress = "192.168.1.42";
        hw.webdropRunning = true;
        hw.lastImportSummary = "WebDrop LIVE at http://192.168.1.42:8080";
        ui.quickView = QuickView::RomImporter;
    } else if (startScreen == "emulators") {
        ui.emuMgrIndex = 5; // PlayStation 2 (ARMSX2 v3.0)
        ui.quickView = QuickView::EmulatorManager;
    } else if (startScreen == "updater") {
        hw.net.activeSsid = "Scarab_5GHz";
        hw.net.ipAddress = "192.168.1.42";
        hwCtl.checkForUpdates(hw);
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
        for (auto& g : activeGames) {
            g.isFavorite = scanner.state().favorites.count(g.id) > 0 || g.isFavorite;
        }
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
        SDL_DestroyRenderer(sdlRen);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return ok ? 0 : 2;
    }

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

        scanner.incrementPlayCount(rom.id);
        SDL_HideWindow(window);
        LaunchResult res = EmulatorLauncher::launch(sys, rom);
        SDL_ShowWindow(window);
        SDL_RaiseWindow(window);
        showToast(ui, res.message);
        rebuildActiveGames();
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
    uint32_t lastHwPoll = SDL_GetTicks();
    uint32_t lastAxisNav = 0;

    auto handleAction = [&](Action act) {
        if (act == Action::None) return;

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
                    showToast(ui, hwCtl.connectWifi(hw, ui.wifiTargetSsid, ui.wifiPasswordBuf));
                    ui.quickView = QuickView::Network;
                    break;
                case Action::Confirm: {
                    const std::string& key = rows[ui.kbRow][ui.kbCol];
                    if (key == "SHIFT") ui.kbShift = !ui.kbShift;
                    else if (key == "SPACE") ui.wifiPasswordBuf += ' ';
                    else if (key == "DEL") { if (!ui.wifiPasswordBuf.empty()) ui.wifiPasswordBuf.pop_back(); }
                    else if (key == "CONNECT") {
                        showToast(ui, hwCtl.connectWifi(hw, ui.wifiTargetSsid, ui.wifiPasswordBuf));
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
                        showToast(ui, hwCtl.setAirplaneMode(hw, !hw.net.airplaneMode));
                    } else if (ui.netMenuIndex == 1) {
                        showToast(ui, hwCtl.setWifiEnabled(hw, !hw.net.wifiEnabled));
                    } else if (ui.netMenuIndex == 2) {
                        showToast(ui, hwCtl.setBluetoothEnabled(hw, !hw.net.bluetoothEnabled));
                    } else if (ui.netMenuIndex == 3 && act == Action::Confirm) {
                        showToast(ui, hwCtl.scanWifiNetworks(hw));
                    } else if (ui.netMenuIndex == 4 && act == Action::Confirm) {
                        showToast(ui, hwCtl.disconnectWifi(hw));
                    } else if (ui.netMenuIndex >= 5 && act == Action::Confirm) {
                        int nIdx = ui.netMenuIndex - 5;
                        if (nIdx >= 0 && nIdx < static_cast<int>(hw.net.networks.size())) {
                            const auto& target = hw.net.networks[nIdx];
                            if (target.security.empty()) {
                                showToast(ui, hwCtl.connectWifi(hw, target.ssid, ""));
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
                    switch (ui.rgbMenuIndex) {
                        case 0: {
                            int m = (static_cast<int>(hw.rgb.mode) + dir + 5) % 5;
                            hw.rgb.mode = static_cast<RgbMode>(m);
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        }
                        case 1:
                            showToast(ui, hwCtl.applyRgbPreset(hw, hw.rgb.presetIndex + dir));
                            break;
                        case 2:
                            hw.rgb.brightness = std::clamp(hw.rgb.brightness + dir * 25, 0, 255);
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        case 3:
                            hw.rgb.r = std::clamp(hw.rgb.r + dir * 15, 0, 255);
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        case 4:
                            hw.rgb.g = std::clamp(hw.rgb.g + dir * 15, 0, 255);
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        case 5:
                            hw.rgb.b = std::clamp(hw.rgb.b + dir * 15, 0, 255);
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        case 6:
                            hw.rgb.dualTone = !hw.rgb.dualTone;
                            hw.rgb.lr = 157; hw.rgb.lg = 78; hw.rgb.lb = 221;
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        case 7:
                            hw.rgb.mode = RgbMode::Off;
                            hw.rgb.brightness = 0;
                            showToast(ui, hwCtl.applyRgb(hw));
                            break;
                        case 8:
                            showToast(ui, hwCtl.applyRgb(hw) + " [SAVED]");
                            break;
                    }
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
                            showToast(ui, hwCtl.toggleWebDrop(hw, !hw.webdropRunning), 4200);
                            break;
                        case 1:
                            if (act == Action::Confirm) {
                                showToast(ui, hwCtl.importRomsFromUsb(hw), 4200);
                                ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
                                ui.demoModeActive = (ui.totalScannedRoms == 0);
                                rebuildActiveGames();
                            }
                            break;
                        case 2:
                            if (act == Action::Confirm) {
                                showToast(ui, hwCtl.initRomDirectories(), 3200);
                            }
                            break;
                        case 3:
                            if (act == Action::Confirm) {
                                ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
                                ui.demoModeActive = (ui.totalScannedRoms == 0);
                                rebuildActiveGames();
                                showToast(ui, "Library Rescanned: " + std::to_string(ui.totalScannedRoms) + " physical ROM(s) linked");
                            }
                            break;
                        case 4:
                            if (act == Action::Confirm) {
                                hwCtl.pollNetwork(hw);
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
                        showToast(ui, hwCtl.setRpNovaScale(hw, nextScale));
                    } else if (ui.emuMgrIndex == 1) {
                        if (act == Action::Confirm) {
                            showToast(ui, hwCtl.applyRpNovaPresets(hw), 3500);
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

        // 6. ScarabOS OTA Update Detector & Stager Modal
        if (ui.quickView == QuickView::Updater) {
            constexpr int kUpdItems = 4;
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
                            showToast(ui, hwCtl.checkForUpdates(hw), 3800);
                            break;
                        case 1:
                            if (!hw.update.updateAvailable && hw.update.assetUrl.empty()) {
                                hwCtl.checkForUpdates(hw);
                            }
                            showToast(ui, hwCtl.downloadOtaUpdate(hw), 4500);
                            break;
                        case 2:
                            showToast(ui, hwCtl.triggerReboot(), 3500);
                            break;
                        case 3:
                            hwCtl.pollNetwork(hw);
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
            constexpr int kMenuItems = 16;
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
                        case 0:
                            hwCtl.pollNetwork(hw);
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
                                showToast(ui, hwCtl.checkForUpdates(hw), 3400);
                            }
                            break;
                        case 3:
                            hwCtl.pollNetwork(hw);
                            ui.netMenuIndex = 0;
                            ui.quickView = QuickView::Network;
                            break;
                        case 4:
                            ui.rgbMenuIndex = 0;
                            ui.quickView = QuickView::RgbLights;
                            break;
                        case 5:
                            ui.ctrlLive.leftTrail.clear();
                            ui.ctrlLive.rightTrail.clear();
                            ui.ctrlLive.testedMask = 0;
                            ui.ctrlLive.totalButtonsTested = 0;
                            ui.quickView = QuickView::ControllerTest;
                            break;
                        case 6: {
                            int p = (static_cast<int>(hw.powerProfile) + dir + 4) % 4;
                            showToast(ui, hwCtl.setPowerProfile(hw, static_cast<PowerProfile>(p)));
                            break;
                        }
                        case 7:
                            showToast(ui, hwCtl.setRefreshRate(hw, hw.refreshHz == 120 ? 60 : 120));
                            break;
                        case 8: {
                            int f = (static_cast<int>(hw.fanProfile) + dir + 4) % 4;
                            showToast(ui, hwCtl.setFanProfile(hw, static_cast<FanProfile>(f)));
                            break;
                        }
                        case 9:
                            showToast(ui, hwCtl.adjustBrightness(hw, dir * 10));
                            break;
                        case 10:
                            showToast(ui, hwCtl.adjustVolume(hw, dir * 10));
                            break;
                        case 11:
                            hw.amoledPureBlack = !hw.amoledPureBlack;
                            showToast(ui, hw.amoledPureBlack ? "AMOLED Pure Black #000000 Enabled" : "AMOLED Ambient Glow Enabled");
                            break;
                        case 12:
                            ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
                            ui.demoModeActive = (ui.totalScannedRoms == 0);
                            rebuildActiveGames();
                            showToast(ui, "Scan Complete: " + std::to_string(ui.totalScannedRoms) + " ROMs linked");
                            break;
                        case 13:
                            if (act == Action::Confirm) {
                                showToast(ui, hwCtl.switchToEmulationStation());
                                running = false;
                            }
                            break;
                        case 14:
                            if (act == Action::Confirm) {
                                showToast(ui, hwCtl.triggerSleep());
                                ui.quickView = QuickView::None;
                            }
                            break;
                        case 15:
                            if (act == Action::Left) showToast(ui, hwCtl.triggerReboot());
                            else if (act == Action::Right) showToast(ui, hwCtl.triggerShutdown());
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
                    ui.highlightedSystem = (ui.highlightedSystem - 4 + n) % n;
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
                    ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
                    rebuildActiveGames();
                    showToast(ui, "Rescanned /storage/roms: " + std::to_string(ui.totalScannedRoms) + " ROMs");
                    break;
                case Action::R3:
                    hw.amoledPureBlack = !hw.amoledPureBlack;
                    showToast(ui, "Scarab Amolith AMOLED Calibration Updated");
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
                        scanner.toggleFavorite(activeGames[ui.focusedGame].id);
                        activeGames[ui.focusedGame].isFavorite = !activeGames[ui.focusedGame].isFavorite;
                        showToast(ui, activeGames[ui.focusedGame].isFavorite ? "Pinned to Favorites *" : "Removed from Favorites");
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
                    hw.amoledPureBlack = !hw.amoledPureBlack;
                    showToast(ui, "Scarab Amolith AMOLED Calibration Updated");
                    break;
                case Action::X:
                    ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
                    rebuildActiveGames();
                    showToast(ui, "Rescanned Sector: " + std::to_string(activeGames.size()) + " titles");
                    break;
                default: break;
            }
        }
    };

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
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
                        case SDLK_ESCAPE: if (down) ui.quickView = QuickView::Main; break;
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
                Action act = Action::None;
                switch (ev.key.keysym.sym) {
                    case SDLK_UP: case SDLK_w: act = Action::Up; break;
                    case SDLK_DOWN: case SDLK_s: act = Action::Down; break;
                    case SDLK_LEFT: case SDLK_a: act = Action::Left; break;
                    case SDLK_RIGHT: case SDLK_d: act = Action::Right; break;
                    case SDLK_RETURN: case SDLK_SPACE: case SDLK_z: act = Action::Confirm; break;
                    case SDLK_ESCAPE: case SDLK_BACKSPACE: act = Action::Back; break;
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
                    case SDL_CONTROLLER_BUTTON_B: act = Action::Back; break;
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
        if (std::fabs(diff) > 0.005f) ui.carouselAnimIndex += diff * 0.22f;
        else ui.carouselAnimIndex = targetIdx;

        renderer.render(ui, systems, romsBySystem, activeGames, hw);

        static bool firstFrameDone = false;
        uint32_t now = SDL_GetTicks();
        if (!firstFrameDone) {
            firstFrameDone = true;
            hwCtl.poll(hw);
            lastHwPoll = now;
        } else if (now - lastHwPoll > 6000) {
            hwCtl.poll(hw);
            lastHwPoll = now;
        }
        SDL_Delay(8);
    }

    for (auto* c : controllers) SDL_GameControllerClose(c);
    SDL_DestroyRenderer(sdlRen);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
