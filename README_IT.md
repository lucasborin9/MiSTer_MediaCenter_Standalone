# MiSTer MediaCenter Standalone (MMC_Core)

[English](README.md) · **Italiano** · [Português (Brasil)](README_PT.md)

<p align="center"><img src="docs/mmc.png" alt="MiSTer Media Center: DVD, MP3, DivX, Video CD, Super Video CD, CD Audio, H.264 1080p, Jellyfin" width="720"></p>

[MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter) (MMC) come **core normale**: `_Utility/MMC_Core` gira sul **Main ufficiale del MiSTer** e viene aggiornato da **Update All**, come ogni altro core. Riproduce DVD, Video CD, Super Video CD, file video, musica e Jellyfin, pensato per i **televisori CRT a 15 kHz**.

> Il codice e la documentazione sono stati scritti con l'aiuto di Claude, l'IA di Anthropic, e provati su un MiSTer vero.

## Differenze da MiSTer MediaCenter

| | MiSTer MediaCenter | MMC_Core (questo progetto) |
| --- | --- | --- |
| Main | Un proprio fork del Main, che deve seguire quello ufficiale | Il Main ufficiale, non modificato |
| Avvio | Sostituisce il menu del MiSTer | `_Utility` → **MMC_Core**, come ogni core |
| Aggiornamenti | Uno script di aggiornamento proprio | **Update All** |
| Impostazioni e Regola CRT | Schermate nel player | Il **menu Home** del core, applicate subito, anche durante un video |
| Uscite video | Due core di menu (RGB, oppure S-Video/composito) | **Un solo core**: SCART RGB, S-Video, composito e HDMI |
| HDMI | Scalato a 720p/1080p | Lo stesso segnale SD del CRT, come un lettore DVD: 480i/576i, oppure 480p/576p |
| Disco inserito nel lettore | Riconosciuto dal menu del MiSTer | Parte da solo mentre MMC_Core è aperto |
| Dischi di giochi (Physical Disc) | Sì | No |

