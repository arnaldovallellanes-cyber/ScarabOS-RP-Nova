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
    fs::remove_all(root);
    std::cout << "Library and controller checks passed\n";
}
