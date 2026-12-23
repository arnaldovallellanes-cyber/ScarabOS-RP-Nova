#include "scanner.hpp"
#include "systems_catalog.hpp"

#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <iostream>
#include <iomanip>

namespace fs = std::filesystem;

namespace scarab {

namespace {

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) start++;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) end--;
    return s.substr(start, end - start);
}

std::string xmlUnescape(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '&') {
            if (in.compare(i, 5, "&amp;") == 0) { out += '&'; i += 4; continue; }
            if (in.compare(i, 4, "&lt;") == 0) { out += '<'; i += 3; continue; }
            if (in.compare(i, 4, "&gt;") == 0) { out += '>'; i += 3; continue; }
            if (in.compare(i, 6, "&quot;") == 0) { out += '"'; i += 5; continue; }
            if (in.compare(i, 6, "&apos;") == 0) { out += '\''; i += 5; continue; }
        }
        out += in[i];
    }
    return out;
}

std::string extractXmlTag(const std::string& block, const std::string& tag) {
    const std::string open = "<" + tag + ">";
    const std::string close = "</" + tag + ">";
    auto p1 = block.find(open);
    if (p1 == std::string::npos) return "";
    p1 += open.size();
    auto p2 = block.find(close, p1);
    if (p2 == std::string::npos) return "";
    return xmlUnescape(trim(block.substr(p1, p2 - p1)));
}

std::string cleanRomTitle(const std::string& filename) {
    std::string stem = fs::path(filename).stem().string();
    // Strip trailing region/revision tags like (USA), [!]
    std::string out;
    int parenDepth = 0;
    int bracketDepth = 0;
    for (char c : stem) {
        if (c == '(') { parenDepth++; continue; }
        if (c == ')' && parenDepth > 0) { parenDepth--; continue; }
        if (c == '[') { bracketDepth++; continue; }
        if (c == ']' && bracketDepth > 0) { bracketDepth--; continue; }
        if (parenDepth == 0 && bracketDepth == 0) {
            out += (c == '_') ? ' ' : c;
        }
    }
    out = trim(out);
    return out.empty() ? stem : out;
}

std::string makeRomId(const std::string& systemTag, const std::string& absPath) {
    std::hash<std::string> hasher;
    return systemTag + "_" + std::to_string(hasher(absPath));
}

} // namespace

RomScanner::RomScanner(std::string romsRoot, std::string stateFilePath)
    : romsRoot_(std::move(romsRoot)), stateFilePath_(std::move(stateFilePath)) {}

bool LibraryOptions::validButtons(std::string map) {
    std::sort(map.begin(), map.end());
    return map == "0123456789";
}

void RomScanner::loadState() {
    state_ = PersistedState{};
    std::ifstream in(stateFilePath_);
    if (!in.is_open()) return;

    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        if (key == "buttons" && LibraryOptions::validButtons(val)) {
            state_.options.buttons = val;
        } else if (key == "fontPercent") {
            state_.options.fontPercent = val == "120" ? 120 : val == "110" ? 110 : 100;
        } else if (key.rfind("folder:", 0) == 0 && !val.empty()) {
            state_.options.folders[key.substr(7)] = val;
        } else if (key == "internalRoms") {
            state_.options.internal = val == "1";
        } else if (key.rfind("hide:", 0) == 0 && val == "1") {
            state_.options.hidden.insert(key.substr(5));
        } else if (key == "appearance") {
            state_.pureBlack = val == "black";
        } else if (key.rfind("fav:", 0) == 0 && val == "0") {
            state_.unfavorited.insert(key.substr(4));
        } else if (key.rfind("fav:", 0) == 0 && val == "1") {
            state_.favorites.insert(key.substr(4));
        } else if (key.rfind("plays:", 0) == 0) {
            try { state_.playCounts[key.substr(6)] = std::stoi(val); } catch (...) {}
        } else if (key.rfind("sysemu:", 0) == 0) {
            state_.systemEmulatorOverride[key.substr(7)] = val;
        } else if (key.rfind("gameemu:", 0) == 0) {
            state_.gameEmulatorOverride[key.substr(8)] = val;
        }
    }
}

