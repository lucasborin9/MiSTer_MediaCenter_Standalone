> Developed with the help of AI (Anthropic's Claude).

**Next version (not released yet):**

- **HEVC (H.265) files play** instead of giving sound only: smoothly at DVD size; 1080p is too heavy for the ARM, so play those through Jellyfin (the server converts them). See README → Limits.
- **10-bit video** (H.264 Hi10P, HEVC Main 10) goes to the screen through the FPGA's colour conversion instead of the ARM's.

**MMC_Core 1.0** is the first release of MiSTer MediaCenter Standalone: [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter) as a normal core in `_Utility`, running on the **official MiSTer Main** and updated by **Update All**.

**What's in it:**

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
