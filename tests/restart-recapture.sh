#!/bin/sh
# Manual regression check for recapturing windows after a yabai restart.
# Freezes a running test application through startup, then confirms that one
# of its windows is tracked again (has-ax-reference).
#
# This stops any running yabai instance and stops the test daemon at the end.
# Requires a GUI session and Accessibility access for the binary.
#
# Usage: tests/restart-recapture.sh /path/to/yabai [application-name]
set -eu

YABAI=${1:?usage: tests/restart-recapture.sh /path/to/yabai [application-name]}
APP=${2:-TextEdit}
CONFIG=${YABAI_CONFIG:-$HOME/.config/yabai/yabairc}
LOG=${TMPDIR:-/tmp}/yabai-restart-recapture.log

[ -x "$YABAI" ] || { echo "not executable: $YABAI" >&2; exit 2; }

for label in com.asmvik.yabai com.koekeishiya.yabai; do
    if launchctl print "gui/$(id -u)/$label" >/dev/null 2>&1; then
        echo "stop the yabai service first: yabai --stop-service" >&2
        exit 2
    fi
done

pid=$(pgrep -x "$APP" | head -n 1)
[ -n "$pid" ] || { echo "start $APP with a window first" >&2; exit 2; }

window=$("$YABAI" -m query --windows | python3 -c '
import json, sys
app = sys.argv[1]
for window in json.load(sys.stdin):
    if window.get("app") == app and window.get("has-ax-reference"):
        print(window["id"])
        break
' "$APP")
[ -n "$window" ] || { echo "$APP has no tracked window to begin with" >&2; exit 2; }

daemon=
cleanup() {
    kill -CONT "$pid" 2>/dev/null || true
    if [ -n "$daemon" ]; then
        kill "$daemon" 2>/dev/null || true
        echo "test daemon stopped; restart yabai when done"
    fi
}
trap cleanup EXIT
trap 'exit 130' HUP INT TERM

# Freeze the application so yabai meets a busy process while it starts.
kill -STOP "$pid"

pkill -x yabai || true
sleep 1
"$YABAI" -V -c "$CONFIG" >"$LOG" 2>&1 &
daemon=$!
sleep 3
if ! kill -0 "$daemon" 2>/dev/null; then
    echo "yabai exited during startup" >&2
    exit 1
fi
kill -CONT "$pid"
sleep 2

if ! grep -q "kAXErrorCannotComplete.*for application '$APP'" "$LOG"; then
    echo "startup did not hit kAXErrorCannotComplete; the freeze did not reproduce the race" >&2
    exit 1
fi

"$YABAI" -m query --windows | python3 -c '
import json, sys
app, wid = sys.argv[1], int(sys.argv[2])
windows = [window for window in json.load(sys.stdin) if window.get("app") == app]
tracked = [window for window in windows if window.get("has-ax-reference")]
print("%s: %d windows, %d tracked" % (app, len(windows), len(tracked)))
if any(window.get("id") == wid and window.get("has-ax-reference") for window in windows):
    sys.exit(0)
print("window %d was not recaptured" % wid, file=sys.stderr)
sys.exit(1)
' "$APP" "$window"
