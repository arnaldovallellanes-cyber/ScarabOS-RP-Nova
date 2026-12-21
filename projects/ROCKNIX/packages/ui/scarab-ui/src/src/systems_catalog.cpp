#include "systems_catalog.hpp"

namespace scarab {

std::vector<GameSystem> buildDefaultSystemsCatalog() {
    return {
        // ==================== MODERN & HIGH-END (SM8550 SHOWCASE) ====================
        {
            "switch", "Nintendo Switch", "SWITCH", "Nintendo", "2017", "MODERN",
            "switch", {".nsp", ".xci", ".nca", ".nro"},
            {230, 0, 18}, {68, 5, 12}, {12, 2, 4},
            {
                {"eden-sa", "Eden (Vulkan Turnip)", "direct", "/usr/bin/start_eden.sh", "", "ARM64 NCE"},
                {"eden-cli", "Eden Headless", "direct", "/usr/bin/eden-cli", "-f -g", "FAST BOOT"}
            }
        },
        {
            "wiiu", "Nintendo Wii U", "WII U", "Nintendo", "2012", "MODERN",
            "wiiu", {".wua", ".wux", ".wud", ".rpx"},
            {0, 154, 199}, {6, 42, 64}, {2, 10, 18},
            {
                {"cemu-sa", "Cemu (Vulkan)", "runemu", "cemu", "cemu-sa", "VULKAN"}
            }
        },
        {
            "ps3", "Sony PlayStation 3", "PLAYSTATION 3", "Sony", "2006", "MODERN",
            "ps3", {".ps3", ".iso", ".bin", ".m3u"},
            {90, 130, 255}, {14, 24, 68}, {4, 6, 18},
            {
                {"rpcs3-sa", "RPCS3 ARM64", "runemu", "rpcs3", "rpcs3-sa", "ARM64 JIT"}
            }
        },
        {
            "ps2", "Sony PlayStation 2", "PLAYSTATION 2", "Sony", "2000", "3D CLASSICS",
            "ps2", {".chd", ".iso", ".cso", ".gz", ".bin"},
            {36, 114, 255}, {8, 28, 74}, {2, 6, 18},
            {
                {"armsx2-sa", "ARMSX2 v3.0 (Vulkan)", "runemu", "armsx2", "armsx2-sa", "NATIVE JIT"},
                {"aethersx2-sa", "AetherSX2 Legacy", "runemu", "aethersx2", "aethersx2-sa", "FALLBACK"}
            }
        },
        {
            "gamecube", "Nintendo GameCube", "GAMECUBE", "Nintendo", "2001", "3D CLASSICS",
            "gamecube", {".rvz", ".iso", ".gcm", ".gcz", ".ciso", ".wia"},
            {122, 86, 232}, {38, 22, 82}, {10, 5, 22},
            {
                {"dolphin-sa-gc", "Dolphin (Vulkan 3x)", "runemu", "dolphin", "dolphin-sa-gc", "4:3 NATIVE"},
                {"dolphin-lr", "Dolphin Libretro", "runemu", "retroarch", "dolphin", "RETROARCH"}
            }
        },
        {
            "wii", "Nintendo Wii", "NINTENDO WII", "Nintendo", "2006", "3D CLASSICS",
            "wii", {".rvz", ".wbfs", ".iso", ".gcz", ".wia"},
            {0, 198, 255}, {8, 46, 66}, {2, 12, 18},
            {
                {"dolphin-sa-wii", "Dolphin (Vulkan)", "runemu", "dolphin", "dolphin-sa-wii", "VULKAN"}
            }
        },
        {
            "xbox", "Microsoft Xbox", "XBOX", "Microsoft", "2001", "3D CLASSICS",
            "xbox", {".xiso", ".iso"},
            {16, 176, 16}, {8, 52, 14}, {2, 14, 4},
            {
                {"xemu-sa", "Xemu (Vulkan)", "runemu", "xemu", "xemu-sa", "VULKAN"}
            }
        },
        {
            "3ds", "Nintendo 3DS", "NINTENDO 3DS", "Nintendo", "2011", "HANDHELD",
            "3ds", {".cci", ".3ds", ".cxi", ".app", ".3dsx"},
            {230, 52, 82}, {66, 12, 24}, {16, 3, 6},
            {
                {"azahar-sa", "Azahar 2128 (Vulkan)", "runemu", "azahar", "azahar-sa", "MODERN 3DS"}
            }
        },
        {
            "psvita", "Sony PS Vita", "PS VITA", "Sony", "2011", "HANDHELD",
            "psvita", {".psvita", ".vpk", ".zip"},
            {56, 182, 255}, {10, 38, 68}, {3, 10, 18},
            {
                {"vita3kplus-sa", "Vita3K-Plus (Vulkan)", "runemu", "vita3k", "vita3kplus-sa", "VULKAN"}
            }
        },
        {
            "psp", "Sony PSP", "PLAYSTATION PORTABLE", "Sony", "2004", "HANDHELD",
            "psp", {".chd", ".iso", ".cso", ".pbp"},
            {168, 120, 255}, {36, 20, 68}, {9, 4, 18},
            {
                {"ppsspp-sa", "PPSSPP v2.0 (Vulkan 3x)", "runemu", "ppsspp", "ppsspp-sa", "VULKAN"},
                {"ppsspp-lr", "PPSSPP Libretro", "runemu", "retroarch", "ppsspp", "RETROARCH"}
            }
        },
        {
            "dreamcast", "Sega Dreamcast", "DREAMCAST", "Sega", "1998", "3D CLASSICS",
            "dreamcast", {".chd", ".cdi", ".gdi", ".m3u"},
            {255, 114, 32}, {74, 28, 8}, {18, 7, 2},
            {
                {"flycast-sa", "Flycast (Vulkan 4:3)", "runemu", "flycast", "flycast-sa", "4:3 60FPS"},
                {"flycast-lr", "Flycast Libretro", "runemu", "retroarch", "flycast", "RETROARCH"}
            }
        },
        {
            "saturn", "Sega Saturn", "SEGA SATURN", "Sega", "1994", "3D CLASSICS",
            "saturn", {".chd", ".cue", ".iso", ".m3u"},
            {72, 136, 255}, {14, 32, 68}, {3, 8, 18},
            {
                {"yabasanshiro-pirry-sa", "YabaSanshiro (GLES3)", "runemu", "yabasanshiro", "yabasanshiro-pirry-sa", "HIGH RES"},
                {"beetle_saturn", "Beetle Saturn (Accurate)", "runemu", "retroarch", "beetle_saturn", "ACCURATE"}
            }
        },
        {
            "n64", "Nintendo 64", "NINTENDO 64", "Nintendo", "1996", "3D CLASSICS",
            "n64", {".z64", ".n64", ".v64", ".zip"},
            {44, 196, 112}, {10, 56, 30}, {3, 14, 8},
            {
                {"gopher64-sa", "Gopher64 v1.2.6 (Rust/RDP)", "runemu", "gopher64", "gopher64-sa", "PARALLEL-RDP"},
                {"mupen64plus_next", "Mupen64Plus-Next", "runemu", "retroarch", "mupen64plus_next", "RETROARCH"}
            }
        },
        {
            "nds", "Nintendo DS", "NINTENDO DS", "Nintendo", "2004", "HANDHELD",
            "nds", {".nds", ".dsi", ".zip", ".7z"},
            {180, 198, 220}, {34, 42, 54}, {9, 11, 16},
            {
                {"melonds-sa", "melonDS Standalone", "runemu", "melonds", "melonds-sa", "OPEN-SOURCE"},
                {"melondsds", "melonDS DS Libretro", "runemu", "retroarch", "melondsds", "RETROARCH"}
            }
        },
        {
            "psx", "Sony PlayStation 1", "PLAYSTATION", "Sony", "1994", "3D CLASSICS",
            "psx", {".chd", ".cue", ".pbp", ".m3u", ".iso", ".bin"},
            {0, 118, 230}, {6, 24, 62}, {2, 6, 16},
            {
                {"duckstation-sa", "DuckStation (Vulkan PGXP)", "runemu", "duckstation", "duckstation-sa", "PGXP 4:3"},
                {"swanstation", "SwanStation Libretro", "runemu", "retroarch", "swanstation", "RETROARCH"}
            }
        },
        // ==================== 16-BIT, 8-BIT & HANDHELD CLASSICS ====================
        {
            "snes", "Nintendo SNES", "SUPER NINTENDO", "Nintendo", "1990", "16-BIT",
            "snes", {".sfc", ".smc", ".zip", ".7z"},
            {157, 78, 221}, {48, 24, 78}, {14, 6, 24},
            {
                {"bsnes_hd_beta", "bsnes-hd (Cycle Accurate)", "runemu", "retroarch", "bsnes_hd_beta", "ACCURATE"},
                {"snes9x", "Snes9x (Run-Ahead)", "runemu", "retroarch", "snes9x", "LOW LATENCY"},
                {"mesen-s", "Mesen-S", "runemu", "retroarch", "mesen-s", "PRECISION"}
            }
        },
        {
            "gba", "Game Boy Advance", "GAME BOY ADVANCE", "Nintendo", "2001", "HANDHELD",
            "gba", {".gba", ".zip", ".7z"},
            {0, 191, 255}, {10, 38, 72}, {2, 10, 20},
            {
                {"mgba", "mGBA (Color Correct)", "runemu", "retroarch", "mgba", "RECOMMENDED"},
                {"gpsp", "gpSP Fast", "runemu", "retroarch", "gpsp", "ULTRA FAST"}
            }
        },
        {
            "genesis", "Sega Genesis", "SEGA GENESIS", "Sega", "1988", "16-BIT",
            "genesis", {".md", ".bin", ".gen", ".smd", ".zip", ".7z"},
            {230, 0, 18}, {62, 8, 12}, {15, 2, 4},
            {
                {"genesis_plus_gx", "Genesis Plus GX", "runemu", "retroarch", "genesis_plus_gx", "ACCURATE"},
                {"picodrive", "PicoDrive (32X)", "runemu", "retroarch", "picodrive", "32X READY"}
            }
        },
        {
            "nes", "Nintendo NES", "NINTENDO NES", "Nintendo", "1983", "8-BIT",
            "nes", {".nes", ".fds", ".unf", ".zip", ".7z"},
            {235, 64, 52}, {60, 14, 14}, {15, 3, 4},
            {
                {"mesen", "Mesen (Cycle Accurate)", "runemu", "retroarch", "mesen", "GOLD STD"},
                {"fceumm", "FCEUmm", "runemu", "retroarch", "fceumm", "RETROARCH"}
            }
        },
        {
            "gbc", "Game Boy / Color", "GAME BOY COLOR", "Nintendo", "1989", "HANDHELD",
            "gbc", {".gbc", ".gb", ".zip", ".7z"},
            {186, 224, 34}, {44, 56, 10}, {12, 15, 3},
            {
                {"sameboy", "SameBoy (Super Accurate)", "runemu", "retroarch", "sameboy", "ACCURATE"},
                {"gambatte", "Gambatte", "runemu", "retroarch", "gambatte", "LOW LATENCY"}
            }
        },
        {
            "pcengine", "PC Engine / TG-16", "PC ENGINE", "NEC", "1987", "16-BIT",
            "pcengine", {".pce", ".chd", ".cue", ".zip", ".7z"},
            {255, 168, 0}, {68, 42, 6}, {16, 10, 2},
            {
                {"beetle_pce", "Beetle PCE (Accurate)", "runemu", "retroarch", "beetle_pce", "ACCURATE"},
                {"beetle_pce_fast", "Beetle PCE Fast", "runemu", "retroarch", "beetle_pce_fast", "FAST"}
            }
        },
        {
            "arcade", "Arcade", "ARCADE", "Multi", "1980", "ARCADE",
            "arcade", {".zip", ".7z"},
            {255, 64, 180}, {68, 12, 48}, {16, 3, 12},
            {
                {"fbneo", "FinalBurn Neo", "runemu", "retroarch", "fbneo", "120HZ BFI"},
                {"mame", "MAME Current", "runemu", "retroarch", "mame", "MODERN MAME"}
            }
        },
        {
            "neogeo", "SNK Neo Geo", "NEO GEO", "SNK", "1990", "ARCADE",
            "neogeo", {".zip", ".7z", ".neo"},
            {245, 198, 42}, {64, 50, 10}, {16, 12, 3},
            {
                {"fbneo", "FinalBurn Neo", "runemu", "retroarch", "fbneo", "ARCADE"},
                {"geolith", "Geolith", "runemu", "retroarch", "geolith", "ACCURATE"}
            }
        },
        {
            "ports", "PortMaster", "PORTMASTER", "Linux ARM64", "2026", "NATIVE",
            "ports", {".sh"},
            {157, 78, 221}, {44, 18, 72}, {12, 4, 20},
            {
                {"portmaster", "PortMaster Native ARM64", "portmaster", "/bin/bash", "", "NATIVE LINUX"}
            }
        }
    };
}

std::vector<RomEntry> buildDemoCatalog() {
    return {
        {"ps2_sotc", "ps2", "Shadow of the Colossus", "Shadow_of_the_Colossus.chd",
         "/storage/roms/ps2/Shadow_of_the_Colossus.chd", "", 4.9f, "2005", "Team Ico", "Sony",
         "Action-Adventure", "Scale sixteen towering colossi across the Forbidden Lands. Runs at 3x native resolution on RP Nova via ARMSX2 v3.0 Vulkan.", 42, true, true, ""},
        {"ps2_mgs3", "ps2", "Metal Gear Solid 3: Subsistence", "MGS3_Subsistence.chd",
         "/storage/roms/ps2/MGS3_Subsistence.chd", "", 5.0f, "2005", "Kojima Productions", "Konami",
         "Tactical Espionage", "Survive the Soviet jungle in Operation Snake Eater with full 4:3 AMOLED crispness and ARMSX2 native ARM64 JIT.", 31, false, true, ""},
        {"gc_metroid", "gamecube", "Metroid Prime", "Metroid_Prime.rvz",
         "/storage/roms/gamecube/Metroid_Prime.rvz", "", 4.9f, "2002", "Retro Studios", "Nintendo",
         "First-Person Adventure", "Explore Tallon IV at locked 60 FPS with Dolphin Vulkan 3x scaling tailored to the Retroid Pocket Nova 1280x960 4:3 panel.", 64, true, true, ""},
        {"gc_windwaker", "gamecube", "The Legend of Zelda: The Wind Waker", "Zelda_Wind_Waker.rvz",
         "/storage/roms/gamecube/Zelda_Wind_Waker.rvz", "", 4.9f, "2002", "Nintendo EAD", "Nintendo",
         "Action-Adventure", "Sail the Great Sea with cel-shaded perfection rendered on Adreno 740 Mesa Turnip.", 51, false, true, ""},
        {"switch_hades", "switch", "Hades", "Hades.nsp",
         "/storage/roms/switch/Hades.nsp", "", 4.9f, "2020", "Supergiant Games", "Supergiant",
         "Roguelike", "Defy the god of the dead with Eden ARM64 Native Code Execution and Turnip Vulkan shaders.", 29, true, true, ""},
        {"3ds_albw", "3ds", "The Legend of Zelda: A Link Between Worlds", "Zelda_ALBW.cci",
         "/storage/roms/3ds/Zelda_ALBW.cci", "", 4.8f, "2013", "Nintendo EAD", "Nintendo",
         "Action-Adventure", "Locked 60 FPS dual-screen action powered by Azahar 2128 Vulkan on SM8550.", 38, false, true, ""},
        {"psx_sotn", "psx", "Castlevania: Symphony of the Night", "Castlevania_SotN.chd",
         "/storage/roms/psx/Castlevania_SotN.chd", "", 4.9f, "1997", "Konami Tokyo", "Konami",
         "Metroidvania", "Alucard storms Dracula's inverted castle. Crisp integer 4:3 scaling on DuckStation Vulkan.", 112, true, true, ""},
        {"psx_mgs", "psx", "Metal Gear Solid", "Metal_Gear_Solid.chd",
         "/storage/roms/psx/Metal_Gear_Solid.chd", "", 4.9f, "1998", "Konami Japan", "Konami",
         "Stealth Action", "Infiltrate Shadow Moses Island with DuckStation PGXP geometry correction.", 84, false, true, ""},
        {"snes_smw", "snes", "Super Mario World", "Super_Mario_World.sfc",
         "/storage/roms/snes/Super_Mario_World.sfc", "", 4.9f, "1990", "Nintendo EAD", "Nintendo",
         "Platformer", "The SNES masterpiece featuring Mario, Luigi, and Yoshi - ultra-low latency with bsnes-hd on 120Hz AMOLED.", 142, true, true, ""},
        {"snes_chrono", "snes", "Chrono Trigger", "Chrono_Trigger.sfc",
         "/storage/roms/snes/Chrono_Trigger.sfc", "", 5.0f, "1995", "Square", "Squaresoft",
         "Role-Playing", "Journey across time with Mitsuda's legendary soundtrack and true AMOLED contrast.", 57, true, true, ""},
        {"gba_emerald", "gba", "Pokemon Emerald Version", "Pokemon_Emerald.gba",
         "/storage/roms/gba/Pokemon_Emerald.gba", "", 4.8f, "2004", "Game Freak", "Nintendo",
         "Role-Playing", "Explore Hoenn and challenge the Battle Frontier via mGBA with LCD color correction.", 205, false, true, ""},
        {"genesis_sor2", "genesis", "Streets of Rage 2", "Streets_of_Rage_2.md",
         "/storage/roms/genesis/Streets_of_Rage_2.md", "", 4.8f, "1992", "Ancient", "Sega",
         "Beat 'em up", "Definitive 16-bit brawler with Yuzo Koshiro's iconic FM synth soundtrack.", 76, false, true, ""},
        {"psp_gow", "psp", "God of War: Ghost of Sparta", "GoW_Ghost_of_Sparta.chd",
         "/storage/roms/psp/GoW_Ghost_of_Sparta.chd", "", 4.8f, "2010", "Ready at Dawn", "Sony",
         "Action", "Kratos unleashed at 3x internal resolution via PPSSPP v2.0 Vulkan.", 45, false, true, ""},
        {"dreamcast_mvc2", "dreamcast", "Marvel vs. Capcom 2", "MvC2.chd",
         "/storage/roms/dreamcast/MvC2.chd", "", 4.9f, "2000", "Capcom", "Capcom",
         "Fighting", "Pure 4:3 arcade fighting bliss at locked 60 FPS on Flycast Vulkan.", 63, true, true, ""},
        {"n64_oot", "n64", "The Legend of Zelda: Ocarina of Time", "Zelda_OoT.z64",
         "/storage/roms/n64/Zelda_OoT.z64", "", 5.0f, "1998", "Nintendo EAD", "Nintendo",
         "Action-Adventure", "Cycle-accurate Parallel-RDP rendering powered by Gopher64 v1.2.6 Rust.", 91, true, true, ""},
        {"ports_pm", "ports", "PortMaster Manager", "PortMaster.sh",
         "/storage/roms/ports/PortMaster.sh", "", 5.0f, "2026", "PortMaster Team", "Community",
         "System Tool", "Install and update hundreds of native ARM64 Linux indie & classic PC ports directly on ScarabOS.", 12, true, true, ""}
    };
}

} // namespace scarab
