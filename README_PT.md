# MiSTer MediaCenter Standalone (MMC_Core)

[English](README.md) · **Português (Brasil)**

O [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter) (MMC) como um **core normal**: o `_Utility/MMC_Core` roda no **Main oficial do MiSTer** e é atualizado pelo **Update All**, como qualquer outro core. Toca DVDs, Video CDs, Super Video CDs, arquivos de vídeo, música e Jellyfin, feito para **TVs CRT em 15 kHz**.

**Feito para a CRT.** O MMC_Core coloca a experiência na CRT em primeiro lugar: é um player de mídia para uma TV de 15 kHz, como um DVD player ou um videocassete. A imagem sai em definição padrão (480i/576i, ou 480p/576p), e a reprodução fluida vem antes da resolução: tudo acima do tamanho de DVD é reduzido a ele (veja [Formatos de vídeo e o hardware](#formatos-de-vídeo-e-o-hardware)). O HDMI está aí por conveniência e leva o mesmo sinal SD; o MMC_Core não é um player de mídia HD.

> O código e a documentação foram escritos com a ajuda do Claude, a IA da Anthropic, e testados em um MiSTer de verdade.

## Diferenças do MiSTer MediaCenter

| | MiSTer MediaCenter | MMC_Core (este projeto) |
| --- | --- | --- |
| Main | Um fork próprio do Main, que precisa acompanhar o oficial | O Main oficial, sem mudanças |
| Como abrir | Substitui o menu do MiSTer | `_Utility` → **MMC_Core**, como qualquer core |
| Atualizações | Script de atualização próprio | **Update All** |
| Configurações e CRT Adjust | Telas no player | **Menu Home** do core, aplicadas na hora, também durante um vídeo |
| Saídas de vídeo | Dois cores de menu (RGB, ou S-Video/composto) | **Um core**: SCART RGB, S-Video, composto e HDMI |
| HDMI | Escalado para 720p/1080p | O mesmo sinal SD do CRT, como um DVD player: 480i/576i, ou 480p/576p |
| Disco colocado no drive | Reconhecido no menu do MiSTer | Toca sozinho enquanto o MMC_Core está aberto |
| Discos de jogos (Physical Disc) | Sim | Não |

O que ele toca, os controles e o Jellyfin são os mesmos do [MiSTer MediaCenter](https://github.com/lucasborin9/MiSTer_MediaCenter#readme).

## Como funciona

- **O core** (`MMC_Core_<data>.rbf`) é o framework do MiSTer mais as partes FPGA do MMC: a conversão YUV→RGB, a saída 15 kHz a 13,5 MHz como um DVD player, o acelerador H.264 (presente, mas ainda não funciona com o Main oficial: veja [Formatos de vídeo e o hardware](#formatos-de-vídeo-e-o-hardware)) e um pequeno bloco de controle na memória, por onde ele conversa com o player. O escalador HDMI ficou de fora, então o FPGA está 86% cheio em vez de 94%.
- **O player** (`MMC_Core/mediacenter_core`) é o player do MMC no ARM. Ele controla o core direto por esse bloco de controle, sem um Main modificado.
- **O helper** (`MMC_Core/mmc_core_helper.sh`) roda desde o boot. Ele abre o player quando o MMC_Core carrega e o fecha quando você carrega outro core.

## Instalação

**1. Pegue os arquivos**, de um destes jeitos:

- **Com o Update All** (recomendado): adicione estas linhas no fim de `/media/fat/downloader.ini` e rode o Update All. As próximas versões chegam a cada atualização.
  ```ini
  [mister_mediacenter_standalone]
  db_url = https://raw.githubusercontent.com/lucasborin9/MiSTer_MediaCenter_Standalone/db/db.json
  ```
- **Manualmente:** baixe o `MMC_Core.zip` em [Releases](../../releases) e extraia na raiz do cartão SD (`/media/fat`).

| Arquivo | O que é |
| --- | --- |
| `_Utility/MMC_Core_<data>.rbf` | O core |
| `MMC_Core/mediacenter_core` | O player |
| `MMC_Core/mmc_core_helper.sh` | Abre o player quando o core carrega |
| `Scripts/MMC_Core_setup.sh` | Configuração única (passo 2) |
| `dvdcss/libdvdcss.so.2` | Lê DVDs protegidos ([VideoLAN libdvdcss](https://www.videolan.org/developers/libdvdcss.html)). Alguns países proíbem contornar a proteção contra cópia: confira a lei do seu país |

**2. Rode Scripts → MMC_Core_setup uma vez.** O Update All não pode mudar `linux/` nem o `MiSTer.ini`, então este script faz isso:
- adiciona o helper ao `/media/fat/linux/user-startup.sh`, criando esse arquivo se precisar;
- adiciona `[MMCCORE]` com `direct_video=1` ao `MiSTer.ini`, para o HDMI receber o sinal SD.

Rodar de novo não muda nada. Ele também move uma instalação das versões de teste (arquivos em `linux/`) para `MMC_Core/`.

**3. Carregue `_Utility` → MMC_Core.** Na primeira vez, mapeie o controle no menu Home do core, incluindo **ZL/ZR**.

**Saída de vídeo.** Em `[MiSTer]` no `MiSTer.ini`:
- SCART RGB: `composite_sync=1`.
- S-Video ou composto: `vga_mode=svideo` (ou `cvbs`) e `ntsc_mode=0` (0 NTSC, 1 PAL-60, 2 PAL-M). Nesses dois modos o HDMI não mostra uma imagem utilizável.

## Menu Home

Aperte o botão Home (ou F12) com o MMC_Core aberto:

| Item | O que tem |
| --- | --- |
| **Language ►** | Idioma do menu, idioma do áudio, legendas |
| Audio delay | Passos de 0,05 s |
| Interlaced, Controller layout | Como no MiSTer MediaCenter |
| **CRT Adjust ►** | Largura, posição horizontal, altura, posição vertical; modo 15 kHz, filtro de cintilação, formato, pan & scan; Reset size and position |
| Output | **15 kHz**, ou **31 kHz** para TVs HD pelo HDMI (480p/576p) |

Os itens com seta abrem uma página, como nos menus do próprio Main; B ou Esquerda volta.

Nos itens com número, **A ou R** soma um e **L** tira um (0, +1, +2… −1, −2…). Cada mudança vale na hora e é salva sozinha em `/media/fat/linux/mediacenter.ini` dois segundos depois. É o mesmo arquivo que o MiSTer MediaCenter usa, então os dois compartilham as configurações.

As outras opções vão no `mediacenter.ini` como no MMC. `MC_CORE_DISC=0` impede que os discos toquem sozinhos.

## Controles

Os mesmos do MiSTer MediaCenter: A abrir / play-pause, B voltar, X sair, Y legendas (menu do disco nos DVDs), Select caixa de formato, Start play/pause, L/R voltar/avançar rápido, ZL/ZR arquivo anterior/próximo. Nos menus de DVD o B volta um menu, como o botão Return de um controle remoto. A barra de progresso fica escondida sobre os menus de DVD.

## Live TV

**Live TV** na lista de fontes é TV antiga em canais, como uma TV a cabo: um guia no estilo dos guias de TV a cabo dos anos 90, e ao sintonizar você entra no programa já em andamento. Os canais vêm de três serviços gratuitos na internet:

- **Back When** ([backwhen.stream](https://backwhen.stream/tv)): canais de programas antigos de TV (e seus comerciais) numa grade de horários real, do Internet Archive. Alguns canais dele são canais da Pluto TV.
- **Spelunkr** ([spelunkr.tv](https://spelunkr.tv)): canais que repetem filmes e programas do Internet Archive num relógio. São numerados a partir da centena seguinte ao Back When (201, 202…).
- **Pluto TV**: canais ao vivo; o player escolhe o fluxo de no máximo tamanho DVD.

No guia: cima/baixo escolhem o canal, esquerda/direita ou L/R viram a página, **A** assiste, **B** volta às fontes. Assistindo: **cima/baixo** ou **ZL/ZR** trocam de canal, qualquer botão mostra a faixa do canal no alto (número, programa, minutos restantes, o que vem depois, o relógio), **B** volta ao guia. Enquanto o canal sintoniza a tela fica preta com a faixa, e cima/baixo continuam trocando de canal sem esperar. Não há pausa nem avanço rápido: é TV.

O guia fica guardado em `/media/fat/linux/mmc_livetv/`, então aparece na hora da próxima vez. Precisa de rede e do horário certo no MiSTer (a hora da rede acerta). Esses serviços não têm interface oficial para outros players: um canal pode parar de funcionar, a Pluto TV só existe em alguns países, e os canais dela têm os anúncios de hoje. Só o player está envolvido: o core e o FPGA não mudam.

Opções no `mediacenter.ini`: `MC_LIVETV=0` esconde a fonte; `MC_LIVETV_BACKWHEN=0`, `MC_LIVETV_SPELUNKR=0`, `MC_LIVETV_PLUTO=0` deixam um serviço de fora; `MC_LIVETV_ADS=0` pula os comerciais antigos do Back When; `MC_TLS_VERIFY=0` desliga a verificação dos certificados dos servidores. O índice de cada arquivo do Internet Archive assistido (e dos canais vizinhos ao que está passando) fica guardado em `/media/fat/linux/mmc_livetv/hdr/` (no máximo 320 MB, os mais antigos saem primeiro), então voltar a ele sintoniza mais rápido; `MC_LIVETV_HDRCACHE=0` desliga isso.

## Limites

- Sem HD pelo HDMI: o HDMI leva 480i/576i (ou 480p/576p). Muitas TVs HD aceitam; 240p/288p pode não aparecer.
- O texto do menu Home não tem acentos, e o atraso do áudio anda em passos de 0,05 s (a caixa Select do player tem passos de 10 ms).
- Discos de jogos (PSX, Saturn, Mega CD…) não são reconhecidos: para eles use o MiSTer MediaCenter ou o Main Physical Disc.
- HDMI com S-Video ou composto: quando o `vga_mode` é `svideo` ou `cvbs`, a porta HDMI também leva esse sinal codificado. Para usar o HDMI junto, escolha RGB ou YPbPr.

### Formatos de vídeo e o hardware

O MMC_Core toca vídeo com o ARM do DE10-Nano, dois núcleos Cortex-A9 a 800 MHz. Isso basta para o tamanho que uma CRT mostra:

- **Até o tamanho de DVD** (720x480, 720x576, 1024x576): toca com fluidez, em H.264, MPEG-2, MPEG-4/DivX e HEVC (H.265), inclusive 10 bits.
- **Acima do tamanho de DVD** (720p, 1080p, 1080i), em qualquer formato: pesado demais para o ARM, engasga, e HEVC acima do tamanho de DVD é impossível de assistir. Uma CRT, e o HDMI com o mesmo sinal SD, não mostrariam o detalhe a mais de qualquer forma.
- Um decodificador em hardware para esses formatos não cabe no FPGA: o chip está quase cheio.

**Para arquivos HD, use o Jellyfin.** Coloque-os numa biblioteca do Jellyfin num PC: o MMC pede ao servidor que reduza ao tamanho de DVD, enquanto você assiste, tudo o que passa disso (854x480, ou 1024x576 para material a 25 fps), além dos formatos que ele não lê, e assim toca com fluidez. Os arquivos que ele já toca bem são enviados como estão. O PC faz o trabalho pesado; a codificação por hardware do Jellyfin (Painel → Reprodução → Transcodificação) deixa isso leve. Ou converta os arquivos uma vez num computador para H.264 em tamanho de DVD.

## Relatar um problema

Abra uma [Issue](../../issues) com o que você fez, a saída de vídeo que usa e estes arquivos, copiados antes de desligar (o `/tmp` é apagado a cada reinício): `/tmp/mmc_core.log` e `/tmp/mmc_core_helper.log`. Para um canal do Live TV que demora a sintonizar, adicione antes `MC_NET_LOG=1` ao `mediacenter.ini`: o log mostra então cada conexão e pedido durante a sintonia.

## Para desenvolvedores

- **Core:** a revisão `mmc_core` de `fpga/menu` (`mmc_core.sv`, `rtl/mc_ctl.sv`; `MISTER_DEBUG_NOHDMI` e `MISTER_DISABLE_VGA_SCALER`). O `.github/workflows/fpga_mmc_core.yml` compila com 16 seeds do fitter: use uma seed com slack de setup e hold positivo a 100 °C e −40 °C, e escreva no `mmc_core.qsf`.
- **Player:** `make mediacenter_core` (o player do MMC com `MC_CORE_LINK`: `core_link.c`, `core_osd.c`), compilado pelo `.github/workflows/build.yml`. O bloco de controle fica em `0x23D00000`.
- **Banco de dados do Update All:** `tools/mediacenter/mmc_core_db.sh <sd_dir> <base_url> > db.json`. O branch `db` guarda o `db.json` e os arquivos que ele lista.

## Agradecimentos e licença

O MiSTer MediaCenter foi criado por **bonna79** ([projeto original](https://github.com/bonna79/MiSTer_MediaCenter)): o player, a saída 15 kHz e o acelerador H.264 são trabalho deles. O CRT Adjust vem do [MiSTer CRT Adjust](https://github.com/rmonic79/MiSTer-CRT-Adjust) de **Umberto Parisi** (rmonic79). Baseia-se no [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer) e no framework do MiSTer, e usa FFmpeg, libdvdread, libdvdnav e libxmp. Licença: GPL-3.0: veja [LICENSE](LICENSE) e [NOTICE](NOTICE).
