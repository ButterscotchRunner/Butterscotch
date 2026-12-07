#!/bin/sh

EMU_TAG=$(basename "$(dirname "$0")" .pak)
PAK_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

ROM=${1:-}

if [ -d /mnt/SDCARD ]; then
    SDCARD_PATH=/mnt/SDCARD
elif [ -d /mnt/sdcard ]; then
    SDCARD_PATH=/mnt/sdcard
else
    SDCARD_PATH=${SDCARD_PATH:-"$PAK_DIR/../../.."}
fi

export SDCARD_PATH
export PLATFORM=h700
SYSTEM_PATH="$SDCARD_PATH/.system/h700"
USERDATA_PATH=${USERDATA_PATH:-"$SDCARD_PATH/.userdata/h700"}
SAVE_DIR=${SAVES_PATH:-"$SDCARD_PATH/Saves"}
LOG_DIR=${LOGS_PATH:-"$USERDATA_PATH/logs"}
mkdir -p "$SAVE_DIR/$EMU_TAG" "$LOG_DIR"

export HOME="$USERDATA_PATH"
export SAVES_PATH="$SAVE_DIR"
export LOGS_PATH="$LOG_DIR"
export USERDATA_PATH
export PATH="$SYSTEM_PATH/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
export LD_LIBRARY_PATH="$PAK_DIR/lib:$SYSTEM_PATH/lib:/usr/lib:/usr/lib/aarch64-linux-gnu:/lib/aarch64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-mali}
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-alsa}
export SDL_JOYSTICK_DISABLE_UDEV=1
export SDL_HIDAPI_JOYSTICK_DISABLE_UDEV=1

for egl_path in /usr/lib/libEGL.so /usr/lib/libEGL.so.1 /usr/lib/libEGL.so.1.4.0 /usr/lib/aarch64-linux-gnu/libEGL.so /usr/lib/aarch64-linux-gnu/libEGL.so.1; do
    if [ -e "$egl_path" ]; then
        export SDL_VIDEO_EGL_DRIVER="$egl_path"
        break
    fi
done
for gles_path in /usr/lib/libGLESv2.so /usr/lib/libGLESv2.so.2 /usr/lib/libGLESv2.so.2.1.0 /usr/lib/aarch64-linux-gnu/libGLESv2.so /usr/lib/aarch64-linux-gnu/libGLESv2.so.2; do
    if [ -e "$gles_path" ]; then
        export SDL_VIDEO_GL_DRIVER="$gles_path"
        break
    fi
done

cd "$PAK_DIR" || exit 1

GAME_ARG=
GAME_SUBDIR=
if [ -n "$ROM" ]; then
    if [ -d "$ROM" ]; then
        if [ -f "$ROM/data.win" ]; then
            GAME_ARG=$ROM/data.win
            GAME_SUBDIR=$(basename "$ROM")
        elif [ -f "$ROM/assets/game.unx" ]; then
            GAME_ARG=$ROM/assets/game.unx
            GAME_SUBDIR=$(basename "$ROM")
        elif [ -f "$ROM/game.droid" ]; then
            GAME_ARG=$ROM/game.droid
            GAME_SUBDIR=$(basename "$ROM")
        else
            GAME_ARG=$ROM
            GAME_SUBDIR=$(basename "$ROM")
        fi
    elif [ -f "$ROM" ]; then
        ROM_DIR=$(dirname "$ROM")
        if [ -f "$ROM_DIR/data.win" ] && [ "$(basename "$ROM")" != "data.win" ]; then
            GAME_ARG=$ROM_DIR/data.win
            GAME_SUBDIR=$(basename "$ROM_DIR")
        elif [ -f "$ROM_DIR/assets/game.unx" ] && [ "$(basename "$ROM")" != "game.unx" ]; then
            GAME_ARG=$ROM_DIR/assets/game.unx
            GAME_SUBDIR=$(basename "$ROM_DIR")
        else
            GAME_ARG=$ROM
            ROM_REL=${ROM#"$SDCARD_PATH"/Roms/GameMaker\ Studio\ \(GMS\)/}
            if [ "$ROM_REL" != "$ROM" ] && [ -n "${ROM_REL%%/*}" ]; then
                GAME_SUBDIR=${ROM_REL%%/*}
            fi
        fi
    fi
elif [ -f "$PAK_DIR/data.win" ]; then
    GAME_ARG=$PAK_DIR/data.win
elif [ -f "$PAK_DIR/assets/game.unx" ]; then
    GAME_ARG=$PAK_DIR/assets/game.unx
fi

# Store saves below Saves/GMS using the game's relative position in Roms.
# Example: Roms/GameMaker Studio (GMS)/Deltarune/data.win
#          -> Saves/GMS/Deltarune
GMS_ROOT="$SDCARD_PATH/Roms/GameMaker Studio (GMS)"
GAME_SUBDIR=
if [ -n "$GAME_ARG" ]; then
    GAME_DIR=$(dirname "$GAME_ARG")
    case "$GAME_DIR" in
        */assets) GAME_DIR=${GAME_DIR%/assets} ;;
    esac
    GAME_REL=${GAME_DIR#"$GMS_ROOT"/}
    if [ "$GAME_REL" != "$GAME_DIR" ] && [ -n "$GAME_REL" ]; then
        GAME_SUBDIR=$GAME_REL
    elif [ "$GAME_DIR" = "$PAK_DIR" ]; then
        GAME_SUBDIR=
    fi
fi

SYNC_SETTINGS=""
if command -v syncsettings.elf >/dev/null 2>&1; then
    SYNC_SETTINGS=$(command -v syncsettings.elf)
    "$SYNC_SETTINGS" &
fi

{
    echo "Butterscotch launch $(date)"
    echo "ROM=$ROM"
    echo "GAME_ARG=$GAME_ARG"
    echo "SDCARD_PATH=$SDCARD_PATH"
    echo "SYSTEM_PATH=$SYSTEM_PATH"
    echo "LD_LIBRARY_PATH=$LD_LIBRARY_PATH"
    echo "SDL_VIDEODRIVER=$SDL_VIDEODRIVER"
    echo "SDL_AUDIODRIVER=$SDL_AUDIODRIVER"
} >"$LOG_DIR/$EMU_TAG.txt" 2>&1

case "$GAME_SUBDIR" in
    ""|GAMES|GMS)
        GAME_SAVE_DIR="$SAVE_DIR/$EMU_TAG"
        ;;
    *)
        GAME_SAVE_DIR="$SAVE_DIR/$EMU_TAG/$GAME_SUBDIR"
        ;;