bool RomScanner::saveState() const {
    const auto tmp = stateFilePath_ + ".tmp";
    try {
        fs::path p(stateFilePath_);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }
        std::ofstream out;
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.open(tmp, std::ios::trunc);
        out << "# ScarabOS Persistent Library State\n";
        for (const auto& pair : state_.options.folders)
            out << "folder:" << pair.first << "=" << pair.second << "\n";
        out << "buttons=" << state_.options.buttons << "\n";
        out << "fontPercent=" << state_.options.fontPercent << "\n"
            << "internalRoms=" << state_.options.internal << "\n";
        for (const auto& id : state_.options.hidden) out << "hide:" << id << "=1\n";
        out << "appearance=" << (state_.pureBlack ? "black" : "neon") << "\n";
        for (const auto& id : state_.unfavorited) out << "fav:" << id << "=0\n";
        for (const auto& id : state_.favorites) {
            out << "fav:" << id << "=1\n";
        }
        for (const auto& [id, count] : state_.playCounts) {
            out << "plays:" << id << "=" << count << "\n";
        }
        for (const auto& [sys, emu] : state_.systemEmulatorOverride) {
            out << "sysemu:" << sys << "=" << emu << "\n";
        }
        for (const auto& [id, emu] : state_.gameEmulatorOverride) {
            out << "gameemu:" << id << "=" << emu << "\n";
        }
        out.close();
        fs::rename(tmp, stateFilePath_);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "Library save failed: " << e.what() << '\n';
        std::error_code ec;
        fs::remove(tmp, ec);
        return false;
    }
}

void RomScanner::parseGamelistXml(const std::string& systemDir,
                                  const std::string& systemTag,
                                  std::map<std::string, RomEntry>& metadataByRelPath) const {
    fs::path xmlPath = fs::path(systemDir) / "gamelist.xml";
    if (!fs::exists(xmlPath)) return;

    std::ifstream in(xmlPath);
    if (!in.is_open()) return;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string content = ss.str();

    size_t pos = 0;
    while (true) {
        auto gStart = content.find("<game>", pos);
        if (gStart == std::string::npos) break;
        auto gEnd = content.find("</game>", gStart);
        if (gEnd == std::string::npos) break;
        std::string block = content.substr(gStart, gEnd - gStart);
        pos = gEnd + 7;

        std::string relPath = extractXmlTag(block, "path");
        if (relPath.empty()) continue;
        if (relPath.rfind("./", 0) == 0) relPath = relPath.substr(2);

        RomEntry entry;
        entry.systemTag = systemTag;
        entry.title = extractXmlTag(block, "name");
        entry.description = extractXmlTag(block, "desc");
        entry.developer = extractXmlTag(block, "developer");
        entry.publisher = extractXmlTag(block, "publisher");
        entry.genre = extractXmlTag(block, "genre");
        std::string releasedate = extractXmlTag(block, "releasedate");
        if (releasedate.size() >= 4) {
            entry.releaseYear = releasedate.substr(0, 4);
        }
        std::string ratingStr = extractXmlTag(block, "rating");
        if (!ratingStr.empty()) {
            try {
                float r = std::stof(ratingStr);
                entry.rating = (r <= 1.0f) ? (r * 5.0f) : r;
            } catch (...) {}
        }
        std::string playStr = extractXmlTag(block, "playcount");
        if (!playStr.empty()) {
            try { entry.playCount = std::stoi(playStr); } catch (...) {}
        }
        std::string favStr = extractXmlTag(block, "favorite");
        entry.isFavorite = (toLower(favStr) == "true");

        std::string img = extractXmlTag(block, "image");
        if (img.empty()) img = extractXmlTag(block, "thumbnail");
        if (!img.empty()) {
            if (img.rfind("./", 0) == 0) img = img.substr(2);
            fs::path imgP(img);
            if (imgP.is_relative()) imgP = fs::path(systemDir) / imgP;
            if (fs::exists(imgP)) entry.boxArtPath = imgP.string();
        }

        metadataByRelPath[relPath] = std::move(entry);
    }
}

std::vector<GameSystem> RomScanner::visibleSystems(const LibraryOptions& options) {
    std::vector<GameSystem> result;
    for (auto sys : buildDefaultSystemsCatalog()) {
        if (options.hidden.count(sys.tag)) continue;
        auto& engines = sys.emulators;
        engines.erase(std::remove_if(engines.begin(), engines.end(), [&](const auto& emu) {
            return options.hidden.count(sys.tag + "/" + emu.id);
        }), engines.end());
        if (engines.empty()) continue;
        sys.selectedEmulatorIdx = 0;
        result.push_back(std::move(sys));
    }
    return result;
}

