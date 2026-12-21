#include "hw_control.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace scarab {

namespace {

std::string readFileFirstLine(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return "";
    std::string line;
    std::getline(in, line);
    // Strip null bytes from device-tree strings
    line.erase(std::remove(line.begin(), line.end(), '\0'), line.end());
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
    }
    return line;
}

} // namespace

void HardwareController::poll(HardwareStatus& status) {
    // 1. Device model from DT
    std::string dtModel = readFileFirstLine("/proc/device-tree/model");
    if (!dtModel.empty()) {
        status.deviceModel = dtModel;
    }

    // 2. OS Version
    std::ifstream osr("/etc/os-release");
    if (osr.is_open()) {
        std::string line;
        while (std::getline(osr, line)) {
            if (line.rfind("PRETTY_NAME=", 0) == 0) {
                std::string val = line.substr(12);
                val.erase(std::remove(val.begin(), val.end(), '"'), val.end());
                if (val.find("Scarab") != std::string::npos || val.find("ROCKNIX") != std::string::npos) {
                    status.osVersion = val;
                }
                break;
            }
        }
    }

    // 3. Battery
    const char* batPaths[] = {
        "/sys/class/power_supply/battery",
        "/sys/class/power_supply/BAT0",
        "/sys/class/power_supply/qcom-battmgr-bat"
    };
    for (const char* bp : batPaths) {
        std::string cap = readFileFirstLine(std::string(bp) + "/capacity");
        if (!cap.empty()) {
            try { status.batteryPercent = std::clamp(std::stoi(cap), 0, 100); } catch (...) {}
            std::string st = readFileFirstLine(std::string(bp) + "/status");
            status.batteryCharging = (st == "Charging" || st == "Full");
            break;
        }
    }

    // 4. Thermal
    for (int z = 0; z < 16; ++z) {
        std::string p = "/sys/class/thermal/thermal_zone" + std::to_string(z) + "/temp";
        std::string t = readFileFirstLine(p);
        if (!t.empty()) {
            try {
                int val = std::stoi(t);
                int c = (val > 1000) ? (val / 1000) : val;
                if (c > 15 && c < 110) {
                    status.tempCelsius = c;
                    break;
                }
            } catch (...) {}
        }
    }

    // 5. Brightness
    if (fs::exists("/sys/class/backlight")) {
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator("/sys/class/backlight", ec)) {
            std::string cur = readFileFirstLine((entry.path() / "brightness").string());
            std::string mx = readFileFirstLine((entry.path() / "max_brightness").string());
            if (!cur.empty() && !mx.empty()) {
                try {
                    int c = std::stoi(cur);
                    int m = std::max(1, std::stoi(mx));
                    status.brightnessPercent = std::clamp((c * 100) / m, 5, 100);
                } catch (...) {}
                break;
            }
        }
    }
}

bool HardwareController::runHwCtl(const std::string& args) const {
    if (!fs::exists("/usr/bin/scarab-hwctl")) {
        return false;
    }
    std::string cmd = "/usr/bin/scarab-hwctl " + args + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
}

std::string HardwareController::setPowerProfile(HardwareStatus& status, PowerProfile profile) {
    status.powerProfile = profile;
    const char* arg = "performance";
    switch (profile) {
        case PowerProfile::Eco: arg = "eco"; break;
        case PowerProfile::Balanced: arg = "balanced"; break;
        case PowerProfile::Performance: arg = "performance"; break;
        case PowerProfile::Overdrive: arg = "overdrive"; break;
    }
    runHwCtl(std::string("power ") + arg);
    return std::string("SM8550 Profile: ") + powerProfileName(profile);
}

std::string HardwareController::setFanProfile(HardwareStatus& status, FanProfile profile) {
    status.fanProfile = profile;
    const char* arg = "auto";
    switch (profile) {
        case FanProfile::Auto: arg = "auto"; break;
        case FanProfile::Quiet: arg = "quiet"; break;
        case FanProfile::Cool: arg = "cool"; break;
        case FanProfile::Max: arg = "max"; break;
    }
    runHwCtl(std::string("fan ") + arg);
    return std::string("Active Fan: ") + fanProfileName(profile);
}

std::string HardwareController::setRefreshRate(HardwareStatus& status, int hz) {
    status.refreshHz = (hz == 60) ? 60 : 120;
    runHwCtl("refresh " + std::to_string(status.refreshHz));
    return "AMOLED Refresh: " + std::to_string(status.refreshHz) + "Hz";
}

std::string HardwareController::adjustBrightness(HardwareStatus& status, int deltaPercent) {
    status.brightnessPercent = std::clamp(status.brightnessPercent + deltaPercent, 10, 100);
    runHwCtl("brightness " + std::to_string(status.brightnessPercent));
    return "Brightness: " + std::to_string(status.brightnessPercent) + "%";
}

std::string HardwareController::adjustVolume(HardwareStatus& status, int deltaPercent) {
    status.volumePercent = std::clamp(status.volumePercent + deltaPercent, 0, 100);
    runHwCtl("volume " + std::to_string(status.volumePercent));
    return "Volume: " + std::to_string(status.volumePercent) + "%";
}

std::string HardwareController::triggerSleep() {
    runHwCtl("sleep");
    return "Entering SM8550 Deep Sleep...";
}

std::string HardwareController::triggerReboot() {
    runHwCtl("reboot");
    return "Rebooting ScarabOS...";
}

std::string HardwareController::triggerShutdown() {
    runHwCtl("shutdown");
    return "Powering off Retroid Pocket Nova...";
}

std::string HardwareController::switchToEmulationStation() {
    runHwCtl("frontend es");
    return "Switching default frontend to EmulationStation...";
}

const char* HardwareController::powerProfileName(PowerProfile p) {
    switch (p) {
        case PowerProfile::Eco: return "ECO (BATTERY)";
        case PowerProfile::Balanced: return "BALANCED";
        case PowerProfile::Performance: return "PERFORMANCE";
        case PowerProfile::Overdrive: return "OVERDRIVE 3.2GHz";
    }
    return "BALANCED";
}

const char* HardwareController::fanProfileName(FanProfile f) {
    switch (f) {
        case FanProfile::Auto: return "AUTO CURVE";
        case FanProfile::Quiet: return "QUIET";
        case FanProfile::Cool: return "COOL";
        case FanProfile::Max: return "TURBO MAX";
    }
    return "AUTO CURVE";
}

} // namespace scarab