esac
mkdir -p "$GAME_SAVE_DIR"

set -- --fullscreen --window-size 720x480 --renderer modern-gl --save-folder "$GAME_SAVE_DIR"
if [ -n "$GAME_ARG" ]; then
    set -- "$@" "$GAME_ARG"
fi

APP_PID=
MONITOR_PID=
cleanup_suspend_monitor() {
    if [ -n "$MONITOR_PID" ] && kill -0 "$MONITOR_PID" 2>/dev/null; then
        kill -TERM "$MONITOR_PID" 2>/dev/null || true
        wait "$MONITOR_PID" 2>/dev/null || true
    fi
    if [ -n "$APP_PID" ] && kill -0 "$APP_PID" 2>/dev/null; then
        kill -CONT "$APP_PID" 2>/dev/null || true
    fi
    echo 0 > /sys/class/graphics/fb0/blank 2>/dev/null || true
    if [ -n "$SYNC_SETTINGS" ]; then
        "$SYNC_SETTINGS" >/dev/null 2>&1 &
    fi
}
trap cleanup_suspend_monitor EXIT HUP INT TERM

./butterscotch "$@" >>"$LOG_DIR/$EMU_TAG.txt" 2>&1 &
APP_PID=$!

HALLKEY=/sys/class/power_supply/axp2202-battery/hallkey
SUSPEND_SCRIPT=$SYSTEM_PATH/bin/suspend

if [ -r "$HALLKEY" ] && [ -x "$SUSPEND_SCRIPT" ]; then
    (
        SUSPENDED=0
        while kill -0 "$APP_PID" 2>/dev/null; do
            LID_STATE=$(cat "$HALLKEY" 2>/dev/null || echo 1)

            if [ "$LID_STATE" = "0" ] && [ "$SUSPENDED" = "0" ]; then
                SUSPENDED=1
                kill -STOP "$APP_PID" 2>/dev/null || true
                echo 1 > /sys/class/graphics/fb0/blank 2>/dev/null || true
                sync

                echo "Clamshell closed; suspending Butterscotch" >>"$LOG_DIR/$EMU_TAG.txt"
                "$SUSPEND_SCRIPT" >>"$LOG_DIR/$EMU_TAG.txt" 2>&1
                SUSPEND_STATUS=$?
                echo "Suspend resumed with status $SUSPEND_STATUS" >>"$LOG_DIR/$EMU_TAG.txt"

                echo 0 > /sys/class/graphics/fb0/blank 2>/dev/null || true
                sync
                if [ -n "$SYNC_SETTINGS" ]; then
                    "$SYNC_SETTINGS" >/dev/null 2>&1 &
                fi
                kill -CONT "$APP_PID" 2>/dev/null || true

                SUSPENDED=0
            fi

            sleep 0.25
        done
    ) &
    MONITOR_PID=$!
fi

wait "$APP_PID"
APP_STATUS=$?

cleanup_suspend_monitor
trap - EXIT HUP INT TERM
exit "$APP_STATUS"