bool RomScanner::setOptions(const LibraryOptions& options) {
    if (!LibraryOptions::validButtons(options.buttons) || visibleSystems(options).empty()) return false;
    auto previous = state_.options;
    state_.options = options;
    if (saveState()) return true;
    state_.options = previous;
    return false;
}

namespace {
using Paths = std::vector<fs::path>;

Paths storageRoots() {
    Paths roots;
    auto add = [&](const fs::path& dir) {
        std::error_code ec;
        if (!dir.is_absolute() || !fs::is_directory(dir, ec)) return;
        auto path = fs::canonical(dir, ec);
        if (!ec && path != "/" && path != "/storage" && path != "/storage/roms" &&
            std::find(roots.begin(), roots.end(), path) == roots.end()) roots.push_back(path);
    };
    if (auto overrideRoot = std::getenv("SCARAB_INTERNAL_ROOT")) add(overrideRoot);
    else {
        for (auto base : {"/storage/internal","/media/internal","/mnt/internal",
                          "/storage/emulated/0","/sdcard","/mnt/android/media/0","/data/media/0"}) add(base);
        std::ifstream mounts("/proc/self/mounts");
        std::string line, device, path;
        while (std::getline(mounts, line)) {
            std::istringstream fields(line);
            if (!(fields >> device >> path) || device.find("/dev/") != 0) continue;
            if (path.find("/media/") && path.find("/mnt/") && path.find("/run/media/") &&
                path.find("/storage/")) continue;
            if (path.rfind("/storage/roms/",0)==0 || path.rfind("/storage/.",0)==0) continue;
            for (size_t i=0; (i=path.find("\\040",i))!=std::string::npos; ++i) path.replace(i,4," ");
            std::error_code ec;
            if (fs::is_directory(path + "/media/0", ec)) add(path + "/media/0");
            else add(path);
        }
    }
    return roots;
}

bool accessibleFolder(const Paths& roots, const fs::path& path) {
    std::error_code ec;
    if (!path.is_absolute() || fs::canonical(path, ec) != path || ec) return false;
    for (const auto& root : roots) {
        auto rel = path.lexically_relative(root);
        if (rel.empty() || rel == "." || *rel.begin() == "..") continue;
        fs::directory_iterator check(path, ec);
        return !ec;
    }
    return false;
}

Paths children(const fs::path& parent) {
    Paths out;
    std::error_code ec;
    for (fs::directory_iterator it(parent,ec), end; !ec && it!=end; it.increment(ec)) {
        auto name = it->path().filename().string();
        if (name[0]=='.' || name.find_first_of("\r\n")!=std::string::npos || name=="Android") continue;
        std::error_code err;
        if (!it->is_symlink(err) && it->is_directory(err)) out.push_back(it->path());
    }
    std::sort(out.begin(),out.end());
    return out;
}
}

std::vector<std::string> RomScanner::sharedFolders(const std::string& parent) {
    Paths roots = storageRoots();
    std::error_code ec;
    if (fs::is_directory("/storage/roms",ec)) roots.emplace_back("/storage/roms");
    if (parent.empty()) return {roots.begin(),roots.end()};
    if (std::find(roots.begin(),roots.end(),parent)==roots.end() && !accessibleFolder(roots,parent)) return {};
    auto dirs = children(parent);
    return {dirs.begin(),dirs.end()};
}

