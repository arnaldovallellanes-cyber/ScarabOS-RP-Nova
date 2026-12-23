#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace scarab {

struct ColorRGB {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a = 255;
};

struct EmulatorSpec {
    std::string id;
    std::string displayName;
    std::string runner;
    std::string emuArg;
    std::string coreArg;
    std::string badge;
};

struct GameSystem {
    std::string tag;
    std::string name;
    std::string shortLogo;
    std::string manufacturer;
    std::string releaseYear;
    std::string generation;
    std::string romFolder;
    std::vector<std::string> extensions;
    ColorRGB signatureColor;
    ColorRGB bgGradStart;
    ColorRGB bgGradEnd;
    std::vector<EmulatorSpec> emulators;
    int selectedEmulatorIdx = 0;
};

struct RomEntry {
    std::string id;
    std::string systemTag;
    std::string title;
    std::string fileName;
    std::string absolutePath;
    std::string boxArtPath;
    float rating = 4.5f;
    std::string releaseYear = "—";
    std::string developer = "Unknown";
    std::string publisher = "Unknown";
    std::string genre = "Retro Archive";
    std::string description;
    int playCount = 0;
    bool isFavorite = false;
    bool isDemo = false;
    std::string customEmulatorId;
};

enum class SortOrder {
    AlphabeticalAsc,
    AlphabeticalDesc,
    FavoritesFirst,
    PlayCountDesc,
    ReleaseYearDesc
};

enum class ScreenMode {
    SystemCarousel,
    GameList
};

enum class QuickView {
    None,
    Main,
    Network,
    WifiKeyboard,
    RgbLights,
    ControllerTest,
    RomImporter,
    EmulatorManager,
    Updater,
    LibraryOptions,
    Folders,
    Remap
};

enum class PowerProfile {
    Eco,
    Balanced,
    Performance,
    Overdrive
};

enum class FanProfile {
    Auto,
    Quiet,
    Cool,
    Max
};

enum class RgbMode {
    Static,
    Breathing,
    Rainbow,
    Battery,
    Off,
    NeonFlow,
    Count
};

struct WifiNetwork {
    std::string ssid;
    int signal = 0;
    std::string security;
    bool connected = false;
};

struct NetworkState {
    bool known = false;
    bool airplaneMode = false;
    bool wifiEnabled = true;
    bool bluetoothEnabled = true;
    std::string activeSsid;
    std::string ipAddress = "Offline";
    int signalPercent = 0;
    std::vector<WifiNetwork> networks;
};

struct RgbState {
    RgbMode mode = RgbMode::Static;
    int brightness = 180; // 0..255
    int r = 157, g = 78, b = 221;   // Default Scarab Neon Purple (#9D4EDD)
    int lr = 157, lg = 78, lb = 221;
    bool dualTone = false;
    int presetIndex = 0;
};

// Same 12-second triangle as scarab-hwctl, indexed by boot time in tenths.
inline ColorRGB flowColor(uint64_t deciseconds, bool left) {
    const int phase = int((deciseconds + (left ? 60 : 0)) % 120);
    const int t = phase <= 60 ? phase : 120 - phase;
    return {uint8_t(188 - 188 * t / 60), uint8_t(48 + 181 * t / 60), 255};
}

struct StickPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct ControllerLiveState {
    std::string controllerName = "Retroid Pocket Nova Gamepad";
    bool dpadUp = false, dpadDown = false, dpadLeft = false, dpadRight = false;
    bool btnA = false, btnB = false, btnX = false, btnY = false;
    bool btnL1 = false, btnR1 = false, btnL3 = false, btnR3 = false;
    bool btnBack = false;
    bool btnSelect = false, btnStart = false, btnHome = false;
    bool btnM1 = false, btnM2 = false;
    float leftX = 0.0f, leftY = 0.0f;
    float rightX = 0.0f, rightY = 0.0f;
    float trigL2 = 0.0f, trigR2 = 0.0f;
    bool rumbleActive = false;
    uint32_t rumbleExpireTick = 0;
    int totalButtonsTested = 0;
    uint32_t testedMask = 0;
    std::vector<StickPoint> leftTrail;
    std::vector<StickPoint> rightTrail;
};

struct UpdateState {
    std::string status = "NOT CHECKED";
    std::string currentVersion = "Unknown";
    std::string latestTag;
    std::string releaseTitle;
    std::string publishedDate;
    bool updateAvailable = false;
    std::string assetName;
    int assetMb = 0;
    std::string assetUrl;
    bool staged = false;
};

struct HardwareStatus {
    std::string deviceModel = "Retroid Pocket Nova";
    std::string socName = "QCS8550 | Adreno 740";
    std::string osVersion = "ScarabOS 2026.12";
    int batteryPercent = -1;
    bool batteryCharging = false;
    int tempCelsius = -1;
    int refreshHz = 120;
    int brightnessPercent = 85;
    int volumePercent = 75;
    PowerProfile powerProfile = PowerProfile::Performance;
    FanProfile fanProfile = FanProfile::Auto;
    NetworkState net;
    RgbState rgb;
    UpdateState update;
    bool webdropRunning = false;
    std::string lastImportSummary = "Insert USB drive or enable WebDrop";
    int rpNovaScale = 3; // 1x..4x (3x = 960p native 4:3)
    bool gamepadConnected = true;
    bool amoledPureBlack = false;
};

struct LaunchResult {
    bool ok = false;
    std::string message;
};

} // namespace scarab

