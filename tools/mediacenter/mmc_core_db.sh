#!/bin/sh
# Makes the Update All / Downloader database (db.json) for MMC_Core.
#
#   tools/mediacenter/mmc_core_db.sh <sd_dir> <base_url> > db.json
#
# <sd_dir> holds the release files laid out as on the SD card:
#   _Utility/MMC_Core_<date>.rbf
#   MMC_Core/mediacenter_core, MMC_Core/mmc_core_helper.sh
#   Scripts/MMC_Core_setup.sh
#   dvdcss/libdvdcss.so.2
# <base_url> is where the same tree is served, e.g. the raw URL of the "db"
# branch. Each file's URL is <base_url>/<path>.
#
# The Downloader may not install anything under linux/ or touch MiSTer.ini,
# which is why the player and the helper live in MMC_Core/ and why
# Scripts/MMC_Core_setup.sh still has to run once by hand.
# Format: https://github.com/MiSTer-devel/Downloader_MiSTer/blob/main/docs/custom-databases.md

set -e
DIR=${1:?sd_dir}
BASE=${2:?base_url}
BASE=${BASE%/}
DB_ID=mister_mediacenter_standalone

cd "$DIR"
files=$(find . -mindepth 2 -type f ! -path "./.*" | sed "s#^\./##" | LC_ALL=C sort)
folders=$(for f in $files; do d=$(dirname "$f"); while [ "$d" != . ]; do echo "$d"; d=$(dirname "$d"); done; done | LC_ALL=C sort -u)

printf '{\n  "v": 1,\n  "db_id": "%s",\n  "timestamp": %s,\n  "files": {\n' "$DB_ID" "$(date +%s)"
sep=
for f in $files; do
	md5=$(md5sum "$f" | cut -d' ' -f1)
	size=$(wc -c < "$f" | tr -d ' ')
	printf '%s    "%s": {\n      "hash": "%s",\n      "size": %s,\n      "url": "%s/%s"\n    }' "$sep" "$f" "$md5" "$size" "$BASE" "$f"
	sep=',
'
done
printf '\n  },\n  "folders": {\n'
sep=
for d in $folders; do
	printf '%s    "%s": {}' "$sep" "$d"
	sep=',
'
done
printf '\n  }\n}\n'
