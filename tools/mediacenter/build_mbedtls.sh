#!/bin/sh
# Cross-compiles a static Mbed TLS 2.28 (Apache-2.0, https://www.trustedfirmware.org/projects/mbed-tls/)
# for the DE10-Nano HPS: FFmpeg's https and tls protocols use it (Live TV:
# backwhen.stream, spelunkr.tv, archive.org, Pluto TV; Jellyfin over https).
# The 2.28 branch ships its generated sources, so no Python is needed.
#
# usage: build_mbedtls.sh <mbedtls source dir> <install prefix> [cross prefix]
#   cross prefix defaults to arm-none-linux-gnueabihf- (the CI toolchain)
set -e

SRC=$(cd "$1" && pwd)
PREFIX=$2
CROSS=${3:-arm-none-linux-gnueabihf-}
mkdir -p "$PREFIX/lib" "$PREFIX/include"
PREFIX=$(cd "$PREFIX" && pwd)

make -C "$SRC/library" -j"$(nproc)" static \
	CC="${CROSS}gcc" AR="${CROSS}ar" \
	CFLAGS="-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -I../include -D_FILE_OFFSET_BITS=64"
cp "$SRC/library/libmbedtls.a" "$SRC/library/libmbedx509.a" "$SRC/library/libmbedcrypto.a" "$PREFIX/lib/"
cp -r "$SRC/include/mbedtls" "$SRC/include/psa" "$PREFIX/include/"
echo "mbedtls: $(ls "$PREFIX/lib")"
