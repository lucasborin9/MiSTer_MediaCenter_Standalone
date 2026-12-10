# MiSTer MediaCenter (MMC): Standalone (experimental)

> **This is an experiment, not the real MiSTer MediaCenter.** It tests MMC as a normal
> core (`_Utility/MMC_Core`) plus a helper program, running on the **official** MiSTer Main
> instead of a forked one. It has no releases. For the working player, use
> [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter).

**English** · [Italiano](README_IT.md) · [Português (Brasil)](README_PT.md)

<p align="center"><img src="docs/mmc.png" alt="MiSTer Media Center: DVD, MP3, DivX, Video CD, Super Video CD, CD Audio, H.264 1080p, Jellyfin" width="720"></p>

MiSTer MediaCenter turns the MiSTer FPGA (DE10-Nano) into a media player for DVDs, Video CDs, Super Video CDs, video files, music and a Jellyfin server. It is built for standard-definition video on **CRT TVs at 15 kHz** (576i/480i, as from a real DVD player) and on LCD TVs over HDMI, both at the same time.

> The code and documentation were written with the help of Claude, Anthropic's AI, and tested on real MiSTers.

## Why this fork

This is a fork of [bonna79/MiSTer_MediaCenter](https://github.com/bonna79/MiSTer_MediaCenter) 4.6.3. The original project made MMC; this fork adds:

- **S-Video and composite CRTs.** A second menu core, `menu_mediacenter_yc.rbf`, sends the 15 kHz picture as Y/C (S-Video) or composite instead of SCART RGB. The FPGA has no room for the H.264 accelerator, the Y/C encoder and the VGA scaler output together, so this core leaves out the scaler output on the analog pins, which MMC does not use. The Main picks the core by itself from `vga_mode` in `MiSTer.ini`: `svideo` or `cvbs` loads the Y/C core, anything else the RGB one. Tested on a CRT.
- **English first, plus Brazilian Portuguese.** Menus, scripts and DVD audio/subtitles default to English. Italian, Spanish, French, German, Japanese, Simplified Chinese and now Brazilian Portuguese are a choice in Settings.
- **New controls.** Button letters shown as on a Switch or an Xbox pad; A and Start play and pause; B hides the on-screen controls before asking to leave; ZL/ZR jump to the previous or next file; the next video in a folder starts by itself; leaving MMC asks for confirmation. See [Controls](#controls).
- **Main kept up to date** with the official [MiSTer Main](https://github.com/MiSTer-devel/Main_MiSTer). MMC replaces the MiSTer menu, so it must follow the official Main's fixes and core updates. Last sync: 6 December 2026 (release 20261203 plus later fixes).
- **Updates from this fork.** `Update_Mister_Media_Center.sh` downloads this fork's releases. Until the fork publishes its first release, the script stops with "GitHub does not answer" and changes nothing.

The detailed history of the original versions (1.0 to 4.6.3, with their test results) is in the [original project](https://github.com/bonna79/MiSTer_MediaCenter).

## What it plays

| Disc or file | How it starts | Features |
| --- | --- | --- |
| DVD-Video, protected originals included | By itself when the disc goes in | Menus, chapters, audio tracks, subtitles, fast forward/rewind |
| Video CD 1.0–2.0, Super Video CD | By itself when the disc goes in | PBC menus, chapters, audio tracks |
| Data DVDs with DivX, MP4, MP3… | The file list opens by itself | As files |
| DivX, Xvid, MP4, MKV, MPEG, VOB video | From the source list (SD, USB, network) | Audio tracks, text subtitles, chapters, fast forward/rewind |
| DVD `.iso` and `VIDEO_TS` folders, Super Video CD `.bin`/`.cue` | From the source list | As the disc, with menus |
| MP3, Ogg, Opus, FLAC, WAV, AAC; MOD, XM, S3M, IT and other tracker modules | From the source list | Audio screen with equalizer; a folder plays as an album |
| Audio CDs and audio `.bin`/`.cue` images | By itself (unless `AUDIOCD=` says otherwise) | Gapless tracks, CD-Text names |
| Movies, series and music from [Jellyfin](#jellyfin) | Source list → Jellyfin | Original file when possible, resume where you stopped |
| PSX, Saturn, Mega CD, PC Engine CD… games | By itself, with the `_Physical Disc Cores` | Handled by the [Physical Disc](#games-mister-physical-disc) Main |

CD-Rs with DivX or MP3 do not start by themselves: open them from the source list → **Disc in the drive**.

**Recommended resolutions.** DVD, Video CD and DivX (up to 720x576) play perfectly. 8-bit H.264 up to 1280x720 is smooth, and progressive 8-bit H.264 from 1024x400 up to 2048x1088 (720p, 810p, 1080p, films such as 1728x720) is smooth thanks to the H.264 accelerator in the FPGA. Other HD video, 10-bit H.264 (Hi10p) and HEVC play with clean sound but drop many pictures: the ARM has no hardware video decoder. Convert those to DVD resolution or 8-bit H.264 (for example with HandBrake). On a CRT, high definition brings nothing anyway.

## Installation

### 1. Copy the files

Download `MiSTer_MediaCenter.zip` from [Releases](../../releases) and extract it to the root of the SD card (`/media/fat`): its folders already match the SD card. Always update all the files together, then restart the MiSTer.

| File | On the SD card | What it is |
| --- | --- | --- |
| `MiSTer_MediaCenter` | `/media/fat/` | The Main used in the MiSTer menu: recognizes discs, opens the player, starts game cores |
| `mediacenter` | `/media/fat/linux/` | The player |
| `menu_mediacenter.rbf` | `/media/fat/linux/` | Menu core for SCART RGB: 15 kHz output, colour conversion, H.264 accelerator |
| `menu_mediacenter_yc.rbf` | `/media/fat/linux/` | Menu core for S-Video/composite (used with `vga_mode=svideo` or `cvbs`) |
| `Mister_Media_Center.sh` | `/media/fat/Scripts/` | Opens MMC from **Scripts** |
| `Update_Mister_Media_Center.sh` | `/media/fat/Scripts/` | Installs or updates MMC from GitHub |
| `Mister_Media_Center.mgl` | `/media/fat/_Utility/` | Opens MMC from the core list (**Utility** folder) |
| `libdvdcss.so.2` | `/media/fat/dvdcss/` | Reads protected DVDs ([VideoLAN libdvdcss](https://www.videolan.org/developers/libdvdcss.html)). Some countries forbid circumventing copy protection: check your local law. Without it only unprotected DVDs play |
| `MMC_MiSTer_ini.txt` | `/media/fat/` | The lines to copy into `MiSTer.ini` (not a `MiSTer.ini` itself) |

The official Main (`/media/fat/MiSTer`) is left untouched: the other cores keep using it.

**With the update script.** `Update_Mister_Media_Center.sh` installs everything on a MiSTer without MMC, or replaces only the changed files. Start it from **Scripts**: it checks the download (size, GitHub's sha256, zip test), keeps the replaced files in `/media/fat/linux/mmc_backup`, asks for a restart when the Main or a core changed, and never touches `MiSTer.ini` or `mediacenter.ini`. If something goes wrong it stops before changing anything; its log is `/tmp/Update_Mister_Media_Center.log`. To get the script the first time, copy it to `/media/fat/Scripts` or run over ssh:

```
cd /media/fat/Scripts && curl -sSfL --cacert /etc/ssl/certs/cacert.pem -O https://raw.githubusercontent.com/lucasborin9/MiSTer_MediaCenter/main/Scripts/Update_Mister_Media_Center.sh
```

Development builds are on the [Actions](../../actions) page: **Build MiSTer MediaCenter** gives `MiSTer_MediaCenter` and `mediacenter_arm`; the menu cores come from **Build MediaCenter menu core** (RGB) and **Menu core, Y/C (S-Video) revision** (Y/C).

### 2. Edit `/media/fat/MiSTer.ini`

```ini
[MiSTer]
vga_scaler=0          ; VGA carries the core's 15 kHz signal, not the scaler's
forced_scandoubler=0  ; the CRT gets 15 kHz
composite_sync=1      ; SCART cables only
video_mode=0          ; HDMI resolution, e.g. 0 = 1280x720
; S-Video or composite CRT (Y/C core):
;vga_mode=svideo      ; or cvbs
;ntsc_mode=0          ; 0 NTSC, 1 PAL-60, 2 PAL-M

[menu]
main=MiSTer_MediaCenter
PHYSICAL_DISC_BOOT=1  ; optional: start the disc already in the drive at power-on

[A0CD-*]
main=MiSTer_Physical-CD
```

> ⚠️ `main=MiSTer_MediaCenter` goes **only** in `[menu]`, never in `[MiSTer]`. Each section takes a single `main=` line.

> ⚠️ Do not put `vga_scaler=1`, `video_mode`, `direct_video` or other scaler options in `[menu]`: they would apply where MMC runs. **With `direct_video=1`** (HDMI→VGA converters, external scalers such as RetroTINK) MMC cannot use its own CRT output: VGA gets the scaler's picture and CRT Adjust has no effect. For a 15 kHz CRT on the DB-15 analog output keep `direct_video=0`.

Optional lines in `[menu]`:

| Setting | Effect |
| --- | --- |
| `DVD=MEDIACENTER`, `HYBRID` or `FPGA` | What opens DVD-Video (default MMC; the [MiSTer_DVD](https://github.com/owenb321/MiSTer_DVD) core if MMC is not installed) |
| `AUDIOCD=MEDIACENTER`, `PSX`, `A0CD-Saturn`, `A0CD-MegaCD`, `MISTERHIFI`… | What plays audio CDs (default MMC). `A0CD-MegaCD` shows CD+G karaoke |
| `PHYSICAL_DISC_MGL=0` | Turns automatic disc detection off |

Restart the MiSTer after the changes.

### 3. Player settings (optional)

The common settings are on the **Settings** page of the source list, which writes `/media/fat/linux/mediacenter.ini` by itself: menu language, audio and subtitle language, audio delay, interlaced, controller layout, and the link to CRT Adjust. You can also edit the file by hand, one `KEY=value` per line; only the lines you need.

| Setting | Effect |
| --- | --- |
| `MC_LANG=pt` | Menu language. Without it: English. `it`, `es`, `fr`, `de`, `ja`, `zh`, `pt` |
| `MC_AUDIO_LANG=en`, `MC_SUB_LANG=en` | Preferred audio and subtitle language for DVDs and files (`it`, `en`, `fr`, `de`, `es`, `ja`, `pt`; `MC_SUB_LANG=off` turns subtitles off) |
| `MC_PAD_LAYOUT=xbox` | Button letters on screen as on an Xbox pad (A/B and X/Y swapped); the buttons keep their place and job. Without it: Switch letters |
| `MC_AV_OFFSET=0.05` | Moves the sound later (positive) or earlier (negative), in seconds |
| `MC_FIELDS=1` | Interlaced video reaches the CRT as whole fields, as from a DVD player (the HDMI scaler blends them). **Recommended with a CRT** |
| `MC_CRT_HSIZE`, `_HPOS`, `_VSIZE`, `_VPOS`, `_MODE`, `_FILTER`, `_ASPECT`, `_PANSCAN` | Written by [CRT Adjust](#crt-adjust) |
| `MC_JELLYFIN=http://192.168.0.10:8096` | Jellyfin server address, if it is not found by itself; `MC_JELLYFIN=0` hides Jellyfin |
| `MC_JELLYFIN_USER`, `MC_JELLYFIN_PASS` | Jellyfin sign-in by user and password instead of Quick Connect |
| `MC_SPLASH=0` | No MMC picture at start |
| `MC_MENU_HD=1` | Lists at 1280x720 instead of drawn for the CRT |
| `MC_AUDIO_W=720`, `MC_AUDIO_SIMPLE=1` | Audio screen full width, or the old simple screen |
| `MC_NOACC=1`, `MC_NOYUV=1`, `MC_NOZC=1` | Turn off the H.264 accelerator, the FPGA colour conversion, or the FPGA copy of 1080p pictures |
| `MC_NOBOOTWAIT=1`, `MC_NOPRIO=1`, `MC_NOPAUSE=1` | Right after power-on, start without waiting for the MiSTer's start-up; do not give the video priority; do not pause MiSTer Remote during the video |
| `MC_VCD_OLD=1` | Video CDs with the old player |
| `MC_DIAG=0` | No diagnosis lines in the log |

## Controls

Use the controller with the MiSTer menu mapping, which names the buttons by place like a Switch pad: A on the right, B at the bottom, X at the top, Y on the left. The buttons always work by place: the right one confirms, the bottom one goes back, the top one exits. **Controller layout** only changes the letters shown on screen: with **Xbox**, the same right button is shown as B, the bottom one as A, the top one as Y and the left one as X. The table uses the Switch letters. The keyboard and the TV remote (HDMI-CEC) do not change.

| Button | In the lists | During playback |
| --- | --- | --- |
| A | Open | Play / pause |
| Start | | Play / pause |
| B | Back | Controls on screen: hide them; otherwise ask to go back to the list (A confirms) |
| X | Exit MMC (A confirms) | Back to the list (A confirms) |
| Y | | Next subtitle; on DVDs and Video CDs: disc menu |
| Select | | Box with Format, Audio delay and Interlaced; with music: screen saver |
| ◄ ► | Page | Chapter; without chapters jump 60 s; music: track |
| ▲ | Up | Next audio track (or stereo/left/right) |
| ▼ | Down | Next subtitle (off, then each one) |
| L / R | | Rewind / fast forward |
| L2 / R2 (ZL / ZR) | | Previous / next file in the folder or Jellyfin list |

- **Playing on:** when a video ends, the next video of the folder starts, until the last one; music folders play as albums. Jellyfin does the same with a list's episodes, except in Continue watching.
- **ZL/ZR** are read straight from the pad (Switch, 8BitDo and PlayStation pads), because the MiSTer menu mapping has no L2/R2. Xbox analog triggers are not read.
- **DVD menus:** the D-pad picks the button, A or Start confirms, Y or B return to the film. **Video CD menus:** ▲▼ pick, A starts, Start opens the default entry; B goes back to the first menu.
- **Format box (Select):** ▲▼ pick the row, ◄► change it. *Format*: Auto, 4:3, 16:9, Cinema 1.85:1, Anamorphic 2.35:1, Full, Pan & scan. *Audio delay*: in 10 ms steps; the film pauses while you change it, A applies and saves. *Interlaced*: Yes/No. Choices are saved.
- **Subtitles:** DVD subtitles, text tracks in MKV (SRT, ASS, WebVTT) and MP4, and external `.srt`, `.ass`, `.ssa`, `.vtt` files next to the video (`film.srt`, `film.en.srt`). Picture subtitles in files (PGS, VobSub) are not supported.
- **Audio screen:** waves, time and a 6-band equalizer with volume; Y opens the equalizer (saved in `/media/fat/linux/mediacenter_eq.cfg`), Select turns the screen saver on.

## Video output and CRT

- **HDMI:** the FPGA scaler enlarges the video to `video_mode`, with the right shape and black bars.
- **15 kHz CRT (VGA/SCART, or S-Video/composite with the Y/C core):** the menu core generates the CRT signal itself, at 13.5 MHz and 720 pixels per line like a DVD player. PAL DVDs and 25/50 fps videos go out at 576i, NTSC DVDs and 23.976/29.97/59.94 fps videos at 480i, and the lists at 480i (576i with `menu_pal=1`). The picture never tears, and 16:9 films get letterbox bars.

### CRT Adjust

Source list → **CRT Adjust (size and position)** fits the picture to your CRT without opening the TV. A test picture with a red border appears; adjust until the border touches the screen edges. It only affects the 15 kHz output; the sync never changes, so the CRT keeps lock.

| Entry | Values |
| --- | --- |
| Width, Horiz. position, Height, Vert. position | ◄► one step, L/R four steps |
| 15 kHz mode | **Auto** (from the disc or the frame rate), or fixed 576i, 288p, 480i, 240p |
| Flicker filter | **Auto** (on for interlaced lists, off for video), Off, On |
| Format | Auto, Full, 4:3, 16:9, Anamorphic 2.35:1, Cinema 1.85:1 (HDMI too) |
| Pan & scan | CRT only: fill the height, cut the sides |

A saves, B exits without saving, Y resets. **Measured** shows the mode actually coming out of the core (also in `/tmp/mediacenter.log`). CRT Adjust comes from Umberto Parisi's (rmonic79) [MiSTer CRT Adjust](https://github.com/rmonic79/MiSTer-CRT-Adjust).

## Jellyfin

MMC connects to an official [Jellyfin](https://jellyfin.org) server on your home network (for example on the Mac or PC with your movies and music): source list → **Jellyfin**.

- **Server:** found on the network by itself, or set `MC_JELLYFIN=` in `mediacenter.ini`. To install it, see the [Jellyfin documentation](https://jellyfin.org/docs/general/installation/).
- **First sign-in:** MMC shows a 6-digit code: in Jellyfin open **Profile → Quick Connect** and type it (Quick Connect is enabled in **Dashboard → General**). Or use `MC_JELLYFIN_USER`/`MC_JELLYFIN_PASS`. The key is kept in `/media/fat/linux/mediacenter_jellyfin.cfg`: delete it to disconnect the MiSTer.
- **What arrives:** the original file when MMC can play it (H.264 up to 1080p 8-bit, MPEG-2, DivX, VC-1; AC3, DTS, AAC, MP3, FLAC…), with the FPGA accelerator as for local files. HEVC, AV1, VP9, 10-bit, 4K and TrueHD are converted by the server to H.264: 1080p at 8 Mbit/s up to 25 fps, otherwise 720p at 6 Mbit/s (at most 30 fps). Converting needs a reasonably powerful computer.
- **Continue watching:** MMC and Jellyfin share the position where you stopped.

## Games: MiSTer Physical Disc

Game discs are read by Anime0t4ku's [MiSTer Physical Disc](https://github.com/Anime0t4ku/Main_MiSTer_Physical_Disc) Main (`MiSTer_Physical-CD`, downloaded from its own project into `/media/fat/`). MMC recognizes the disc in the menu and starts the right `_Physical Disc Cores` core; the `[A0CD-*]` line in `MiSTer.ini` hands that core to the Physical Disc Main (Q subchannel, PSX LibCrypt, Mega CD CD+G, CHD images). The MiSTer switches between the two Mains by itself.

- Without the `[A0CD-*]` section games start but the disc is not read. If the Physical Disc Main has another file name, use that name. Its options (such as `MEGACD_SUBCODE_LOG`) go in `[A0CD-*]`.
- If you insert a DVD during a game, go back to the menu: MMC recognizes it there.
- **If the CRT shows "If you see this, then you need to modify MiSTer.ini" after a game,** the Physical Disc Main is still running the menu with the stock menu core. Start **Mister_Media_Center** from Scripts: it restarts the MMC Main ("Restarting the MiSTer MediaCenter Main"). Then start it once more and the player opens normally.
- Dumping games to CHD and back to CD-R is done by the separate [MiSTer-Disc-Tools](https://github.com/bonna79/MiSTer-Disc-Tools).

## How it works

The ARM (dual Cortex-A9, Linux) reads and decodes; the FPGA shows.

- **The Main** is the official MiSTer Main plus disc detection, the `fb_cmd3` commands the player uses for its frame buffer and the CRT, the measurement of the 15 kHz output, and the choice of MMC's menu core (RGB or Y/C) every time the menu loads.
- **The player** reads DVDs (libdvdnav, libdvdcss), Video CDs and files, decodes with FFmpeg on both ARM cores, follows the audio clock, draws subtitles and controls, and writes each picture in YUV to a frame buffer shared with the FPGA.
- **The menu core** is the MiSTer menu core plus the YUV→RGB conversion, the `mc_out` 15 kHz output with CRT Adjust, and the H.264 accelerator: for progressive 8-bit H.264 from 1024x400 to 2048x1088 the FPGA parses CABAC and rebuilds the pictures, so the ARM only sends compressed data. The FPGA is 94% full. Details: [accelerator technical sheet](docs/TECHNICAL_SHEET_ACCELERATOR_EN.md) ([Italiano](docs/SCHEDA_TECNICA_ACCELERATORE_IT.md)).

## Reporting a problem

Open an [Issue](../../issues) with: what you did (disc or file, title, PAL/NTSC); photos or a video of the screen; the files `/tmp/mediacenter.log`, `/tmp/mediacenter_main.log` and `/tmp/mediacenter_crt`, copied before switching off (`/tmp` is cleared at every restart); the video output used and the `MiSTer.ini` lines you changed.

## For developers

**Building.** `.github/workflows/build.yml` builds the Main and the player on every push (ARM GCC 10.2); a commit with `[release]` or a `v*` tag publishes the zip, versioned by `VERSION`. `fpga.yml` builds the RGB menu core (`fpga/menu`, Quartus 17.0.2); the Y/C core is the `menu_yc` revision (`quartus_sh --flow compile menu -c menu_yc`), and `fpga_yc.yml` builds it over 16 fitter seeds to find one that meets timing. Locally, `make` builds the Main; the player needs FFmpeg 6.1.2, libdvdread 6.1.3, libdvdnav 6.1.1 and libxmp 4.6.3 built statically for ARM:

```sh
git clone --depth 1 -b n6.1.2 https://github.com/FFmpeg/FFmpeg.git ffmpeg-src
tools/mediacenter/build_ffmpeg.sh ffmpeg-src ffmpeg-arm
curl -fsSL https://download.videolan.org/pub/videolan/libdvdread/6.1.3/libdvdread-6.1.3.tar.bz2 | tar -xj
curl -fsSL https://download.videolan.org/pub/videolan/libdvdnav/6.1.1/libdvdnav-6.1.1.tar.bz2 | tar -xj
tools/mediacenter/build_dvdnav.sh libdvdread-6.1.3 libdvdnav-6.1.1 dvdnav-arm
curl -fsSLO http://archive.ubuntu.com/ubuntu/pool/universe/libx/libxmp/libxmp_4.6.3.orig.tar.gz && tar -xzf libxmp_4.6.3.orig.tar.gz
tools/mediacenter/build_libxmp.sh libxmp-4.6.3 xmp-arm
make mediacenter FFMPEG=$PWD/ffmpeg-arm DVDNAV=$PWD/dvdnav-arm XMP=$PWD/xmp-arm
```

**Keeping the Main up to date.** The repository shares its history with [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer): add it as a remote, `git fetch`, and merge its `master`. MMC's own changes are mostly in `user_io.cpp` (menu-core choice), `fpga_io.cpp` (menu-core redirect), `input.cpp`, `video.cpp` and `support/physical_disc/`.

**Testing.** `mediacenter --bench <file>` (or `/dev/sr0`) measures decoding speed on the first minute: above 100% of real time plays smoothly. `MC_TEST=...` runs without screen or controller (simulated keys, pictures saved to `/tmp/mc_<seconds>.ppm`). Other test switches: `MC_ARMSCALE`, `MC_NOVSYNC`, `MC_SLOWDRAW`, `MC_DEBUG` (DVD navigation log), `MC_FULLQUALITY`, and for the accelerator `MC_ACC_RING=so`, `MC_NODEBLOCK`, `MC_NOCABAC`, `MC_NOCOREOSD`, `MC_ACC_COPY`.

## Thanks

- **bonna79**, creator of [MiSTer MediaCenter](https://github.com/bonna79/MiSTer_MediaCenter). The player, the Main changes, the 15 kHz output and the H.264 accelerator are their work; this fork only builds on it. Thank you!
- **rgm**, who tested the original project on real hardware.
- **Umberto Parisi** (rmonic79) of [I Beceri Videoludici](https://youtube.com/@rmonic79_ibecerivideoludici), whose [MiSTer CRT Adjust](https://github.com/rmonic79/MiSTer-CRT-Adjust) made CRT Adjust possible.
- **Max Riptide** for tests and suggestions, **mad4gith** for ideas, **FDA** for technical support on the FPGA core's timing.

## Origin and license

MiSTer MediaCenter derives from [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer), the MiSTer menu core and Anime0t4ku's Physical Disc support. It uses FFmpeg, libdvdread, libdvdnav and libxmp; the Japanese and Chinese characters come from Noto Sans CJK (SIL Open Font License 1.1). License: GPL-3.0, like the projects it derives from: see [LICENSE](LICENSE) and [NOTICE](NOTICE).
