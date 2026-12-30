#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source "$controlfolder/control.txt"
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

# Case-safe GAMEDIR detection across Modified Stock OS (TF1/TF2 Roms/PORTS) and all CFWs
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
if [ -d "$SCRIPT_DIR/dxball" ]; then
  GAMEDIR="$SCRIPT_DIR/dxball"
elif [ -d "/${directory#/}/PORTS/dxball" ]; then
  GAMEDIR="/${directory#/}/PORTS/dxball"
else
  GAMEDIR="/${directory#/}/ports/dxball"
fi

GAMEDATA="$GAMEDIR/gamedata"
BINARY="dxball.aarch64"

cd "$GAMEDIR" || exit 1
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

echo "=== DX-Ball v1.07 Native ARM64 PortMaster Launcher ==="
echo "CFW_NAME=${CFW_NAME:-unknown} DEVICE_NAME=${DEVICE_NAME:-unknown} DEVICE_ARCH=${DEVICE_ARCH:-aarch64}"
echo "DISPLAY=${DISPLAY_WIDTH:-unknown}x${DISPLAY_HEIGHT:-unknown} GAMEDIR=$GAMEDIR"

# Optional user overrides (e.g. DXBALL_STRETCH=1)
[ -f "$GAMEDIR/dxball.env" ] && source "$GAMEDIR/dxball.env"

# Normalize any uppercase Windows filenames on case-sensitive filesystems (ext4)
if [ -d "$GAMEDATA" ]; then
  for f in "$GAMEDATA"/*; do
    [ -f "$f" ] || continue
    base="$(basename "$f")"
    lower="$(printf '%s' "$base" | tr '[:upper:]' '[:lower:]')"
    if [ "$base" != "$lower" ] && [ ! -e "$GAMEDATA/$lower" ]; then
      mv -f "$f" "$GAMEDATA/$lower" 2>/dev/null || true
    fi
  done
fi

if [ ! -f "$GAMEDATA/intro.pcx" ] && [ ! -f "$GAMEDATA/INTRO.PCX" ]; then
  pm_message "Missing DX-Ball v1.07 game data in $GAMEDATA. Copy the files from DX-Ball (intro.pcx, default.bds, *.sbk, *.wav, *.mds) into dxball/gamedata/."
  sleep 5
  exit 1
fi

# Ensure binary is executable and score.dat is writable (fallback to /tmp on noexec FAT/exFAT mounts)
$ESUDO chmod +x "$GAMEDIR/$BINARY" 2>/dev/null || chmod +x "$GAMEDIR/$BINARY" 2>/dev/null || true
chmod u+w "$GAMEDATA/score.dat" 2>/dev/null || true

RUN_BIN="$GAMEDIR/$BINARY"
TMP_BIN=""
if [ ! -x "$RUN_BIN" ]; then
  TMP_BIN="/tmp/$BINARY"
  cp -f "$RUN_BIN" "$TMP_BIN" && chmod +x "$TMP_BIN" && RUN_BIN="$TMP_BIN"
fi

export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
export SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD=0
[ -f "$controlfolder/gamecontrollerdb.txt" ] && export SDL_GAMECONTROLLERDB="$controlfolder/gamecontrollerdb.txt"
export DISPLAY_WIDTH="${DISPLAY_WIDTH:-720}"
export DISPLAY_HEIGHT="${DISPLAY_HEIGHT:-480}"

pm_platform_helper "$RUN_BIN"

# gptokeyb provides PortMaster's universal Select+Start / Menu+Start exit safety net;
# all gameplay, menu, high-score entry, and level editor controls are native SDL2 GameController.
$GPTOKEYB "$BINARY" &

$TASKSET "$RUN_BIN" "$GAMEDATA"

[ -n "$TMP_BIN" ] && rm -f "$TMP_BIN"
pm_finish