int RomScanner::scanAll(std::vector<GameSystem>& systems,
                        std::map<std::string, std::vector<RomEntry>>& outBySystem,
                        bool includeDemoWhenEmpty) {
    outBySystem.clear();
    int totalFound = 0;
    internalCount = 0;
    internalAvailable = false;
    sharedMounted = folderMissing = false;
    Paths bases, search;
    if (state_.options.internal) {
        bases = storageRoots();
        sharedMounted = !bases.empty();
        for (const auto& base : bases) {
            search.push_back(base);
            for (const auto& child : children(base)) {
                auto name = toLower(child.filename().string());
                if (name != "roms" && name != "games" && name != "emulation") continue;
                search.push_back(child);
                for (const auto& nested : children(child))
                    if (toLower(nested.filename().string())=="roms") search.push_back(nested);
            }
        }
        bases.emplace_back("/storage/roms");
    }
    std::map<std::string, Paths> byName;
    for (auto& root : search)
        for (auto& child : children(root)) byName[toLower(child.filename().string())].push_back(child);

    // Apply persisted per-system emulator overrides
    for (auto& sys : systems) {
        auto it = state_.systemEmulatorOverride.find(sys.tag);
        if (it != state_.systemEmulatorOverride.end()) {
            for (size_t i = 0; i < sys.emulators.size(); ++i) {
                if (sys.emulators[i].id == it->second) {
                    sys.selectedEmulatorIdx = static_cast<int>(i);
                    break;
                }
            }
        }
    }

    for (const auto& sys : systems) {
        std::vector<RomEntry> entries;
        std::set<fs::path> seen;
        std::set<std::string> internalPaths;
        Paths roots{fs::path(romsRoot_) / sys.romFolder};
        std::set<fs::path> files;
        if (state_.options.internal && sys.tag != "ports") {
            for (auto name : {toLower(sys.romFolder), toLower(sys.name)}) {
                const auto& paths = byName[name];
                roots.insert(roots.end(), paths.begin(), paths.end());
            }
            auto chosen = state_.options.folders.find(sys.tag);
            if (chosen != state_.options.folders.end()) {
                if (accessibleFolder(bases,chosen->second)) roots.emplace_back(chosen->second);
                else folderMissing = true;
            }
        }
        for (size_t source = 0; source < roots.size(); ++source) {
            // Do not import executable Ports from additional storage.
            if (source && sys.tag == "ports") continue;
            auto sysDir = roots[source];
            std::error_code err;
            if (!fs::is_directory(sysDir, err) || (source && fs::is_symlink(sysDir, err))) continue;
            auto canonical = fs::canonical(sysDir, err);
            if (err || !seen.insert(canonical).second) continue;
            if (source) internalAvailable = true;
            std::map<std::string, RomEntry> metaMap;
            if (!source) parseGamelistXml(sysDir.string(), sys.tag, metaMap);

            std::error_code ec;
            for (fs::recursive_directory_iterator it(sysDir, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec)) {
                const auto& dirEntry = *it;
                if (source && dirEntry.is_symlink(err)) continue;
                if (!dirEntry.is_regular_file(err)) continue;

                const fs::path& p = dirEntry.path();
                std::string fname = p.filename().string();
                if (!fname.empty() && fname[0] == '.') continue;

                // Skip media subfolders
                std::string relStr = fs::relative(p, sysDir, ec).string();
                if (relStr.rfind("images/", 0) == 0 || relStr.rfind("videos/", 0) == 0 ||
                    relStr.rfind("manuals/", 0) == 0 || relStr.rfind("miximages/", 0) == 0) {
                    continue;
                }

                std::string ext = toLower(p.extension().string());
                bool allowed = std::find(sys.extensions.begin(), sys.extensions.end(), ext) != sys.extensions.end();
                if (!allowed || !files.insert(canonical / relStr).second) continue;

                RomEntry rom;
                auto metaIt = metaMap.find(relStr);
                if (metaIt != metaMap.end()) {
                    rom = metaIt->second;
                }
                rom.systemTag = sys.tag;
                rom.fileName = fname;
                rom.absolutePath = p.string();
                rom.id = makeRomId(sys.tag, rom.absolutePath);
                if (rom.title.empty()) rom.title = cleanRomTitle(fname);
                if (rom.developer.empty()) rom.developer = sys.manufacturer;
                if (rom.publisher.empty()) rom.publisher = sys.manufacturer;
                if (rom.genre.empty()) rom.genre = sys.generation + " Title";
                if (rom.description.empty()) {
                    rom.description = "Verified ROM mounted in " + rom.absolutePath +
                                      ". Ready for launch via " + sys.emulators[sys.selectedEmulatorIdx].displayName + ".";
                }

                // Auto-discover boxart if gamelist.xml did not specify one
                if (rom.boxArtPath.empty()) {
                    std::string stem = p.stem().string();
                    const char* artDirs[] = {"images", "miximages", "boxart", "media/covers"};
                    const char* artExts[] = {".png", ".jpg", ".jpeg", "-image.png", "-thumb.png"};
                    for (const char* ad : artDirs) {
                        for (const char* ae : artExts) {
                            fs::path candidate = sysDir / ad / (stem + ae);
                            if (fs::exists(candidate)) {
                                rom.boxArtPath = candidate.string();
                                break;
                            }
                        }
                        if (!rom.boxArtPath.empty()) break;
                    }
                }

                if (state_.favorites.count(rom.id)) rom.isFavorite = true;
                else if (state_.unfavorited.count(rom.id)) rom.isFavorite = false;
                auto pcIt = state_.playCounts.find(rom.id);
                if (pcIt != state_.playCounts.end()) rom.playCount += pcIt->second;
                auto geIt = state_.gameEmulatorOverride.find(rom.id);
                if (geIt != state_.gameEmulatorOverride.end()) rom.customEmulatorId = geIt->second;

                entries.push_back(std::move(rom));
                totalFound++;
                if (source) internalPaths.insert(p.string());
            }
        }

        // Hide only tracks actually referenced by a scanned CUE in this system.
        std::set<fs::path> tracks;
        for (const auto& entry : entries) {
            fs::path cue(entry.absolutePath);
            if (toLower(cue.extension().string()) != ".cue") continue;
            std::ifstream in(cue);
            std::string line, token, file;
            while (std::getline(in, line)) {
                std::istringstream row(line);
                if (row >> token >> std::quoted(file) && toLower(token) == "file") {
                    std::replace(file.begin(), file.end(), '\\', '/');
                    tracks.insert((cue.parent_path() / file).lexically_normal());
                }
            }
        }
        auto end = std::remove_if(entries.begin(), entries.end(), [&](const auto& e) {
            const fs::path path(e.absolutePath);
            return toLower(path.extension().string()) == ".bin" && tracks.count(path.lexically_normal());
        });
        totalFound -= static_cast<int>(entries.end() - end);
        entries.erase(end, entries.end());
        for (const auto& e : entries) if (internalPaths.count(e.absolutePath)) ++internalCount;
        outBySystem[sys.tag] = std::move(entries);
    }

    if (includeDemoWhenEmpty) {
        std::set<std::string> hasPhysical;
        for (const auto& [tag, list] : outBySystem) {
            if (!list.empty()) hasPhysical.insert(tag);
        }
        auto demos = buildDemoCatalog();
        for (auto& d : demos) {
            if (hasPhysical.count(d.systemTag) == 0) {
                if (state_.favorites.count(d.id)) d.isFavorite = true;
                else if (state_.unfavorited.count(d.id)) d.isFavorite = false;
                auto pcIt = state_.playCounts.find(d.id);
                if (pcIt != state_.playCounts.end()) d.playCount += pcIt->second;
                outBySystem[d.systemTag].push_back(d);
            }
        }
    }

    return totalFound;
}

