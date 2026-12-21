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
            case SortOrder::AlphabeticalAsc:
                return a.title < b.title;
            case SortOrder::AlphabeticalDesc:
                return a.title > b.title;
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

void showToast(UIState& ui, const std::string& msg, uint32_t durationMs = 2600) {
    ui.toastText = msg;
    ui.toastExpireTick = SDL_GetTicks() + durationMs;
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

    // Fallback state path on desktop dev machines where /storage is read-only/absent
    if (const char* home = std::getenv("HOME")) {
        if (statePath == "/storage/.config/scarab/state.ini" && std::string(home) != "/storage") {
            statePath = std::string(home) + "/.config/scarab/state.ini";
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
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

    SDL_Renderer* sdlRen = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!sdlRen) {
        sdlRen = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!sdlRen) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Logical 1280x960 4:3 coordinate space (Retroid Pocket Nova native)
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
    ui.highlightedSystem = 3; // Default focus on PlayStation 2 (ARMSX2 v3.0)
    ui.carouselAnimIndex = static_cast<float>(ui.highlightedSystem);
    ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
    ui.demoModeActive = (ui.totalScannedRoms == 0);

    if (startScreen == "gamelist") {
        ui.screen = ScreenMode::GameList;
    } else if (startScreen == "quickmenu") {
        ui.quickMenuOpen = true;
    }

    HardwareController hwCtl;
    HardwareStatus hw;
    hwCtl.poll(hw);

    // Open all connected SDL gamecontrollers
    std::vector<SDL_GameController*> controllers;
    auto openControllers = [&]() {
        for (auto* c : controllers) SDL_GameControllerClose(c);
        controllers.clear();
        int n = SDL_NumJoysticks();
        for (int i = 0; i < n; ++i) {
            if (SDL_IsGameController(i)) {
                if (auto* gc = SDL_GameControllerOpen(i)) {
                    controllers.push_back(gc);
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

    // Headless screenshot capture mode for verification
    if (!screenshotPath.empty()) {
        renderer.render(ui, systems, romsBySystem, activeGames, hw);
        bool ok = renderer.saveScreenshotBMP(screenshotPath);
        for (auto* c : controllers) SDL_GameControllerClose(c);
        SDL_DestroyRenderer(sdlRen);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return ok ? 0 : 2;
    }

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

    enum class Action { None, Up, Down, Left, Right, Confirm, Back, X, Y, L1, R1, L3, R3, Select, Start };

    bool running = true;
    uint32_t lastHwPoll = SDL_GetTicks();
    uint32_t lastAxisNav = 0;

    auto handleAction = [&](Action act) {
        if (act == Action::None) return;

        if (ui.quickMenuOpen) {
            constexpr int kMenuItems = 11;
            switch (act) {
                case Action::Up:
                    ui.quickMenuIndex = (ui.quickMenuIndex - 1 + kMenuItems) % kMenuItems;
                    break;
                case Action::Down:
                    ui.quickMenuIndex = (ui.quickMenuIndex + 1) % kMenuItems;
                    break;
                case Action::Back:
                case Action::Start:
                    ui.quickMenuOpen = false;
                    break;
                case Action::Left:
                case Action::Right:
                case Action::Confirm: {
                    int dir = (act == Action::Left) ? -1 : 1;
                    switch (ui.quickMenuIndex) {
                        case 0: {
                            int p = (static_cast<int>(hw.powerProfile) + dir + 4) % 4;
                            showToast(ui, hwCtl.setPowerProfile(hw, static_cast<PowerProfile>(p)));
                            break;
                        }
                        case 1:
                            showToast(ui, hwCtl.setRefreshRate(hw, hw.refreshHz == 120 ? 60 : 120));
                            break;
                        case 2: {
                            int f = (static_cast<int>(hw.fanProfile) + dir + 4) % 4;
                            showToast(ui, hwCtl.setFanProfile(hw, static_cast<FanProfile>(f)));
                            break;
                        }
                        case 3:
                            showToast(ui, hwCtl.adjustBrightness(hw, dir * 10));
                            break;
                        case 4:
                            showToast(ui, hwCtl.adjustVolume(hw, dir * 10));
                            break;
                        case 5:
                            cycleSystemEmulator(dir);
                            break;
                        case 6:
                            hw.amoledPureBlack = !hw.amoledPureBlack;
                            showToast(ui, hw.amoledPureBlack ? "AMOLED Pure Black #000000 Enabled" : "AMOLED Ambient Glow Enabled");
                            break;
                        case 7:
                            ui.totalScannedRoms = scanner.scanAll(systems, romsBySystem, true);
                            rebuildActiveGames();
                            showToast(ui, "Scan Complete: " + std::to_string(ui.totalScannedRoms) + " ROMs linked");
                            break;
                        case 8:
                            if (act == Action::Confirm) {
                                showToast(ui, hwCtl.switchToEmulationStation());
                                running = false;
                            }
                            break;
                        case 9:
                            if (act == Action::Confirm) {
                                showToast(ui, hwCtl.triggerSleep());
                                ui.quickMenuOpen = false;
                            }
                            break;
                        case 10:
                            if (act == Action::Left) {
                                showToast(ui, hwCtl.triggerReboot());
                            } else if (act == Action::Right) {
                                showToast(ui, hwCtl.triggerShutdown());
                            }
                            break;
                    }
                    break;
                }
                default:
                    break;
            }
            return;
        }

        // Global shortcuts
        if (act == Action::Start) {
            ui.quickMenuOpen = true;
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
                default:
                    break;
            }
        } else {
            // GameList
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
                default:
                    break;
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
                    case SDLK_F2: case SDLK_m: act = Action::Start; break; // RP Nova M1 button = F2
                    case SDLK_F3: act = Action::Select; break;             // RP Nova M2 button = F3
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

        // Smooth carousel animation (120fps responsive interpolation)
        float targetIdx = static_cast<float>(ui.highlightedSystem);
        float diff = targetIdx - ui.carouselAnimIndex;
        if (std::fabs(diff) > 0.005f) {
            ui.carouselAnimIndex += diff * 0.22f;
        } else {
            ui.carouselAnimIndex = targetIdx;
        }

        // Poll RP Nova hardware telemetry every 3 seconds
        uint32_t now = SDL_GetTicks();
        if (now - lastHwPoll > 3000) {
            hwCtl.poll(hw);
            lastHwPoll = now;
        }

        renderer.render(ui, systems, romsBySystem, activeGames, hw);
        SDL_Delay(8); // ~120 Hz cap when VSync is unavailable
    }

    for (auto* c : controllers) SDL_GameControllerClose(c);
    SDL_DestroyRenderer(sdlRen);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
