## ScarabOS for Retroid Pocket Nova (SM8550 / QCS8550)

Bootable microSD Linux gaming image built natively for the **Retroid Pocket Nova** (Snapdragon 8 Gen 2 / QCS8550, Adreno 740, 4.5" 1280×960 4:3 120 Hz AMOLED).

### OpenABL Bootloader Included (SM8550)
- **OpenABL is ALWAYS included** both inside the microSD image (`/openabl/`) AND as a standalone downloadable asset (`ScarabOS-OpenABL-SM8550.zip` + `.sha256`).
- Contains: `abl_signed-SM8550.elf`, `backup_abl.sh`, `flash_abl.sh`, and `restore_backup_abl.sh`.
- If you already have OpenABL installed on your RP Nova, simply flash the `.img.gz` to your microSD and boot straight into **ScarabOS (RP Nova)**.
- If on stock Retroid ABL: copy `openabl/` to `/sdcard/openabl` in Android, run `backup_abl.sh` as root first (save `abl_a.img` and `abl_b.img` safely on your PC), then run `flash_abl.sh`.

### Highlights (v20261222 — Complete RP Nova Suite)
- **Native ScarabOS Boot & Amolith AMOLED Branding**: Boots directly into **ScarabOS UI** (not EmulationStation/ROCKNIX), with OpenABL entry `ScarabOS (RP Nova)`, 1280×960 pure `#000000` Scarab boot splash, and crisp high-res anti-aliased Scarab beetle emblem.
- **Easy ROM & BIOS Importer (`START` / `M1` → Import ROMs & BIOS)**:
  - **Scarab WebDrop (`:8080`)**: 1-click streaming Wi-Fi browser uploader (phone/PC drag-and-drop, Python 3.13+ safe, handles multi-GB PS2/Switch ROMs with low RAM).
  - **USB Auto-Importer**: Plug in any USB drive and automatically copy system folders or auto-sort loose ROMs by extension without overwriting.
  - Shows live **SMB** (`\\<IP>\roms`) & **SFTP** paths plus 1-click `/storage/roms/<system>` + BIOS folder repair.
- **Emulator & Core Manager (24 Systems)**:
  - Inspect binary health (`[INSTALLED]`), switch active emulator/core per console, and tune **RP Nova 4:3 Internal Resolution (`1x–4x`, default `3x = 960p native`)** + Adreno 740 Vulkan presets.
- **ScarabOS OTA Update Detector & Stager**:
  - Silently checks `arnaldovallellanes-cyber/ScarabOS-RP-Nova` Releases on boot, lights up an `UPDATE!` HUD badge when a newer Release is live, and downloads/stages the `.img.gz` directly into `/storage/.update/` for reboot installation.
- **Network, Wi-Fi, Bluetooth & Airplane Mode**: Live Wi-Fi scanner, built-in gamepad virtual keyboard, Airplane Mode (`rfkill` all radios), Bluetooth toggle, and IP/SSH banner.
- **RGB Joystick Lights Studio**: Controls Retroid Pocket Nova's real dual Hall-effect stick LEDs (`analog_sticks_ledcontrol`) with Static, Breathing, Rainbow, Battery, Off, 8 presets, per-channel R/G/B/Brightness, and Dual-Tone Left/Right sync.
- **Controller Validator & Haptic Rumble Test**: Real-time circular Hall-effect stick radar scopes with circularity trail, L2/R2 analog bars, all 17 buttons (including M1/M2), and dual-motor rumble test (`L1+R1`).
- **Modern ARM64 Emulators**: ARMSX2 v3.0.4+ (PS2), Eden (Switch), DuckStation Preview ARM64 (PS1), Gopher64 v1.2.6 (N64), Dolphin (GC/Wii), Azahar 2128 (3DS), PPSSPP v2.0.1+ (PSP), Cemu (Wii U), RPCS3 (PS3), Xemu (Xbox), Vita3K-Plus (Vita), Flycast (DC), YabaSanshiro (Saturn), melonDS (NDS), RetroArch + cores, and PortMaster.

### Release Assets Retention (Last 3 Versions + OpenABL)
- This Release's **Assets** always include the **last 3 versions** (`ScarabOS-SM8550-RPNova.aarch64-<tag>.img.gz` + `.sha256`) for easy rollback, plus **`ScarabOS-OpenABL-SM8550.zip`** + `.sha256`.

### How to Update vs Clean Re-Image (Cómo Actualizar vs Re-image)
- **Already running ScarabOS or ROCKNIX SM8550 on microSD? → UPDATE IN-PLACE (NO data loss, keeps all ROMs, BIOS, saves & Wi-Fi):**
  1. **From ScarabOS v20261222+ (OTA):** Press `START / M1` → **ScarabOS OTA Updates** → **Download & Stage OTA Update** → **Reboot**.
  2. **From v20261221 / v20261221.2 / ROCKNIX (Manual In-Place Update):** Copy `ScarabOS-SM8550-RPNova.aarch64-*.img.gz` into `/storage/.update/` (via SMB `\\<RP-NOVA-IP>\Update` or SFTP `sftp://root@<IP>/storage/.update`, password `scarab` or `rocknix`), then reboot. ScarabOS automatically updates `SYSTEM` on boot without touching `/storage/roms`!
- **First time installing or starting fresh? → CLEAN RE-IMAGE:**
  1. Download the newest `ScarabOS-SM8550-RPNova.aarch64-*.img.gz` (and `ScarabOS-OpenABL-SM8550.zip` **only** if your RP Nova still has stock Retroid ABL — you never need to flash OpenABL twice).
  2. Flash the `.img.gz` to microSD (U3 / A2 recommended) using **balenaEtcher** or **Raspberry Pi Imager**.
  3. Boot via **OpenABL** → select **ScarabOS (RP Nova)** → ScarabOS expands storage and boots straight into **Scarab UI @ 120 Hz**.
  4. Press **`START` / `M1`** → **Import ROMs & BIOS** to enable **WebDrop (`:8080`)** or auto-import from USB!