bool RomScanner::setPureBlack(bool value) {
    const bool previous = state_.pureBlack;
    state_.pureBlack = value;
    if (saveState()) return true;
    state_.pureBlack = previous;
    return false;
}

bool RomScanner::setFavorite(const std::string& romId, bool value) {
    const bool wasOn = state_.favorites.erase(romId);
    const bool wasOff = state_.unfavorited.erase(romId);
    (value ? state_.favorites : state_.unfavorited).insert(romId);
    if (saveState()) return true;
    state_.favorites.erase(romId);
    state_.unfavorited.erase(romId);
    if (wasOn) state_.favorites.insert(romId);
    if (wasOff) state_.unfavorited.insert(romId);
    return false;
}

bool RomScanner::incrementPlayCount(const std::string& romId) {
    auto& count = state_.playCounts[romId];
    ++count;
    if (saveState()) return true;
    --count;
    return false;
}

void RomScanner::setSystemEmulatorOverride(const std::string& systemTag, const std::string& emuId) {
    state_.systemEmulatorOverride[systemTag] = emuId;
    saveState();
}

void RomScanner::setGameEmulatorOverride(const std::string& romId, const std::string& emuId) {
    state_.gameEmulatorOverride[romId] = emuId;
    saveState();
}

} // namespace scarab

