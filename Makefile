# MiSTer MediaCenter Standalone: builds the player for MMC_Core,
# bin/mediacenter_core (tools/mediacenter, which contains the Video CD player
# tools/vcd_player). The FPGA core is built with Quartus (fpga/menu, revision
# mmc_core; see .github/workflows/fpga_mmc_core.yml).
#
# Needs the ARM GCC 10.2 toolchain (see .devcontainer/Dockerfile) and static
# builds of FFmpeg, libdvdread/libdvdnav, libxmp and Mbed TLS made with
# tools/mediacenter/build_ffmpeg.sh, build_dvdnav.sh, build_libxmp.sh and
# build_mbedtls.sh; FFMPEG, DVDNAV, XMP and MBEDTLS are their install
# prefixes. Linked dynamically against the C library so that libdvdcss can be
# loaded at run time.

SHELL = /bin/bash -o pipefail

BASE    = arm-none-linux-gnueabihf
CC      = $(BASE)-gcc
STRIP   = $(BASE)-strip

ifeq ($(V),1)
	Q :=
else
	Q := @
endif

BUILDDIR = bin
FFMPEG ?= ffmpeg-arm
DVDNAV ?= dvdnav-arm
XMP ?= xmp-arm
# Mbed TLS: FFmpeg's https (Live TV)
MBEDTLS ?= mbedtls-arm
# build number sent to Jellyfin (the CI passes its run number)
MC_BUILD ?= locale

MEDIACENTER_CORE = $(BUILDDIR)/mediacenter_core
SRC = $(wildcard tools/mediacenter/*.c tools/mediacenter/*.h tools/vcd_player/*.c tools/vcd_player/*.h)

.PHONY: all mediacenter_core clean
all: mediacenter_core
mediacenter_core: $(MEDIACENTER_CORE)

$(MEDIACENTER_CORE): $(SRC)
	@mkdir -p $(BUILDDIR)
	$(Q)$(info $@)
	$(Q)$(CC) -O2 -fno-tree-vectorize -g -Wall -std=gnu99 -DMC_CORE_LINK -DMC_BUILD='"$(MC_BUILD)"' -I$(FFMPEG)/include -I$(DVDNAV)/include -I$(XMP)/include -I$(MBEDTLS)/include -o $@ tools/mediacenter/mediacenter.c \
		-L$(FFMPEG)/lib -L$(DVDNAV)/lib -L$(XMP)/lib -L$(MBEDTLS)/lib -Wl,-Bstatic -lxmp -ldvdnav -ldvdread -lavformat -lavcodec -lswscale -lswresample -lavutil \
		-lmbedtls -lmbedx509 -lmbedcrypto \
		-Wl,-Bdynamic -ldl -lm -lpthread
	$(Q)cp $@ $@.elf
	$(Q)$(STRIP) $@

clean:
	$(Q)rm -rf $(BUILDDIR)
