#!/bin/sh
# Starts the port on Linux / Termux (SDL2 build). Equivalent of launcher.exe:
#   - reads launcher.cfg (KEY=value lines become environment variables, args= is appended)
#   - runs generated/src/tttrecomp from its own folder, like the Windows launcher
# Termux: open the Termux:X11 app first; this script starts the X server if DISPLAY is not set.
#   TTT_GPU=zink (default: Mesa Zink over Turnip, Adreno GPU) | llvmpipe (software, always works)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
EXE="$ROOT/generated/src/tttrecomp"
[ -x "$EXE" ] || { echo "no existe $EXE: compila primero con tools/build_from_iso.py" >&2; exit 1; }

ARGS="--window"
if [ -f "$ROOT/launcher.cfg" ]; then
    while IFS= read -r line || [ -n "$line" ]; do
        line=$(printf '%s' "$line" | tr -d '\r')
        case "$line" in ''|\#*) continue ;; esac
        k=${line%%=*}; v=${line#*=}
        case "$k" in
            args) ARGS="$v" ;;
            log|timing|msys|registro|crono) ;;
            *) export "$k=$v" ;;
        esac
    done < "$ROOT/launcher.cfg"
fi

if [ -n "$TERMUX_VERSION" ] || [ -d /data/data/com.termux ]; then
    export TTT_TERMUX=1   # window covers the X screen (Termux:X11 has no window manager)
    if [ -z "$DISPLAY" ]; then
        export DISPLAY=:0
        if ! pgrep -f "termux-x11.*:0" >/dev/null 2>&1; then
            termux-x11 :0 >/dev/null 2>&1 &
            sleep 2
        fi
    fi
    # zink = Mesa Zink over Turnip (Adreno GPU, needs mesa-vulkan-icd-freedreno); llvmpipe = software
    case "${TTT_GPU:-zink}" in
        zink) export MESA_LOADER_DRIVER_OVERRIDE=zink GALLIUM_DRIVER=zink TU_DEBUG=noconform ;;
        *) export GALLIUM_DRIVER=llvmpipe ;;
    esac
    # PulseAudio for SDL audio inside Termux
    if command -v pulseaudio >/dev/null 2>&1 && ! pulseaudio --check 2>/dev/null; then
        pulseaudio --start --exit-idle-time=-1 --load="module-sles-sink" >/dev/null 2>&1 || pulseaudio --start --exit-idle-time=-1 >/dev/null 2>&1
    fi
    export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-pulseaudio}
fi

cd "$ROOT/generated/src" || exit 1
# shellcheck disable=SC2086
./tttrecomp ../../game/EBOOT.OLD $ARGS "$@" 2>&1 | tee "$ROOT/run_linux.log"
