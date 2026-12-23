#include "scanner.hpp"
#include "systems_catalog.hpp"
#include "launcher.hpp"
#include "hw_control.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>

using namespace scarab;
namespace fs = std::filesystem;

int main() {
    char tmp[] = "/tmp/scarab-tests-XXXXXX";
    if (!mkdtemp(tmp)) return 1;
    fs::path root(tmp);
    fs::create_directories(root / "psx");
    fs::create_directories(root / "ps2");
    std::ofstream(root / "psx/Disc.cue") << " FILE \"Game Track.bin\" BINARY\nFILE Track2.bin BINARY\n";
    std::ofstream(root / "psx/Game Track.bin").put('1');
    std::ofstream(root / "psx/Track2.bin").put('2');
    std::ofstream(root / "psx/Standalone.bin").put('3');
    std::ofstream(root / "ps2/Game.iso").put('4');
    std::ofstream(root / "ps2/gamelist.xml")
        << "<gameList><game><path>./Game.iso</path><name>Game</name>"
           "<favorite>true</favorite><playcount>3</playcount></game></gameList>";
    auto systems = buildDefaultSystemsCatalog();
    std::map<std::string, std::vector<RomEntry>> games;
    assert(systems.size() == 24);
    const auto state = (root / "state.ini").string();
    RomScanner scanner(root.string(), state);
    assert(scanner.scanAll(systems, games, false) == 3);
    assert(games.at("psx").size() == 2);
    for (const auto& game : games.at("psx"))
        assert(game.fileName == "Disc.cue" || game.fileName == "Standalone.bin");
    const auto game = games.at("ps2").at(0);
    assert(game.isFavorite && game.playCount == 3);
    assert(!scanner.state().pureBlack);
    assert(scanner.setPureBlack(true));
    assert(scanner.setFavorite(game.id, false));
    assert(scanner.incrementPlayCount(game.id));
    RomScanner reload(root.string(), state);
    reload.loadState();
    assert(reload.state().pureBlack);
    assert(reload.setPureBlack(false));
    reload.scanAll(systems, games, false);
    assert(!games.at("ps2")[0].isFavorite && games.at("ps2")[0].playCount == 4);
    assert(reload.setFavorite(game.id, true));
    scanner.loadState();
    assert(scanner.state().favorites.count(game.id));
    assert(!scanner.state().pureBlack);
    assert(!fs::exists(state + ".tmp"));
    RomScanner unwritable(root.string(), (root / "ps2/Game.iso/state").string());
    assert(!unwritable.setFavorite(game.id, true));
    assert(unwritable.state().favorites.empty());
    fs::remove(game.absolutePath);
    assert(!EmulatorLauncher::launch(systems.at(3), game).ok);
    auto rgbPath = root / "rgb.conf";
    RgbState rgb;
    std::ofstream(rgbPath) << "RGB_MODE=\"neon\"\nRGB_BRIGHTNESS=\"151\"\n"
        "RGB_R=\"7\"\nRGB_G=\"8\"\nRGB_B=\"9\"\nRGB_LR=\"10\"\nRGB_LG=\"11\"\nRGB_LB=\"12\"\n";
    assert(HardwareController::loadRgb(rgb, rgbPath.string()));
    assert(rgb.dualTone && rgb.lr == 10 && rgb.mode == RgbMode::NeonFlow && rgb.brightness == 151);
    std::ofstream(rgbPath) << "RGB_MODE=\"static\"\nRGB_G=\"999\"\n";
    assert(!HardwareController::loadRgb(rgb, rgbPath.string()));
    assert(rgb.mode == RgbMode::NeonFlow && rgb.g == 8);
    for (int t = 0; t < 120; ++t) {
        const auto l = flowColor(t, true), r = flowColor(t+60, false);
        assert(l.r == r.r && l.g == r.g && l.b == 255 && r.b == 255);
    }
    assert(flowColor(32, false).r == 88 && flowColor(32, true).g == 132);
    HardwareController ctl;
    HardwareStatus h;
    if (!fs::exists("/usr/bin/scarab-hwctl")) {
        assert(ctl.toggleWebDrop(h, true).find("LIVE") == std::string::npos);
        assert(!h.webdropRunning);
        assert(ctl.initRomDirectories().find("verified") == std::string::npos);
        h.update.updateAvailable = true;
        ctl.checkForUpdates(h);
        assert(!h.update.updateAvailable);
    }
    std::ofstream(root / "ps2/Game.iso").put('4');
    auto shared = root / "internal";
    fs::create_directories(shared / "ROMs/ps2");
    fs::create_directories(shared / "ROMs/ports");
    std::ofstream(shared / "ROMs/ps2/Game.iso").put('5');
    std::ofstream(shared / "ROMs/ports/skip.sh").put('6');
    fs::create_directory_symlink(shared / "ROMs", shared / "roms");
    setenv("SCARAB_INTERNAL_ROOT", shared.c_str(), 1);
    RomScanner prefs(root.string(), (root / "prefs").string());
    assert(prefs.scanAll(systems, games, false) == 3);
    LibraryOptions options;
    options.fontPercent = 120;
    options.internal = true;
    options.hidden = {"switch/eden-sa", "wiiu"};
    assert(prefs.setOptions(options));
    prefs.loadState();
    assert(prefs.state().options.fontPercent == 120 && prefs.state().options.internal);
    auto visible = RomScanner::visibleSystems(prefs.state().options);
    assert(visible.size() == 23 && visible.front().emulators.size() == 1);
    assert(visible.front().emulators.front().id == "eden-cli");
    assert(prefs.scanAll(visible, games, false) == 4 && prefs.internalCount == 1);
    assert(games.at("ps2").size() == 2 && games.at("ps2")[0].id != games.at("ps2")[1].id);
    auto custom = shared / "Download/Retro Library";
    fs::create_directories(custom);
    std::ofstream(custom / "Custom.ISO").put('7');
    fs::create_directory_symlink(root / "ps2",shared / "Escape");
    assert(RomScanner::sharedFolders(shared.string()).size()==2);
    assert(RomScanner::sharedFolders((shared / "Escape").string()).empty());
    options.folders["ps2"] = custom.string();
    assert(prefs.setOptions(options));
    prefs.loadState();
    assert(prefs.state().options.folders.at("ps2") == custom.string());
    assert(prefs.scanAll(visible,games,false)==5 && prefs.internalCount==2 && prefs.sharedMounted);
    options.buttons = "1123456789";
    assert(!prefs.setOptions(options));
    options.buttons = "0123456789";
    fs::remove_all(custom);
    assert(prefs.scanAll(visible,games,false)==4 && prefs.folderMissing);
    for (auto& sys : systems) options.hidden.insert(sys.tag);
    assert(!prefs.setOptions(options));
    fs::remove_all(shared);
    assert(prefs.scanAll(visible, games, false) == 3 && !prefs.internalAvailable);
    fs::remove_all(root);
    std::cout << "Library and controller checks passed\n";
}
