# MiSTer MediaCenter Standalone (MMC_Core)

**English** · [Português (Brasil)](README_PT.md)

[MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter) (MMC) as a **normal core**: `_Utility/MMC_Core` runs on the **official MiSTer Main** and is kept up to date by **Update All**, like any other core. It plays DVDs, Video CDs, Super Video CDs, video files, music and Jellyfin, made for **CRT TVs at 15 kHz**.

**Made for the CRT.** MMC_Core puts the CRT experience first: it is a media player for a 15 kHz TV, like a DVD player or a VCR. The picture goes out in standard definition (480i/576i, or 480p/576p), and smooth playback comes before resolution: anything above DVD size is brought down to it (see [Video formats and the hardware](#video-formats-and-the-hardware)). HDMI is there for convenience and carries the same SD signal; MMC_Core is not an HD media player.

> The code and documentation were written with the help of Claude, Anthropic's AI, and tested on a real MiSTer.

## Differences from MiSTer MediaCenter

| | MiSTer MediaCenter | MMC_Core (this project) |
| --- | --- | --- |
| Main | Its own fork of the Main, which must follow the official one | The official Main, untouched |
| Starting it | Replaces the MiSTer menu | `_Utility` → **MMC_Core**, like any core |
| Updates | Its own update script | **Update All** |
| Settings and CRT Adjust | Screens in the player | The core's **Home menu**, applied live, also during a video |
| Video outputs | Two menu cores (RGB, or S-Video/composite) | **One core**: SCART RGB, S-Video, composite and HDMI |
| HDMI | Scaled to 720p/1080p | The same SD signal as the CRT, like a DVD player: 480i/576i, or 480p/576p |
| Disc put in the drive | Recognized from the MiSTer menu | Played by itself while MMC_Core is running |
| Game discs (Physical Disc) | Yes | No |

What it plays, the controls and Jellyfin are the same as in [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter#readme).

## How it works

- **The core** (`MMC_Core_<date>.rbf`) is the MiSTer framework plus MMC's FPGA parts: the YUV→RGB conversion, the 15 kHz output at 13.5 MHz like a DVD player, the H.264 accelerator (present, but it does not work yet with the official Main: see [Video formats and the hardware](#video-formats-and-the-hardware)), and a small control block in memory through which it talks to the player. The HDMI scaler is left out, so the FPGA is 86% full instead of 94%.
- **The player** (`MMC_Core/mediacenter_core`) is MMC's player on the ARM. It drives the core directly through that control block, without a modified Main.
- **The helper** (`MMC_Core/mmc_core_helper.sh`) runs from boot. It starts the player when MMC_Core loads and stops it when you load another core.

## Installation

**1. Get the files**, either way:

- **With Update All** (recommended): add these lines at the end of `/media/fat/downloader.ini`, then run Update All. Later versions arrive with every update.
  ```ini
  [mister_mediacenter_standalone]
  db_url = https://raw.githubusercontent.com/lucasborin9/MiSTer_MediaCenter_Standalone/db/db.json
  ```
- **By hand:** download `MMC_Core.zip` from [Releases](../../releases) and extract it to the root of the SD card (`/media/fat`).

| File | What it is |
| --- | --- |
| `_Utility/MMC_Core_<date>.rbf` | The core |
| `MMC_Core/mediacenter_core` | The player |
| `MMC_Core/mmc_core_helper.sh` | Starts the player when the core loads |
| `Scripts/MMC_Core_setup.sh` | One-time setup (step 2) |
| `dvdcss/libdvdcss.so.2` | Reads protected DVDs ([VideoLAN libdvdcss](https://www.videolan.org/developers/libdvdcss.html)). Some countries forbid circumventing copy protection: check your local law |

**2. Run Scripts → MMC_Core_setup once.** Update All may not change `linux/` or `MiSTer.ini`, so this script does it:
- it adds the helper to `/media/fat/linux/user-startup.sh`, creating that file if needed;
- it adds `[MMCCORE]` with `direct_video=1` to `MiSTer.ini`, so HDMI gets the SD signal.

Running it again changes nothing. It also moves an install from the test builds (files in `linux/`) to `MMC_Core/`.

**3. Load `_Utility` → MMC_Core.** The first time, map the controller in the core's Home menu, including **ZL/ZR**.

**Video output.** In `[MiSTer]` of `MiSTer.ini`:
- SCART RGB: `composite_sync=1`.
- S-Video or composite: `vga_mode=svideo` (or `cvbs`), and `ntsc_mode=0` (0 NTSC, 1 PAL-60, 2 PAL-M). HDMI shows no usable picture with these two modes.

## Home menu

Press the Home button (or F12) while MMC_Core is running:

| Entry | What it holds |
| --- | --- |
| **Language ►** | Menu language, audio language, subtitles |
| Audio delay | 0.05 s steps |
| Interlaced, Controller layout | As in MiSTer MediaCenter |
| **CRT Adjust ►** | Width, horizontal position, height, vertical position; 15 kHz mode, flicker filter, format, pan & scan; Reset size and position |
| Output | **15 kHz**, or **31 kHz** for HD TVs over HDMI (480p/576p) |

The entries with an arrow open a page, as in the Main's own menus; B or Left goes back.

On number entries **A or R** adds one and **L** takes one away (0, +1, +2… −1, −2…). Every change applies at once and is saved by itself to `/media/fat/linux/mediacenter.ini` two seconds later. That's the same file MiSTer MediaCenter uses, so both share their settings.

Other options go in `mediacenter.ini` as in MMC. `MC_CORE_DISC=0` stops discs from playing by themselves.

## Controls

The same as MiSTer MediaCenter: A open / play-pause, B back, X exit, Y subtitles (disc menu on DVDs), Select format box, Start play/pause, L/R rewind/fast forward, ZL/ZR previous/next file. In DVD menus B goes back one menu, like a remote's Return button. The progress bar stays hidden over DVD menus.

## Live TV

**Live TV** in the source list is old television as channels, like a cable box: a guide in the style of a 1990s cable TV guide, and tuning in joins the programme already under way. The channels come from three free services on the internet:

- **Back When** ([backwhen.stream](https://backwhen.stream/tv)): channels of old TV shows (and their commercials) on a real schedule, from the Internet Archive. Some of its channels are Pluto TV channels.
- **Spelunkr** ([spelunkr.tv](https://spelunkr.tv)): channels that loop films and shows from the Internet Archive on a clock. They are numbered from the next hundred after Back When (201, 202…).
- **Pluto TV**: live channels; the player picks the stream of at most DVD size.

In the guide: up/down choose a channel, left/right or L/R turn a page, **A** watches it, **B** goes back to the sources. While watching: **up/down** or **ZL/ZR** change channel, any button shows the channel banner at the top (number, programme, minutes left, what's next, the clock), **B** goes back to the guide. While a channel tunes the screen stays black with the banner, and up/down keep zapping without waiting for it. There is no pause and no fast forward: it's TV.

The guide is kept in `/media/fat/linux/mmc_livetv/`, so it shows at once next time. It needs the network and the right time on the MiSTer (network time sets it). These services have no official interface for other players: a channel may stop working, Pluto TV is only available in some countries, and its channels carry today's adverts. Only the player is involved: the core and the FPGA are unchanged.

Options in `mediacenter.ini`: `MC_LIVETV=0` hides it; `MC_LIVETV_BACKWHEN=0`, `MC_LIVETV_SPELUNKR=0`, `MC_LIVETV_PLUTO=0` leave a service out; `MC_LIVETV_ADS=0` skips Back When's vintage commercials; `MC_TLS_VERIFY=0` turns off the check of the servers' certificates. The index of each Internet Archive file played (and of the channels next to the one playing) is kept in `/media/fat/linux/mmc_livetv/hdr/` (at most 320 MB, the oldest go first), so tuning back to it starts sooner; `MC_LIVETV_HDRCACHE=0` turns this off.

## Limits

- No HD over HDMI: HDMI carries 480i/576i (or 480p/576p). Many HD TVs accept these; 240p/288p may not be shown.
- Home menu text has no accents, and audio delay moves in 0.05 s steps (the player's Select box has 10 ms steps).
- Game discs (PSX, Saturn, Mega CD…) are not recognized: use MiSTer MediaCenter or the Physical Disc Main for those.
- HDMI with S-Video or composite: when `vga_mode` is `svideo` or `cvbs`, the HDMI port carries that encoded signal too. To use HDMI as well, choose RGB or YPbPr.

### Video formats and the hardware

MMC_Core plays video with the DE10-Nano's ARM, two Cortex-A9 cores at 800 MHz. That is plenty for the size a CRT shows:

- **Up to DVD size** (720x480, 720x576, 1024x576): plays smoothly, in H.264, MPEG-2, MPEG-4/DivX and HEVC (H.265), 10-bit included.
- **Above DVD size** (720p, 1080p, 1080i), in any format: too heavy for the ARM, it stutters, and HEVC above DVD size is unwatchable. A CRT, and HDMI with the same SD signal, could not show the extra detail anyway.
- A hardware decoder for these formats does not fit in the FPGA: the chip is nearly full.

**For HD files, use Jellyfin.** Put them in a Jellyfin library on a PC: MMC asks the server to bring anything above DVD size down to DVD size while you watch (854x480, or 1024x576 for 25 fps material), along with any format it cannot read, so it plays smoothly. Files it already plays well are sent as they are. The PC does the heavy work; hardware encoding in Jellyfin (Dashboard → Playback → Transcoding) keeps it light. Or convert the files once on a computer to H.264 at DVD size.

## Reporting a problem

Open an [Issue](../../issues) with what you did, the video output you use and these files, copied before switching off (`/tmp` is cleared at every restart): `/tmp/mmc_core.log` and `/tmp/mmc_core_helper.log`. For a Live TV channel that tunes slowly, add `MC_NET_LOG=1` to `mediacenter.ini` first: the log then shows each connection and request while tuning.

## For developers

- **Core:** the `mmc_core` revision of `fpga/menu` (`mmc_core.sv`, `rtl/mc_ctl.sv`; `MISTER_DEBUG_NOHDMI` and `MISTER_DISABLE_VGA_SCALER`). `.github/workflows/fpga_mmc_core.yml` builds it with 16 fitter seeds: use a seed whose setup and hold slack are positive at 100 °C and −40 °C, and write it in `mmc_core.qsf`.
- **Player:** `make mediacenter_core` (MMC's player with `MC_CORE_LINK`: `core_link.c`, `core_osd.c`), built by `.github/workflows/build.yml`. The control block is at `0x23D00000`.
- **Update All database:** `tools/mediacenter/mmc_core_db.sh <sd_dir> <base_url> > db.json`. The `db` branch holds `db.json` and the files it lists.

## Thanks and license

MiSTer MediaCenter was created by **bonna79** ([original project](https://github.com/bonna79/MiSTer_MediaCenter)): the player, the 15 kHz output and the H.264 accelerator are their work. CRT Adjust comes from **Umberto Parisi**'s (rmonic79) [MiSTer CRT Adjust](https://github.com/rmonic79/MiSTer-CRT-Adjust). It builds on [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer) and the MiSTer framework, and uses FFmpeg, libdvdread, libdvdnav and libxmp. License: GPL-3.0: see [LICENSE](LICENSE) and [NOTICE](NOTICE).
