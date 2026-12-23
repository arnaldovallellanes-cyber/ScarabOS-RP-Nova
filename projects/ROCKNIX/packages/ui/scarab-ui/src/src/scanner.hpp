#pragma once

#include "models.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace scarab {

struct LibraryOptions {
    // Each action holds one physical input. A permutation keeps every action reachable.
    std::string buttons = "0123456789";
    static bool validButtons(std::string map);
    int fontPercent = 100;
    bool internal = false;
    std::map<std::string, std::string> folders;
    std::set<std::string> hidden;
};

struct PersistedState {
    LibraryOptions options;
    bool pureBlack = false;
    std::set<std::string> favorites, unfavorited;
    std::map<std::string, int> playCounts;
    std::map<std::string, std::string> systemEmulatorOverride;
    std::map<std::string, std::string> gameEmulatorOverride;
};

class RomScanner {
public:
    explicit RomScanner(std::string romsRoot, std::string stateFilePath);

    void loadState();
    bool saveState() const;

    // Scans romsRoot/<system.romFolder> + parses gamelist.xml for each system.
    // Returns total physical ROMs discovered.
    int scanAll(std::vector<GameSystem>& systems,
                std::map<std::string, std::vector<RomEntry>>& outBySystem,
                bool includeDemoWhenEmpty = true);

    bool setOptions(const LibraryOptions& options);
    static std::vector<GameSystem> visibleSystems(const LibraryOptions& options);
    static std::vector<std::string> sharedFolders(const std::string& parent = {});
    bool sharedMounted = false;
    bool folderMissing = false;
    int internalCount = 0;
    bool internalAvailable = false;
    bool setPureBlack(bool value);
    bool setFavorite(const std::string& romId, bool value);
    bool incrementPlayCount(const std::string& romId);
    void setSystemEmulatorOverride(const std::string& systemTag, const std::string& emuId);
    void setGameEmulatorOverride(const std::string& romId, const std::string& emuId);

    const PersistedState& state() const { return state_; }
    const std::string& romsRoot() const { return romsRoot_; }

private:
    std::string romsRoot_;
    std::string stateFilePath_;
    PersistedState state_;

    void parseGamelistXml(const std::string& systemDir,
                          const std::string& systemTag,
                          std::map<std::string, RomEntry>& metadataByRelPath) const;
};

} // namespace scarab

