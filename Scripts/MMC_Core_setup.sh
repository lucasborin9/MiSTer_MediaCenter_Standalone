#!/bin/sh
# MiSTer MediaCenter Standalone (MMC_Core): one-time setup. Run it from the
# Scripts menu after installing MMC_Core (by hand or with Update All).
#
# The official Main loads only the FPGA core: it starts no Linux program. The
# helper (MMC_Core/mmc_core_helper.sh) starts the player when MMC_Core loads
# and stops it when another core loads, so it has to run from boot. MiSTer's
# Linux runs /media/fat/linux/user-startup.sh at boot; the MiSTer image ships
# it as _user-startup.sh, a template that does not run while it has the
# underscore. This script makes user-startup.sh (from the template if there is
# one), adds the helper's line once, and adds [MMCCORE] direct_video=1 to
# MiSTer.ini once. Update All cannot do these steps: it may not change files
# in linux/ or MiSTer.ini. Running it again changes nothing.
#
# To undo: delete the mmc_core_helper.sh line from linux/user-startup.sh and
# the [MMCCORE] lines from MiSTer.ini.

ROOT=${ROOT:-/media/fat}
LINUX="$ROOT/linux"
DIR="$ROOT/MMC_Core"
HELPER="$DIR/mmc_core_helper.sh"
PLAYER="$DIR/mediacenter_core"
STARTUP="$LINUX/user-startup.sh"
TEMPLATE="$LINUX/_user-startup.sh"
LINE="[ -x /media/fat/MMC_Core/mmc_core_helper.sh ] && /media/fat/MMC_Core/mmc_core_helper.sh &"

echo "MMC_Core setup"
echo

# Test builds kept the player and the helper in linux/: move them to MMC_Core/
# (where Update All installs them) unless newer ones are already there.
for f in mediacenter_core mmc_core_helper.sh; do
	if [ -f "$LINUX/$f" ]; then
		mkdir -p "$DIR"
		if [ -f "$DIR/$f" ]; then
			rm -f "$LINUX/$f"
		else
			mv "$LINUX/$f" "$DIR/$f"
		fi
		echo "Moved linux/$f to MMC_Core/."
	fi
done

missing=0
for f in "$PLAYER" "$HELPER"; do
	if [ ! -f "$f" ]; then
		echo "Missing: $f"
		missing=1
	fi
done
if [ $missing = 1 ]; then
	echo
	echo "Install MMC_Core first (release zip or Update All)."
	exit 1
fi
chmod +x "$PLAYER" "$HELPER" 2>/dev/null

if [ -f "$STARTUP" ]; then
	echo "user-startup.sh found: kept as it is."
elif [ -f "$TEMPLATE" ]; then
	cp "$TEMPLATE" "$STARTUP"
	echo "user-startup.sh made from _user-startup.sh (the template stays)."
else
	printf '#!/bin/sh\n# Programs started when the MiSTer boots\n' > "$STARTUP"
	echo "user-startup.sh created."
fi
chmod +x "$STARTUP" 2>/dev/null

if grep -q "/media/fat/linux/mmc_core_helper.sh" "$STARTUP"; then
	# line from a test build: point it to the new place
	sed -i 's#/media/fat/linux/mmc_core_helper\.sh#/media/fat/MMC_Core/mmc_core_helper.sh#g' "$STARTUP"
	echo "Helper line in user-startup.sh moved to MMC_Core/."
elif grep -q "mmc_core_helper.sh" "$STARTUP"; then
	echo "The helper is already in user-startup.sh."
else
	# the file may end without a line break
	[ -n "$(tail -c 1 "$STARTUP")" ] && echo >> "$STARTUP"
	printf '\n# MiSTer MediaCenter Standalone: starts the player when MMC_Core loads\n%s\n' "$LINE" >> "$STARTUP"
	echo "Helper added to user-startup.sh."
fi

# HDMI: MMC_Core sends the same SD signal there as on the analog port (like
# a DVD player: 480i/576i, or 480p/576p with Output 31 kHz in its Home menu).
# direct_video=1 tells the Main to set the HDMI chip up for it, for this core
# only. Added once, in its own [MMCCORE] section; nothing else is changed.
INI="$ROOT/MiSTer.ini"
if [ ! -f "$INI" ]; then
	echo "No MiSTer.ini: for HDMI add  [MMCCORE]  and  direct_video=1  to it later."
elif grep -qi '^[[:space:]]*\[MMCCORE\]' "$INI"; then
	echo "MiSTer.ini already has an [MMCCORE] section: kept as it is"
	echo "(for HDMI it needs direct_video=1)."
else
	[ -n "$(tail -c 1 "$INI")" ] && echo >> "$INI"
	printf '\n; MiSTer MediaCenter Standalone: HDMI carries the SD signal (480i/576i)\n[MMCCORE]\ndirect_video=1\n' >> "$INI"
	echo "MiSTer.ini: [MMCCORE] direct_video=1 added (HDMI)."
fi

# started now too, so no reboot is needed (it runs only once at a time); a
# helper already running, maybe an older one, is stopped first
if [ "$ROOT" = /media/fat ]; then
	pkill -f mmc_core_helper.sh 2>/dev/null && sleep 1
	# detached, so it outlives this script's console
	if command -v setsid > /dev/null 2>&1; then
		setsid "$HELPER" < /dev/null > /dev/null 2>&1 &
	else
		nohup "$HELPER" < /dev/null > /dev/null 2>&1 &
	fi
	echo "Helper started."
fi

echo
echo "Done. Load MMC_Core from _Utility; its settings are in the Home menu."
echo "To undo: delete the mmc_core_helper.sh line from $STARTUP"
echo "and the [MMCCORE] lines from $INI"
