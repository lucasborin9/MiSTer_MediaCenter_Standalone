#!/bin/bash
# MiSTer MediaCenter Standalone: starts the player when the MMC_Core core is
# loaded (from _Utility, by the official Main) and stops it when another core
# is loaded. It lives in /media/fat/MMC_Core/ with the player (Update All may
# not write to linux/). Scripts/MMC_Core_setup.sh adds this line to
# /media/fat/linux/user-startup.sh so it runs from boot:
#
#   /media/fat/MMC_Core/mmc_core_helper.sh &
#
# The official Main writes the name of the loaded core to /tmp/CORENAME
# (MMCCORE for MMC_Core, MENU for the menu). Log: /tmp/mmc_core_helper.log,
# the player's: /tmp/mmc_core.log.

BIN=/media/fat/MMC_Core/mediacenter_core
LOG=/tmp/mmc_core_helper.log
NAME=MMCCORE

# only one helper
exec 9>/tmp/mmc_core_helper.lock
if command -v flock >/dev/null 2>&1; then
  flock -n 9 || exit 0
fi

log() { echo "$(date +%s) $*" >>"$LOG"; }

cd /media/fat/MMC_Core 2>/dev/null || cd /

pid=
log "helper started (pid $$)"
while true; do
  core=$(cat /tmp/CORENAME 2>/dev/null)
  if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
    wait "$pid" 2>/dev/null
    log "player ended (status $?)"
    pid=
    # the player loads the menu when it ends; if it did not (it crashed),
    # do not start it again until the core is loaded again
    while [ "$(cat /tmp/CORENAME 2>/dev/null)" = "$NAME" ]; do sleep 1; done
    continue
  fi
  if [ "$core" = "$NAME" ] && [ -z "$pid" ]; then
    if [ -x "$BIN" ]; then
      log "core $core loaded: starting $BIN"
      "$BIN" >/tmp/mmc_core.log 2>&1 &
      pid=$!
    else
      log "core $core loaded but $BIN is missing"
      while [ "$(cat /tmp/CORENAME 2>/dev/null)" = "$NAME" ]; do sleep 1; done
    fi
  elif [ "$core" != "$NAME" ] && [ -n "$pid" ]; then
    log "core $core loaded: stopping the player (pid $pid)"
    kill "$pid" 2>/dev/null
    for i in 1 2 3 4 5; do kill -0 "$pid" 2>/dev/null || break; sleep 1; done
    kill -9 "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    pid=
  fi
  sleep 1
done
