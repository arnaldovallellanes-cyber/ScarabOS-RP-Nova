## ScarabOS for Retroid Pocket Nova (SM8550 / QCS8550)

Bootable microSD Linux gaming image built for the **Retroid Pocket Nova** (Snapdragon 8 Gen 2 / QCS8550, Adreno 740, 4.5" 1280x960 4:3 120 Hz AMOLED).

### OpenABL Bootloader Included (SM8550)
- **OpenABL is always included** both inside the microSD image (`/openabl/`) AND as a standalone downloadable asset (`ScarabOS-OpenABL-SM8550.zip` + `.sha256`).
- Contains: `abl_signed-SM8550.elf`, `backup_abl.sh`, `flash_abl.sh`, and `restore_backup_abl.sh`.
- If you already have OpenABL installed on your RP Nova, just flash the `.img.gz` to your microSD and boot.
- If on stock Retroid ABL: copy `openabl/` to `/sdcard/openabl` in Android, run `backup_abl.sh` as root first (save `abl_a.img` and `abl_b.img` safely on your PC), then run `flash_abl.sh`.

### Highlights
- **Scarab Native Linux Frontend (`scarab-ui`)**: Pure `#000000` Amolith AMOLED 120 Hz UI, procedural Scarab emblem, 24 preconfigured modern & retro systems, `gamelist.xml` + boxart loader + stylized ROM cartridges, and 1-click toggle to EmulationStation.
- **RP Nova Quick Menu (`START` / `M1`)**: SM8550 Power Profiles, `120Hz`/`60Hz` AMOLED refresh toggle, Active Fan Curve, Brightness, Volume, Per-System Emulator Switcher, Sleep, Reboot, and Power Off.
- **Modern ARM64 Emulators**: ARMSX2 v3.0.4+ (PS2), DuckStation Preview ARM64 (PS1), Gopher64 v1.2.6 (N64), Eden Switch launcher (`start_eden.sh`), Dolphin (GC/Wii), Azahar (3DS), PPSSPP (PSP), Cemu (Wii U), RPCS3 (PS3), Xemu (Xbox), Vita3K-Plus (Vita), Flycast (DC), YabaSanshiro (Saturn), melonDS (NDS), RetroArch + cores, and PortMaster.

### Flashing to microSD
1. Download `ScarabOS-SM8550-RPNova.aarch64-*.img.gz` (and `ScarabOS-OpenABL-SM8550.zip` if you have not installed OpenABL yet).
2. Flash the `.img.gz` directly to microSD (U3 / A2 recommended) with **balenaEtcher** or **Raspberry Pi Imager**.
3. Boot via **OpenABL** -> select **Retroid Pocket Nova** -> ScarabOS expands storage and launches straight into **Scarab UI @ 120 Hz**.
4. Copy ROMs into `/storage/roms/<system>` (Switch keys in `/storage/roms/bios/switch/`, games in `/storage/roms/switch/`; SSH root password: `scarab`).
