#pragma once

#include "models.hpp"
#include <string>

namespace scarab {

class HardwareController {
public:
    void poll(HardwareStatus& status);

    std::string setPowerProfile(HardwareStatus& status, PowerProfile profile);
    std::string setFanProfile(HardwareStatus& status, FanProfile profile);
    std::string setRefreshRate(HardwareStatus& status, int hz);
    std::string adjustBrightness(HardwareStatus& status, int deltaPercent);
    std::string adjustVolume(HardwareStatus& status, int deltaPercent);
    std::string triggerSleep();
    std::string triggerReboot();
    std::string triggerShutdown();
    std::string switchToEmulationStation();

    static const char* powerProfileName(PowerProfile p);
    static const char* fanProfileName(FanProfile f);

private:
    bool runHwCtl(const std::string& args) const;
};

} // namespace scarab
