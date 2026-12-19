> Developed with the help of AI (Anthropic's Claude).

**MMC_Core 1.2.1: Jellyfin subtitles.** A fix for 1.2; the core (`MMC_Core_20261211.rbf`) is unchanged, only the player changed.

- **Subtitles on Jellyfin:** subtitle files next to the video on the server (`film.srt`, `film.eng.srt`...) now show up; before, they never reached the player. Videos that the server converts (HEVC, 10-bit, above DVD size) now have their subtitles too, both separate files and tracks inside the file. They come from the server in the background, so they may appear a moment after the picture. Y (or down) switches between them as before. Picture subtitles (PGS, VobSub) still can't be shown.

**Updating from 1.0, 1.1 or 1.2:** Update All does it; or replace `MMC_Core/mediacenter_core` with the one in the zip. No need to run the setup script again.

**What 1.2 brought: Live TV.**

- **Live TV:** a new source in the source list with old television as channels, like a cable box, from three free services on the internet:
  - **Back When** ([backwhen.stream](https://backwhen.stream/tv)): channels of old TV shows, with their vintage commercials, on a real schedule.
  - **Spelunkr** ([spelunkr.tv](https://spelunkr.tv)): channels that loop films and shows from the Internet Archive on a clock.
  - **Pluto TV**: live channels, at DVD size at most (only in the countries where Pluto TV is available).

  A guide in the style of a 1990s cable TV guide shows what's on now and next. Tuning joins the programme already under way. While watching, up/down or ZL/ZR change channel, any button shows a channel banner at the top (programme, minutes left, what's next, the clock) and B goes back to the guide. See README → Live TV.
- **Quick tuning:** the index of each Internet Archive file played is kept on the SD card, so coming back to a channel takes well under a second to open. The next channels in the direction you zap are prepared while you watch, so zapping to them is quick too. Pluto TV opens only the stream it plays, in about 2–3 s. A channel whose stream stops, or ends before its time, is tuned again by itself.
- **Small videos smooth:** pictures narrower than 640 (480x360, 512x384) or of fewer than 400 lines (640x360) are enlarged while copied and go to the screen through the FPGA's colour conversion instead of the ARM's, so no pictures are lost.
- **https:** the player reads https, so Jellyfin over https works too.
- **X always leaves:** if the player ever stops answering (a server that stalls, a drive that hangs), pressing X still gets you out: after 6 s without an answer the player closes and the MiSTer menu comes back, with no need to reboot.

Some Live TV channels take longer to tune or don't open: the Internet Archive serves the files, and some of its servers are slow or refuse a file at times. These services have no official interface for other players, so a channel may stop working.

**What 1.1 brought:**

- **Smooth Jellyfin streaming:** the player reads the stream in a thread of its own, so a slow moment on the network or the server no longer freezes the picture.
- **Jellyfin brings HD down to DVD size:** anything above DVD size is converted by the server while you watch, to H.264 at 854x480 (1024x576 for 25 fps material).
- **Jumps and fast forward on Jellyfin streams** wait for the first picture at the new place; buttons pressed while waiting are no longer missed.
- **HEVC (H.265) files play** at DVD size; **10-bit video** goes through the FPGA's colour conversion.
- **README → Limits** explains which formats the hardware plays and when to use Jellyfin.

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
