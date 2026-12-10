#!/bin/sh
# MiSTer MediaCenter Standalone (MMC_Core): one-time setup. Run it from the
# Scripts menu after copying the MMC_Core files to the SD card.
#
# The official Main loads only the FPGA core: it starts no Linux program. The
# helper (mmc_core_helper.sh) starts the player when MMC_Core loads and stops
# it when another core loads, so it has to run from boot. MiSTer's Linux runs
# /media/fat/linux/user-startup.sh at boot; the MiSTer image ships it as
# _user-startup.sh, a template that does not run while it has the underscore.
# This script makes user-startup.sh (from the template if there is one) and
# adds the helper's line to it once. Running it again changes nothing.
#
# To undo: delete the line with mmc_core_helper.sh from user-startup.sh.

ROOT=${ROOT:-/media/fat}
LINUX="$ROOT/linux"
HELPER="$LINUX/mmc_core_helper.sh"
PLAYER="$LINUX/mediacenter_core"
STARTUP="$LINUX/user-startup.sh"
TEMPLATE="$LINUX/_user-startup.sh"
LINE="[ -x /media/fat/linux/mmc_core_helper.sh ] && /media/fat/linux/mmc_core_helper.sh &"

echo "MMC_Core setup"
echo

missing=0
for f in "$PLAYER" "$HELPER"; do
	if [ ! -f "$f" ]; then
		echo "Missing: $f"
		missing=1
	fi
done
if [ $missing = 1 ]; then
	echo
	echo "Copy mediacenter_core and mmc_core_helper.sh to $LINUX first."
	exit 1
fi
chmod +x "$PLAYER" "$HELPER"

if [ -f "$STARTUP" ]; then
	echo "user-startup.sh found: kept as it is."
elif [ -f "$TEMPLATE" ]; then
	cp "$TEMPLATE" "$STARTUP"
	echo "user-startup.sh made from _user-startup.sh (the template stays)."
else
	printf '#!/bin/sh\n# Programs started when the MiSTer boots\n' > "$STARTUP"
	echo "user-startup.sh created."
fi
chmod +x "$STARTUP"

if grep -q "mmc_core_helper.sh" "$STARTUP"; then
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

# started now too, so no reboot is needed (it runs only once at a time)
if [ "$ROOT" = /media/fat ]; then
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
