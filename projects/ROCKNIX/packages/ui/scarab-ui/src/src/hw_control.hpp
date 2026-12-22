#pragma once

#include "models.hpp"
#include <string>

namespace scarab {

class HardwareController {
public:
    void poll(HardwareStatus& status);
    void pollNetwork(HardwareStatus& status);

    std::string setPowerProfile(HardwareStatus& status, PowerProfile profile);
    std::string setFanProfile(HardwareStatus& status, FanProfile profile);
    std::string setRefreshRate(HardwareStatus& status, int hz);
    std::string adjustBrightness(HardwareStatus& status, int deltaPercent);
    std::string adjustVolume(HardwareStatus& status, int deltaPercent);

    // Network, Wi-Fi, Bluetooth & Airplane Mode
    std::string setAirplaneMode(HardwareStatus& status, bool enable);
    std::string setWifiEnabled(HardwareStatus& status, bool enable);
    std::string setBluetoothEnabled(HardwareStatus& status, bool enable);
    std::string scanWifiNetworks(HardwareStatus& status);
    std::string connectWifi(HardwareStatus& status, const std::string& ssid, const std::string& password);
    std::string disconnectWifi(HardwareStatus& status);

    // Retroid Pocket Nova RGB Joystick Lights
    std::string applyRgb(HardwareStatus& status);
    std::string applyRgbPreset(HardwareStatus& status, int presetIdx);

    std::string triggerSleep();
    std::string triggerReboot();
    std::string triggerShutdown();
    std::string switchToEmulationStation();

    static const char* powerProfileName(PowerProfile p);
    static const char* fanProfileName(FanProfile f);
    static const char* rgbModeName(RgbMode m);
    static const char* rgbPresetName(int idx);
    static int rgbPresetCount();

private:
    bool runHwCtl(const std::string& args) const;
    std::string runHwCtlOutput(const std::string& args) const;
};

} // namespace scarab
