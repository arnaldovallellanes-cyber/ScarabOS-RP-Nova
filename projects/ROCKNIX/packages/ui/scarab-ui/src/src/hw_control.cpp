#include "hw_control.hpp"

#include <algorithm>
#include <cstdio>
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
    line.erase(std::remove(line.begin(), line.end(), '\0'), line.end());
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
    }
    return line;
}

std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

struct RgbPresetDef {
    const char* name;
    int r, g, b;
    int lr, lg, lb;
    bool dual;
};

constexpr RgbPresetDef kRgbPresets[] = {
    {"SCARAB NEON PURPLE", 157,  78, 221, 157,  78, 221, false},
    {"CYBER CYAN",           0, 229, 255,   0, 229, 255, false},
    {"DUAL AMOLITH (P/C)",   0, 229, 255, 157,  78, 221, true},
    {"PLAYSTATION BLUE",    36, 114, 255,  36, 114, 255, false},
    {"CRIMSON NOVA",       230,  20,  45, 230,  20,  45, false},
    {"EMERALD MATRIX",      44, 215, 112,  44, 215, 112, false},
    {"SOLAR GOLD",         255, 183,   3, 255, 183,   3, false},
    {"ICE WHITE",          240, 244, 255, 240, 244, 255, false},
};

} // namespace

