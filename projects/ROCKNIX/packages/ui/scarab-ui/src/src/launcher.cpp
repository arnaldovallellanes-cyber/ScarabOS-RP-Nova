#include "launcher.hpp"

#include <cstdlib>
#include <sys/wait.h>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

namespace scarab {

namespace {

std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out += c;
        }
    }
    out += "'";
    return out;
}

} // namespace

const EmulatorSpec& EmulatorLauncher::resolveEmulator(const GameSystem& sys, const RomEntry& rom) {
    if (!rom.customEmulatorId.empty()) {
        for (const auto& e : sys.emulators) {
            if (e.id == rom.customEmulatorId) return e;
        }
    }
    int idx = sys.selectedEmulatorIdx;
    if (idx < 0 || idx >= static_cast<int>(sys.emulators.size())) idx = 0;
    return sys.emulators[idx];
}

std::string EmulatorLauncher::buildLaunchCommand(const GameSystem& sys, const RomEntry& rom) {
    const EmulatorSpec& emu = resolveEmulator(sys, rom);
    std::ostringstream cmd;

    if (emu.runner == "portmaster") {
        cmd << "/bin/bash " << shellQuote(rom.absolutePath);
    } else if (emu.runner == "direct") {
        cmd << shellQuote(emu.emuArg);
        if (!emu.coreArg.empty()) {
            cmd << " " << emu.coreArg;
        }
        cmd << " " << shellQuote(rom.absolutePath);
    } else {
        // Standard ROCKNIX runemu.sh pipeline:
        // /usr/bin/runemu.sh <rom> -P<system> --emulator=<emu> --core=<core>
        cmd << "/usr/bin/runemu.sh " << shellQuote(rom.absolutePath)
            << " -P" << shellQuote(sys.tag)
            << " --emulator=" << shellQuote(emu.emuArg)
            << " --core=" << shellQuote(emu.coreArg);
    }
    return cmd.str();
}

LaunchResult EmulatorLauncher::launch(const GameSystem& sys, const RomEntry& rom) {
    LaunchResult res;
    const EmulatorSpec& emu = resolveEmulator(sys, rom);

    std::error_code ec;
    if (!rom.isDemo && !fs::is_regular_file(rom.absolutePath, ec)) {
        return {false, "Game file missing or inaccessible"};
    }
    if (rom.isDemo) {
        res.ok = false;
        res.message = "Demo entry — place ROMs in /storage/roms/" + sys.romFolder +
                      " (Ready for " + emu.displayName + ")";
        return res;
    }

    if (emu.runner == "runemu" && !fs::exists("/usr/bin/runemu.sh")) {
        res.ok = false;
        res.message = "ROCKNIX /usr/bin/runemu.sh not present on this host";
        return res;
    }
    if (emu.runner == "direct" && !fs::exists(emu.emuArg)) {
        res.ok = false;
        res.message = "Emulator binary missing: " + emu.emuArg;
        return res;
    }

    std::string cmd = buildLaunchCommand(sys, rom);
    int rc = std::system(cmd.c_str());
    if (rc == 0) {
        res.ok = true;
        res.message = "Returned from " + emu.displayName;
    } else {
        res.ok = false;
        res.message = emu.displayName + " exited with code " + std::to_string(rc != -1 && WIFEXITED(rc) ? WEXITSTATUS(rc) : rc);
    }
    return res;
}

} // namespace scarab

