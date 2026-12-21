# ScarabOS for Retroid Pocket Nova (SM8550)

**ScarabOS** is a high-performance, immutable Linux gaming distribution forked from **ROCKNIX** and purpose-built for the **Retroid Pocket Nova** (Qualcomm QCS8550 / SM8550, Adreno 740, 4.5" 1280×960 4:3 120 Hz AMOLED).

It combines ROCKNIX's mainline Linux 7.x SM8550 kernel, OpenABL bootloader, Mesa Freedreno/Turnip Vulkan drivers, and deep-sleep fixes with the native **[Scarab Amolith AMOLED](https://github.com/arnaldovallellanes-cyber/Scarab)** 120 Hz frontend and the **newest Dec 2026 ARM64 emulators**.

## Why ScarabOS vs Stock ROCKNIX

| Feature | Stock ROCKNIX (`20261202`) | ScarabOS RP Nova (`20261221`) |
|---|---|---|
| **Default Frontend** | EmulationStation | **Scarab UI (`scarab-ui`)** — Pure `#000000` Amolith AMOLED 120 Hz UI built for 4:3 1280×960 (1-click switch to ES anytime) |
| **RP Nova Quick Menu** | Standard ES menus | Native `START` / `M1 (F2)` Quick Menu: SM8550 Power Profiles, `120Hz`/`60Hz` switch, Active Fan Curve, Brightness, Volume, Emulator Switcher |
| **Nintendo Switch** | Not included | **Eden (`eden-sa`)** — ARM64 NCE + Adreno 740 Turnip Vulkan launcher (`/storage/roms/switch`) |
| **PS2** | ARMSX2 v2.9.5 | **ARMSX2 v3.0.4+ (2026-12-20)** — Native ARM64 JIT + SDL-handheld build |
| **GameCube / Wii** | Dolphin `2606` | **Dolphin `2612` (2026-12-21)** — 6 months of Vulkan/Adreno improvements |
| **PSP** | PPSSPP `v1.20.2` | **PPSSPP `v2.0.1+` (2026-12-21)** |
| **3DS** | Azahar `2127.1.1` | **Azahar `2128.0-alpha1+` (2026-12-21)** |
| **PS1** | DuckStation `0.1-12870` | **DuckStation Preview (2026-12-21)** ARM64 |
| **N64** | Gopher64 older git | **Gopher64 `v1.2.6+` (2026-12-21)** Rust/Parallel-RDP |
| **Wii U / PS3 / Xbox / Vita / DC / NDS / RetroArch** | Frozen Nov/Dec 2026 | **All bumped to latest Dec 2026 upstream commits** (`Cemu`, `RPCS3 v0.0.44+`, `Xemu`, `Vita3K-Plus`, `Flycast`, `melonDS`, `RetroArch`) |

## Flashing Instructions (Retroid Pocket Nova)

1. Download `ScarabOS-SM8550-RPNova.aarch64-*.img.gz`.
2. Flash the `.img.gz` onto a fast microSD card (U3 / A2 recommended) using **balenaEtcher** or **Raspberry Pi Imager**.
3. Ensure the **ROCKNIX / OpenABL** bootloader is installed on your Retroid Pocket Nova (standard SM8550 dual-boot setup — Android remains intact on internal UFS storage).
4. Boot from microSD and select **Retroid Pocket Nova** in OpenABL. On first boot, ScarabOS expands the `storage` partition and launches straight into **Scarab UI** at 1280×960 @ 120 Hz.
5. Copy ROMs into `/storage/roms/<system>` (via SD card reader, SMB, or SFTP; root password: `scarab`).
   - For **Nintendo Switch (Eden)**: place `prod.keys` and `title.keys` in `/storage/roms/bios/switch/` and `.nsp`/`.xci` games in `/storage/roms/switch/`.

## Rebuilding ScarabOS

### Fast Image Assembly (minutes)
```bash
./tools/build-scarab-image.sh
```

### Full From-Scratch Buildroot Image
```bash
DEVICE=SM8550 ARCH=aarch64 DISTRO=ROCKNIX make image
```
Or trigger the **Build ScarabOS for Retroid Pocket Nova (SM8550)** GitHub Actions workflow in `.github/workflows/build-scarabos-rpnova.yml`.
