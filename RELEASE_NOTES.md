> Developed with the help of AI (Anthropic's Claude).

**MMC_Core 1.0.1** is a fix for the player; the core (`MMC_Core_20261211.rbf`) is the same as in 1.0.

- **HEVC (H.265) files play** instead of giving sound only: smoothly at DVD size. 1080p HEVC is too heavy for the DE10-Nano's ARM: play it through Jellyfin.
- **10-bit video** (H.264 Hi10P, HEVC Main 10) goes to the screen through the FPGA's colour conversion instead of the ARM's.
- **Jellyfin converts more:** HD video the FPGA does not accelerate (1080i, HD MPEG-2, VC-1, DivX above DVD size) is now converted by the server to progressive H.264, like HEVC and 10-bit, instead of stuttering on the ARM.
- **README → Limits** explains which formats the hardware plays and when to use Jellyfin.

**Updating from 1.0:** Update All does it; or replace `MMC_Core/mediacenter_core` with the one in the zip. No need to run the setup script again.

**About MMC_Core:** [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter) as a normal core in `_Utility`, running on the **official MiSTer Main** and updated by **Update All**. What 1.0 brought:

- **One core for every output:** SCART RGB, S-Video, composite, and HDMI. HDMI carries the same SD signal as the CRT, like a DVD player: 480i/576i, or 480p/576p with Output → 31 kHz.
- **Settings in the core's Home menu**, grouped as in the player (Language ► and CRT Adjust ► open their own pages), applied live (also during a video) and saved by themselves to `mediacenter.ini`, shared with MiSTer MediaCenter. On number entries A or R add one, L takes one away.
- **Discs play by themselves** while MMC_Core is running (`MC_CORE_DISC=0` turns this off).
- **DVD menus:** B goes back one menu; the progress bar stays hidden over the menu.
- **ZL/ZR** for the previous/next file (map them once in the core's controller setup).
- Without the HDMI scaler, the FPGA is 86% full instead of 94%.

**Installing**

1. Either add this to the end of `/media/fat/downloader.ini` and run Update All:
   ```ini
   [mister_mediacenter_standalone]
   db_url = https://raw.githubusercontent.com/lucasborin9/MiSTer_MediaCenter_Standalone/db/db.json
   ```
   or extract `MMC_Core.zip` to the root of the SD card (`/media/fat`).
2. Run **Scripts → MMC_Core_setup** once. It adds the helper to `linux/user-startup.sh` and `[MMCCORE] direct_video=1` to `MiSTer.ini`, which Update All may not change. It also moves files from the test builds out of `linux/`.
3. Load **_Utility → MMC_Core**.

| File | On the SD card |
| --- | --- |
| `MMC_Core_20261211.rbf` | `/media/fat/_Utility/` |
| `mediacenter_core`, `mmc_core_helper.sh` | `/media/fat/MMC_Core/` |
| `MMC_Core_setup.sh` | `/media/fat/Scripts/` |
| `libdvdcss.so.2` | `/media/fat/dvdcss/` |

**Not included:** HD over HDMI, and game discs (Physical Disc). For those, use MiSTer MediaCenter.

Tested on a real MiSTer. Full details: [README](https://github.com/lucasborin9/MiSTer_MediaCenter_Standalone#readme).