Cosa riproduce, i comandi e Jellyfin sono gli stessi di [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter#readme).

## Come funziona

- **Il core** (`MMC_Core_<data>.rbf`) è il framework del MiSTer più le parti FPGA di MMC: la conversione YUV→RGB, l'uscita 15 kHz a 13,5 MHz come un lettore DVD, l'acceleratore H.264 e un piccolo blocco di controllo in memoria con cui parla al player. Lo scaler HDMI è escluso, quindi l'FPGA è pieno all'86% invece che al 94%.
- **Il player** (`MMC_Core/mediacenter_core`) è il player di MMC sull'ARM. Comanda il core direttamente tramite quel blocco di controllo, senza un Main modificato.
- **L'helper** (`MMC_Core/mmc_core_helper.sh`) gira dall'avvio. Apre il player quando si carica MMC_Core e lo chiude quando carichi un altro core.

## Installazione

**1. Prendi i file**, in uno di questi modi:

- **Con Update All** (consigliato): aggiungi queste righe in fondo a `/media/fat/downloader.ini`, poi avvia Update All. Le versioni successive arrivano a ogni aggiornamento.
  ```ini
  [mister_mediacenter_standalone]
  db_url = https://raw.githubusercontent.com/lucasborin9/MiSTer_MediaCenter_Standalone/db/db.json
  ```
- **A mano:** scarica `MMC_Core.zip` da [Releases](../../releases) ed estrailo nella radice della scheda SD (`/media/fat`).

| File | Cos'è |
| --- | --- |
| `_Utility/MMC_Core_<data>.rbf` | Il core |
| `MMC_Core/mediacenter_core` | Il player |
| `MMC_Core/mmc_core_helper.sh` | Apre il player quando si carica il core |
| `Scripts/MMC_Core_setup.sh` | Configurazione da fare una volta (passo 2) |
| `dvdcss/libdvdcss.so.2` | Legge i DVD protetti ([VideoLAN libdvdcss](https://www.videolan.org/developers/libdvdcss.html)). Alcuni paesi vietano di aggirare la protezione dalla copia: verifica la legge del tuo paese |

**2. Avvia una volta Scripts → MMC_Core_setup.** Update All non può modificare `linux/` né `MiSTer.ini`, quindi lo fa questo script:
- aggiunge l'helper a `/media/fat/linux/user-startup.sh`, creando il file se serve;
- aggiunge `[MMCCORE]` con `direct_video=1` a `MiSTer.ini`, così l'HDMI riceve il segnale SD.

Riavviarlo non cambia nulla. Sposta anche un'installazione delle versioni di prova (file in `linux/`) in `MMC_Core/`.

**3. Carica `_Utility` → MMC_Core.** La prima volta, mappa il controller nel menu Home del core, compresi **ZL/ZR**.

**Uscita video.** In `[MiSTer]` di `MiSTer.ini`:
- SCART RGB: `composite_sync=1`.
- S-Video o composito: `vga_mode=svideo` (oppure `cvbs`) e `ntsc_mode=0` (0 NTSC, 1 PAL-60, 2 PAL-M). Con questi due modi l'HDMI non dà un'immagine utilizzabile.

## Menu Home

Premi il tasto Home (o F12) mentre MMC_Core è aperto:

| Gruppo | Voci |
| --- | --- |
| CRT | Modo 15 kHz, filtro anti-sfarfallio, formato, pan & scan, dimensione e posizione H/V, Reset CRT adjust |
| Impostazioni | Lingua dei menu, lingua di audio e sottotitoli, ritardo audio (passi di 0,05 s), interlacciato, disposizione del controller |
| Output | **15 kHz**, oppure **31 kHz** per i televisori HD via HDMI (480p/576p) |

Sulle voci con numero **A o R** aggiunge uno e **L** toglie uno (0, +1, +2… −1, −2…). Ogni modifica vale subito e viene salvata da sola in `/media/fat/linux/mediacenter.ini` due secondi dopo. È lo stesso file di MiSTer MediaCenter, quindi i due condividono le impostazioni.

Le altre opzioni vanno in `mediacenter.ini` come in MMC. `MC_CORE_DISC=0` impedisce ai dischi di partire da soli.

## Comandi

Gli stessi di MiSTer MediaCenter: A apri / play-pausa, B indietro, X esci, Y sottotitoli (menu del disco sui DVD), Select riquadro formato, Start play/pausa, L/R indietro/avanti veloce, ZL/ZR file precedente/successivo. Nei menu dei DVD B torna indietro di un menu, come il tasto Return di un telecomando. La barra di avanzamento resta nascosta sopra i menu dei DVD.

## Limiti

- Niente HD via HDMI: l'HDMI porta 480i/576i (oppure 480p/576p). Molti televisori HD li accettano; 240p/288p potrebbe non essere mostrato.
- Il testo del menu Home non ha accenti, e il ritardo audio si sposta a passi di 0,05 s (il riquadro Select del player ha passi di 10 ms).
- I dischi di giochi (PSX, Saturn, Mega CD…) non vengono riconosciuti: per quelli usa MiSTer MediaCenter o il Main Physical Disc.

## Segnalare un problema

Apri una [Issue](../../issues) con cosa hai fatto, l'uscita video che usi e questi file, copiati prima di spegnere (`/tmp` si svuota a ogni riavvio): `/tmp/mmc_core.log` e `/tmp/mmc_core_helper.log`.

## Per gli sviluppatori

- **Core:** la revisione `mmc_core` di `fpga/menu` (`mmc_core.sv`, `rtl/mc_ctl.sv`; `MISTER_DEBUG_NOHDMI` e `MISTER_DISABLE_VGA_SCALER`). `.github/workflows/fpga_mmc_core.yml` la compila con 16 seed del fitter: usa un seed con slack di setup e hold positivo a 100 °C e −40 °C, e scrivilo in `mmc_core.qsf`.
- **Player:** `make mediacenter_core` (il player di MMC con `MC_CORE_LINK`: `core_link.c`, `core_osd.c`), compilato da `.github/workflows/build.yml`. Il blocco di controllo è a `0x23D00000`.
- **Database di Update All:** `tools/mediacenter/mmc_core_db.sh <sd_dir> <base_url> > db.json`. Il branch `db` contiene `db.json` e i file che elenca.

## Ringraziamenti e licenza

MiSTer MediaCenter è stato creato da **bonna79** ([progetto originale](https://github.com/bonna79/MiSTer_MediaCenter)): il player, l'uscita 15 kHz e l'acceleratore H.264 sono opera sua. Regola CRT viene da [MiSTer CRT Adjust](https://github.com/rmonic79/MiSTer-CRT-Adjust) di **Umberto Parisi** (rmonic79). Si basa su [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer) e sul framework del MiSTer, e usa FFmpeg, libdvdread, libdvdnav e libxmp. Licenza: GPL-3.0: vedi [LICENSE](LICENSE) e [NOTICE](NOTICE).
