#pragma once

#include "models.hpp"
#include <string>

namespace scarab {

class EmulatorLauncher {
public:
    static const EmulatorSpec& resolveEmulator(const GameSystem& sys, const RomEntry& rom);
    static std::string buildLaunchCommand(const GameSystem& sys, const RomEntry& rom);
    static LaunchResult launch(const GameSystem& sys, const RomEntry& rom);
};

} // namespace scarab