void HardwareController::poll(HardwareStatus& status) {
    std::string dtModel = readFileFirstLine("/proc/device-tree/model");
    if (!dtModel.empty()) status.deviceModel = dtModel;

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

    for (int z = 0; z < 16; ++z) {
        std::string t = readFileFirstLine("/sys/class/thermal/thermal_zone" + std::to_string(z) + "/temp");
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

    pollNetwork(status);

    // Sync WebDrop status if running on RP Nova
    if (fs::exists("/usr/bin/scarab-hwctl")) {
        std::string wd = runHwCtlOutput("roms webdrop-status");
        status.webdropRunning = (wd.find("RUNNING") != std::string::npos);
    }


}

void HardwareController::pollNetwork(HardwareStatus& status) {
    std::string out = runHwCtlOutput("net status");
    status.net.known = out.find("WIFI=") != std::string::npos;
    if (!status.net.known) return;

    std::istringstream iss(out);
    std::string line;
    while (std::getline(iss, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();

        if (k == "AIRPLANE") status.net.airplaneMode = (v == "1");
        else if (k == "WIFI") status.net.wifiEnabled = (v == "1");
        else if (k == "BT") status.net.bluetoothEnabled = (v == "1");
        else if (k == "SSID") status.net.activeSsid = v;
        else if (k == "IP") status.net.ipAddress = v.empty() ? "Offline" : v;
        else if (k == "SIGNAL") {
            try { status.net.signalPercent = std::clamp(std::stoi(v), 0, 100); } catch (...) {}
        }
    }
}

bool HardwareController::runHwCtl(const std::string& args) const {
    if (!fs::exists("/usr/bin/scarab-hwctl")) return false;
    int sec = (args.rfind("net connect", 0) == 0) ? 20 : 5;
    std::string cmd = "timeout " + std::to_string(sec) + " /usr/bin/scarab-hwctl " + args + " </dev/null >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
}

std::string HardwareController::runHwCtlOutput(const std::string& args) const {
    if (!fs::exists("/usr/bin/scarab-hwctl")) return "";
    int sec = 4;
    if (args == "net status") sec = 8;
    else if (args.rfind("roms import-usb", 0) == 0) sec = 180;
    else if (args.rfind("update check", 0) == 0 || args.rfind("net scan", 0) == 0) sec = 12;
    std::string cmd = "timeout " + std::to_string(sec) + " /usr/bin/scarab-hwctl " + args + " </dev/null 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    std::string result;
    char buf[256];
    while (fgets(buf, sizeof(buf), pipe) != nullptr) {
        result += buf;
    }
    if (pclose(pipe) != 0) return {};
    return result;
}

std::string HardwareController::setPowerProfile(HardwareStatus& status, PowerProfile profile) {
    const auto previous = status;
    status.powerProfile = profile;
    const char* arg = "performance";
    switch (profile) {
        case PowerProfile::Eco: arg = "eco"; break;
        case PowerProfile::Balanced: arg = "balanced"; break;
        case PowerProfile::Performance: arg = "performance"; break;
        case PowerProfile::Overdrive: arg = "overdrive"; break;
    }
    if (!runHwCtl(std::string("power ") + arg)) {
        status = previous;
        return "Hardware command failed";
    }
    return std::string("SM8550 Profile: ") + powerProfileName(profile);
}

std::string HardwareController::setFanProfile(HardwareStatus& status, FanProfile profile) {
    const auto previous = status;
    status.fanProfile = profile;
    const char* arg = "auto";
    switch (profile) {
        case FanProfile::Auto: arg = "auto"; break;
        case FanProfile::Quiet: arg = "quiet"; break;
        case FanProfile::Cool: arg = "cool"; break;
        case FanProfile::Max: arg = "max"; break;
    }
    if (!runHwCtl(std::string("fan ") + arg)) {
        status = previous;
        return "Hardware command failed";
    }
    return std::string("Active Fan: ") + fanProfileName(profile);
}

std::string HardwareController::setRefreshRate(HardwareStatus& status, int hz) {
    const auto previous = status;
    status.refreshHz = (hz == 60) ? 60 : 120;
    if (!runHwCtl("refresh " + std::to_string(status.refreshHz))) {
        status = previous;
        return "Hardware command failed";
    }
    return "AMOLED Refresh: " + std::to_string(status.refreshHz) + "Hz";
}

std::string HardwareController::adjustBrightness(HardwareStatus& status, int deltaPercent) {
    const auto previous = status;
    status.brightnessPercent = std::clamp(status.brightnessPercent + deltaPercent, 10, 100);
    if (!runHwCtl("brightness " + std::to_string(status.brightnessPercent))) {
        status = previous;
        return "Hardware command failed";
    }
    return "Brightness: " + std::to_string(status.brightnessPercent) + "%";
}

std::string HardwareController::adjustVolume(HardwareStatus& status, int deltaPercent) {
    const auto previous = status;
    status.volumePercent = std::clamp(status.volumePercent + deltaPercent, 0, 100);
    if (!runHwCtl("volume " + std::to_string(status.volumePercent))) {
        status = previous;
        return "Hardware command failed";
    }
    return "Volume: " + std::to_string(status.volumePercent) + "%";
}

std::string HardwareController::setAirplaneMode(HardwareStatus& status, bool enable) {
    const auto previous = status;
    status.net.airplaneMode = enable;
    if (enable) {
        status.net.wifiEnabled = false;
        status.net.bluetoothEnabled = false;
        status.net.activeSsid.clear();
        status.net.ipAddress = "Airplane Mode";
    } else {
        status.net.wifiEnabled = true;
    }
    if (!runHwCtl(std::string("net airplane ") + (enable ? "on" : "off"))) {
        status = previous;
        return "Hardware command failed";
    }
    pollNetwork(status);
    if (!status.net.known || status.net.airplaneMode != enable)
        return "Radio state could not be confirmed";
    return enable ? "Airplane Mode ON (All Radios Blocked)" : "Airplane Mode OFF (Radios Restored)";
}

std::string HardwareController::setWifiEnabled(HardwareStatus& status, bool enable) {
    const auto previous = status;
    status.net.wifiEnabled = enable;
    if (enable) status.net.airplaneMode = false;
    else {
        status.net.activeSsid.clear();
        status.net.ipAddress = "Wi-Fi Off";
    }
    if (!runHwCtl(std::string("net wifi ") + (enable ? "on" : "off"))) {
        status = previous;
        return "Hardware command failed";
    }
    pollNetwork(status);
    if (!status.net.known || status.net.wifiEnabled != enable)
        return "Radio state could not be confirmed";
    return enable ? "Wi-Fi Radio ON" : "Wi-Fi Radio OFF";
}

std::string HardwareController::setBluetoothEnabled(HardwareStatus& status, bool enable) {
    const auto previous = status;
    status.net.bluetoothEnabled = enable;
    if (enable) status.net.airplaneMode = false;
    if (!runHwCtl(std::string("net bt ") + (enable ? "on" : "off"))) {
        status = previous;
        return "Hardware command failed";
    }
    pollNetwork(status);
    if (!status.net.known || status.net.bluetoothEnabled != enable)
        return "Radio state could not be confirmed";
    return enable ? "Bluetooth ON" : "Bluetooth OFF";
}

std::string HardwareController::scanWifiNetworks(HardwareStatus& status) {
    if (status.net.airplaneMode || !status.net.wifiEnabled) {
        return "Enable Wi-Fi (disable Airplane Mode) before scanning";
    }
    status.net.networks.clear();
    std::string out = runHwCtlOutput("net scan");
    if (out.empty()) {
        return "Wi-Fi scan unavailable or no networks found";
    }

    std::istringstream iss(out);
    std::string line;
    while (std::getline(iss, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty()) continue;
        // Format: INUSE|SIGNAL|SECURITY|SSID
        auto p1 = line.find('|');
        auto p2 = (p1 == std::string::npos) ? std::string::npos : line.find('|', p1 + 1);
        auto p3 = (p2 == std::string::npos) ? std::string::npos : line.find('|', p2 + 1);
        if (p3 == std::string::npos) continue;

        WifiNetwork w;
        w.connected = (line.substr(0, p1) == "*");
        try { w.signal = std::clamp(std::stoi(line.substr(p1 + 1, p2 - p1 - 1)), 0, 100); } catch (...) {}
        w.security = line.substr(p2 + 1, p3 - p2 - 1);
        w.ssid = line.substr(p3 + 1);
        if (!w.ssid.empty()) status.net.networks.push_back(std::move(w));
    }
    return "Found " + std::to_string(status.net.networks.size()) + " Wi-Fi networks";
}

std::string HardwareController::connectWifi(HardwareStatus& status, const std::string& ssid, const std::string& password) {
    if (ssid.empty()) return "Invalid Wi-Fi SSID";
    std::string args = "net connect " + shellQuote(ssid);
    if (!password.empty()) args += " " + shellQuote(password);
    bool ok = runHwCtl(args);
    pollNetwork(status);
    if (ok && status.net.known && status.net.activeSsid == ssid) {
        status.net.activeSsid = ssid;
        return "Connected to " + ssid;
    }
    return "Failed to connect to " + ssid + " (check password)";
}

std::string HardwareController::disconnectWifi(HardwareStatus& status) {
    if (!runHwCtl("net disconnect")) return "Hardware command failed";
    status.net.activeSsid.clear();
    status.net.ipAddress = "Offline";
    pollNetwork(status);
    return "Wi-Fi Disconnected";
}

bool HardwareController::loadRgb(RgbState& target, const std::string& path) {
    std::ifstream file(path);
    if (!file) return false;
    RgbState parsed;
    std::string line;
    unsigned mask = 0;
    while (std::getline(file, line)) {
        auto split = line.find('=');
        if (split == std::string::npos) continue;
        const auto key = line.substr(0, split);
        auto value = line.substr(split + 1);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            value = value.substr(1, value.size() - 2);
        if (key == "RGB_MODE") {
            if (value == "static") parsed.mode = RgbMode::Static;
            else if (value == "off") parsed.mode = RgbMode::Off;
            else if (value == "breathing") parsed.mode = RgbMode::Breathing;
            else if (value == "battery") parsed.mode = RgbMode::Battery;
            else if (value == "rainbow") parsed.mode = RgbMode::Rainbow;
            else if (value == "neon") parsed.mode = RgbMode::NeonFlow;
            else return false;
            mask |= 1;
            continue;
        }
        const char* fields[] = {"RGB_BRIGHTNESS","RGB_R","RGB_G","RGB_B","RGB_LR","RGB_LG","RGB_LB"};
        int* channels[] = {&parsed.brightness,&parsed.r,&parsed.g,&parsed.b,&parsed.lr,&parsed.lg,&parsed.lb};
        for (int i = 0; i < 7; ++i) {
            if (key != fields[i]) continue;
            if (value.empty() || value.size() > 3 || value.find_first_not_of("0123456789") != std::string::npos)
                return false;
            int v = std::stoi(value);
            if (v > 255) return false;
            *channels[i] = v;
            mask |= 2u << i;
        }
    }
    if (mask != 255) return false;
    parsed.dualTone = parsed.r != parsed.lr || parsed.g != parsed.lg || parsed.b != parsed.lb;
    parsed.presetIndex = -1;
    for (int i = 0; i < rgbPresetCount(); ++i) {
        const auto& p = kRgbPresets[i];
        if (parsed.r == p.r && parsed.g == p.g && parsed.b == p.b &&
            parsed.lr == p.lr && parsed.lg == p.lg && parsed.lb == p.lb) parsed.presetIndex = i;
    }
    target = parsed;
    return true;
}

std::string HardwareController::applyRgb(HardwareStatus& status) {
    const auto& rgb = status.rgb;
    const char* modeArg = "static";
    switch (rgb.mode) {
        case RgbMode::Static: modeArg = "static"; break;
        case RgbMode::Breathing: modeArg = "breathing"; break;
        case RgbMode::Rainbow: modeArg = "rainbow"; break;
        case RgbMode::Battery: modeArg = "battery"; break;
        case RgbMode::NeonFlow: modeArg = "neon"; break;
        case RgbMode::Count: return "Hardware command failed";
        case RgbMode::Off: modeArg = "off"; break;
    }
    int lr = rgb.dualTone ? rgb.lr : rgb.r;
    int lg = rgb.dualTone ? rgb.lg : rgb.g;
    int lb = rgb.dualTone ? rgb.lb : rgb.b;
    std::ostringstream oss;
    oss << "rgb " << modeArg << " " << rgb.brightness << " "
        << rgb.r << " " << rgb.g << " " << rgb.b << " "
        << lr << " " << lg << " " << lb;
    if (!runHwCtl(oss.str())) return "Hardware command failed";
    return std::string("RP Nova RGB: ") + rgbModeName(rgb.mode) + " (" + std::to_string((rgb.brightness * 100) / 255) + "%)";
}

std::string HardwareController::applyRgbPreset(HardwareStatus& status, int presetIdx) {
    int count = rgbPresetCount();
    int idx = ((presetIdx % count) + count) % count;
    const auto& p = kRgbPresets[idx];
    status.rgb.presetIndex = idx;
    status.rgb.r = p.r;
    status.rgb.g = p.g;
    status.rgb.b = p.b;
    status.rgb.lr = p.lr;
    status.rgb.lg = p.lg;
    status.rgb.lb = p.lb;
    status.rgb.dualTone = p.dual;
    if (status.rgb.mode == RgbMode::Off) status.rgb.mode = RgbMode::Static;
    return applyRgb(status);
}

std::string HardwareController::toggleWebDrop(HardwareStatus& status, bool enable) {
    std::string out = runHwCtlOutput(std::string("roms webdrop ") + (enable ? "on" : "off"));
    if (out != (enable ? "RUNNING\n" : "STOPPED\n") ||
        runHwCtlOutput("roms webdrop-status") != out)
        return "WebDrop state could not be confirmed";
    status.webdropRunning = enable;
    if (enable) {
        std::string ip = (status.net.ipAddress.empty() || status.net.ipAddress == "Offline")
            ? "<RP-NOVA-IP>" : status.net.ipAddress;
        status.lastImportSummary = "WebDrop LIVE at http://" + ip + ":8080";
        return status.lastImportSummary;
    }
    status.lastImportSummary = "WebDrop transfer server stopped";
    return status.lastImportSummary;
}

std::string HardwareController::importRomsFromUsb(HardwareStatus& status) {
    std::string out = runHwCtlOutput("roms import-usb");
    if (out.find("NO_USB") != std::string::npos) {
        status.lastImportSummary = "No USB / external drive mounted in /media";
        return status.lastImportSummary;
    }
    auto pos = out.find("IMPORTED=");
    if (pos != std::string::npos) {
        std::string count = out.substr(pos + 9);
        while (!count.empty() && (count.back() == '\n' || count.back() == '\r')) count.pop_back();
        status.lastImportSummary = "USB Auto-Import complete: " + count + " new ROM(s) copied!";
        return status.lastImportSummary;
    }
    if (!fs::exists("/usr/bin/scarab-hwctl")) {
        status.lastImportSummary = "Preview Mode: Plug USB drive into RP Nova to auto-import ROMs";
        return status.lastImportSummary;
    }
    status.lastImportSummary = "USB import failed or timed out";
    return status.lastImportSummary;
}

std::string HardwareController::initRomDirectories() {
    if (!runHwCtl("roms init-dirs")) return "Unable to initialize ROM directories";
    return "All 24 system & BIOS folders verified under /storage/roms";
}

std::string HardwareController::setRpNovaScale(HardwareStatus& status, int scale) {
    const auto previous = status;
    status.rpNovaScale = std::clamp(scale, 1, 4);
    if (!runHwCtl("emu scale " + std::to_string(status.rpNovaScale))) {
        status = previous;
        return "Hardware command failed";
    }
    return "RP Nova 4:3 Internal Resolution: " + std::to_string(status.rpNovaScale) + "x";
}

std::string HardwareController::applyRpNovaPresets(HardwareStatus& status) {
    if (!runHwCtl("emu apply-presets")) return "Hardware command failed";
    return "Applied RP Nova " + std::to_string(status.rpNovaScale) + "x Vulkan 4:3 Presets";
}

bool HardwareController::isEmulatorInstalled(const std::string& emuId) const {
    if (emuId == "eden-cli") return fs::exists("/usr/bin/eden-cli");
    if (emuId.find("eden") != std::string::npos) {
        return fs::exists("/usr/bin/start_eden.sh") && (fs::exists("/usr/bin/eden") || fs::exists("/usr/bin/eden-cli") ||
               fs::exists("/storage/applications/eden.AppImage") ||
               fs::exists("/storage/roms/bios/switch/eden.AppImage"));
    }
    if (emuId.find("armsx2") != std::string::npos) {
        return fs::exists("/usr/share/armsx2-sa/armsx2-sdl") || fs::exists("/usr/share/armsx2-sa/armsx2-qt");
    }
    if (emuId.find("duckstation") != std::string::npos) return fs::exists("/usr/bin/duckstation-sa");
    if (emuId.find("dolphin") != std::string::npos) return fs::exists("/usr/bin/dolphin-emu") || fs::exists("/usr/bin/dolphin-emu-nogui");
    if (emuId.find("azahar") != std::string::npos) return fs::exists("/usr/bin/azahar");
    if (emuId.find("gopher64") != std::string::npos) return fs::exists("/usr/bin/gopher64");
    if (emuId.find("cemu") != std::string::npos) return fs::exists("/usr/bin/Cemu") || fs::exists("/usr/bin/cemu");
    if (emuId.find("rpcs3") != std::string::npos) return fs::exists("/usr/bin/rpcs3");
    if (emuId.find("xemu") != std::string::npos) return fs::exists("/usr/bin/xemu");
    if (emuId.find("ppsspp") != std::string::npos) return fs::exists("/usr/bin/PPSSPPSDL") || fs::exists("/usr/bin/ppsspp-sa");
    if (emuId.find("flycast") != std::string::npos) return fs::exists("/usr/bin/flycast");
    if (emuId.find("melonds") != std::string::npos) return fs::exists("/usr/bin/melonDS");
    if (emuId == "portmaster") return fs::exists("/bin/bash");
    return fs::exists("/usr/bin/retroarch") && fs::exists("/usr/bin/runemu.sh");
}

std::string HardwareController::checkForUpdates(HardwareStatus& status) {
    status.update = UpdateState{};
    std::string out = runHwCtlOutput("update check");
    if (out.empty()) {
        status.update.status = "UNAVAILABLE";
        return "Release check unavailable";
    }
    std::istringstream iss(out);
    std::string line;
    while (std::getline(iss, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if (k == "STATUS") status.update.status = v;
        else if (k == "CURRENT") status.update.currentVersion = v;
        else if (k == "LATEST") status.update.latestTag = v;
        else if (k == "TITLE") status.update.releaseTitle = v;
        else if (k == "DATE") status.update.publishedDate = v;
        else if (k == "AVAILABLE") status.update.updateAvailable = (v == "1");
        else if (k == "ASSET_NAME") status.update.assetName = v;
        else if (k == "ASSET_MB") { try { status.update.assetMb = std::stoi(v); } catch (...) {} }
        else if (k == "ASSET_URL") status.update.assetUrl = v;
    }

    if (status.update.status != "OK") return "Release check: " + status.update.status;
    if (status.update.updateAvailable) return "New ScarabOS Update Available: " + status.update.latestTag;
    return "ScarabOS is Up To Date (" + status.update.latestTag + ")";
}

std::string HardwareController::downloadOtaUpdate(HardwareStatus& status) {
    status.update.staged = false;
    return "Full disk image: manual installation only";
}

std::string HardwareController::triggerSleep() {
    if (!runHwCtl("sleep")) return "Hardware command failed";
    return "Entering SM8550 Deep Sleep...";
}

std::string HardwareController::triggerReboot() {
    if (!runHwCtl("reboot")) return "Hardware command failed";
    return "Rebooting ScarabOS...";
}

std::string HardwareController::triggerShutdown() {
    if (!runHwCtl("shutdown")) return "Hardware command failed";
    return "Powering off Retroid Pocket Nova...";
}

std::string HardwareController::switchToEmulationStation() {
    if (!runHwCtl("frontend es")) return "Hardware command failed";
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

const char* HardwareController::rgbModeName(RgbMode m) {
    switch (m) {
        case RgbMode::Static: return "STATIC GLOW";
        case RgbMode::Breathing: return "BREATHING PULSE";
        case RgbMode::Rainbow: return "RAINBOW CYCLE";
        case RgbMode::Battery: return "BATTERY STATUS";
        case RgbMode::Off: return "LIGHTS OFF";
        case RgbMode::NeonFlow: return "NEON FLOW";
        case RgbMode::Count: return "UNKNOWN";
    }
    return "STATIC GLOW";
}

const char* HardwareController::rgbPresetName(int idx) {
    int count = rgbPresetCount();
    if (idx < 0) return "CUSTOM";
    return kRgbPresets[((idx % count) + count) % count].name;
}

int HardwareController::rgbPresetCount() {
    return static_cast<int>(sizeof(kRgbPresets) / sizeof(kRgbPresets[0]));
}

} // namespace scarab

