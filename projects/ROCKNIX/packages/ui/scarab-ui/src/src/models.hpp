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
    std::string id;          // e.g., "armsx2-sa", "eden-sa", "libretro:bsnes_hd_beta"
    std::string displayName; // e.g., "ARMSX2 v3.0 (Vulkan)"
    std::string runner;      // "runemu", "direct", "portmaster"
    std::string emuArg;      // ROCKNIX runemu -E arg or binary path
    std::string coreArg;     // ROCKNIX runemu -C arg or extra CLI flag
    std::string badge;       // e.g., "ARM64 JIT", "VULKAN", "MODERN"
};

struct GameSystem {
    std::string tag;
    std::string name;
    std::string shortLogo;
    std::string manufacturer;
    std::string releaseYear;
    std::string generation; // "MODERN", "3D CLASSICS", "16-BIT", "HANDHELD", "ARCADE"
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
    std::string customEmulatorId; // optional per-game override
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

struct HardwareStatus {
    std::string deviceModel = "Retroid Pocket Nova";
    std::string socName = "QCS8550 | Adreno 740";
    std::string osVersion = "ScarabOS 2026.12";
    int batteryPercent = 88;
    bool batteryCharging = false;
    int tempCelsius = 39;
    int refreshHz = 120;
    int brightnessPercent = 85;
    int volumePercent = 75;
    PowerProfile powerProfile = PowerProfile::Performance;
    FanProfile fanProfile = FanProfile::Auto;
    std::string wifiIp = "Offline";
    bool gamepadConnected = true;
    bool amoledPureBlack = true;
};

struct LaunchResult {
    bool ok = false;
    std::string message;
};

} // namespace scarab
