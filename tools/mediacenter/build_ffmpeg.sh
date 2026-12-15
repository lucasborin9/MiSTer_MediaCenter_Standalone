#!/bin/sh
# Cross-compiles a minimal static FFmpeg for the DE10-Nano HPS (Cortex-A9,
# NEON) with only the decoders, demuxers and parsers MiSTer MediaCenter uses.
#
# usage: build_ffmpeg.sh <ffmpeg source dir> <install prefix> [cross prefix] [mbedtls prefix]
#   cross prefix defaults to arm-none-linux-gnueabihf- (the CI toolchain)
#   mbedtls prefix: a build of build_mbedtls.sh, for https (Live TV); without
#   it FFmpeg reads http only. Mbed TLS (Apache-2.0) makes FFmpeg (L)GPL v3
#   (--enable-version3), which the GPL-3.0 player already is.
set -e

SRC=$(cd "$1" && pwd)
PREFIX=$2
CROSS=${3:-arm-none-linux-gnueabihf-}
TLS=""
PROTOCOLS=file,http,tcp
if [ -n "$4" ]; then
	MBEDTLS=$(cd "$4" && pwd)
	TLS="--enable-version3 --enable-mbedtls --extra-cflags=-I$MBEDTLS/include --extra-ldflags=-L$MBEDTLS/lib"
	PROTOCOLS=file,http,https,tcp,tls,crypto
fi
mkdir -p "$PREFIX"
PREFIX=$(cd "$PREFIX" && pwd)

VIDEO_DECODERS=mpeg1video,mpeg2video,mpeg4,msmpeg4v1,msmpeg4v2,msmpeg4v3,h263,h264,hevc,mjpeg,wmv1,wmv2,wmv3,vc1
AUDIO_DECODERS=opus,mp1,mp1float,mp2,mp2float,mp3,mp3float,ac3,ac3_fixed,eac3,dca,aac,aac_latm,vorbis,flac,alac,wmav1,wmav2,pcm_s16le,pcm_s16be,pcm_s24le,pcm_u8,pcm_dvd,pcm_bluray
SUB_DECODERS=dvdsub,srt,subrip,ass,ssa,text
DEMUXERS=mpegps,mpegts,mpegvideo,avi,matroska,mov,ogg,asf,mp3,flac,wav,aac,ac3,dts,srt,ass,hls
PARSERS=mpegvideo,mpeg4video,h264,hevc,mpegaudio,ac3,dca,aac,vorbis,flac,opus,dvdsub

# Our changes to FFmpeg (ffmpeg-mediacenter.patch): off unless the player asks.
HERE=$(cd "$(dirname "$0")" && pwd)
for p in "$HERE"/ffmpeg-*.patch; do
	[ -f "$p" ] || continue
	if patch -d "$SRC" -p1 -N --dry-run -s < "$p" >/dev/null 2>&1; then
		patch -d "$SRC" -p1 -N -s < "$p"
	elif ! patch -d "$SRC" -p1 -R --dry-run -s < "$p" >/dev/null 2>&1; then
		echo "build_ffmpeg.sh: $p does not apply" >&2
		exit 1
	fi
done

BUILD=$(mktemp -d)
cd "$BUILD"
"$SRC/configure" \
	--prefix="$PREFIX" \
	--enable-cross-compile --target-os=linux --arch=arm --cpu=cortex-a9 \
	--cross-prefix="$CROSS" \
	--extra-cflags="-mfpu=neon -mfloat-abi=hard -O2" \
	--enable-static --disable-shared --enable-pic \
	--disable-programs --disable-doc --disable-debug \
	--enable-network --disable-autodetect --disable-iconv \
	--disable-everything \
	--disable-avdevice --disable-avfilter --disable-postproc \
	--enable-avcodec --enable-avformat --enable-swscale --enable-swresample \
	--enable-decoder=$VIDEO_DECODERS,$AUDIO_DECODERS,$SUB_DECODERS \
	--enable-demuxer=$DEMUXERS \
	--enable-parser=$PARSERS \
	--enable-protocol=$PROTOCOLS \
	$TLS \
	--enable-neon
make -j"$(nproc)"
make install
rm -rf "$BUILD"
