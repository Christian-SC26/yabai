#!/bin/bash
#
# Try the scroll and accordion layouts, and put everything back afterwards.
#
#   try-layouts.sh start [scroll|accordion] [space]    use the layout and add key bindings (default: scroll, here)
#   try-layouts.sh stop                                put the layouts, settings and key bindings back
#   try-layouts.sh report                              print what is useful in a bug report (no window titles)
#
# Requires yabai 7.12.0. Can be started for several spaces. Windows only slide with the scripting addition loaded
# (SIP partially disabled); without it they jump to their place. skhd is optional.
#
set -u

SELF="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
STATE="${XDG_STATE_HOME:-$HOME/.local/state}/yabai-try-layouts"
KEYS="$STATE/skhdrc"
LOAD=".load \"$KEYS\""

die()  { echo "$*" >&2; exit 1; }
conf() { yabai -m config "$@"; }

skhdrc() {
    local file
    for file in "${XDG_CONFIG_HOME:-$HOME/.config}/skhd/skhdrc" "$HOME/.config/skhd/skhdrc" "$HOME/.skhdrc"; do
        [ -f "$file" ] && { echo "$file"; return; }
    done
}

current_space() { yabai -m query --spaces --space | sed -n 's/.*"index":\([0-9]*\).*/\1/p' | head -1; }

case "${1:-}" in
start)
    layout="${2:-scroll}"
    case "$layout" in scroll|accordion) ;; *) die "The layout is scroll or accordion.";; esac
    yabai -m query --displays >/dev/null 2>&1 || die "yabai is not running."
    conf layout_animation_duration >/dev/null 2>&1 || die "This yabai does not have the layouts, 7.12.0 or later is required."
    space="${3:-$(current_space)}"
    old_layout="$(conf --space "$space" layout)" || die "Space $space was not found."

    mkdir -p "$STATE"
    if [ ! -f "$STATE/config" ]; then
        for key in scroll_column_width accordion_ribbon_width; do echo "$key $(conf $key)"; done > "$STATE/config"
    fi
    grep -q "^$space " "$STATE/spaces" 2>/dev/null || echo "$space $old_layout $(conf --space "$space" window_gap)" >> "$STATE/spaces"

    conf accordion_ribbon_width 32
    yabai -m space "$space" --gap abs:20
    yabai -m space "$space" --layout "$layout" || exit 1
    echo "Space $space uses the $layout layout. Open four or five windows there."

    rc="$(skhdrc)"
    if command -v skhd >/dev/null && [ -n "$rc" ]; then
        cat > "$KEYS" <<K
ctrl + alt - right : yabai -m window --focus next
ctrl + alt - left  : yabai -m window --focus prev
ctrl + alt - down  : yabai -m window --focus next
ctrl + alt - up    : yabai -m window --focus prev
ctrl + alt + shift - right : yabai -m window --swap next
ctrl + alt + shift - left  : yabai -m window --swap prev
# [ and ]
ctrl + alt - 0x21  : yabai -m space --scroll -1
ctrl + alt - 0x1E  : yabai -m space --scroll 1
ctrl + alt - w     : "$SELF" width
K
        if ! grep -qxF "$LOAD" "$rc"; then
            [ -n "$(tail -c 1 "$rc")" ] && echo >> "$rc"
            echo "$LOAD" >> "$rc"
        fi
        skhd --reload
        cat <<'T'

  ctrl + alt + arrows           focus the next or previous window
  ctrl + alt + shift + arrows   move the window along the row
  ctrl + alt + [ or ]           look around without changing focus (scroll)
  ctrl + alt + w                column width: 0.5, 0.66, 0.33 (scroll)
T
    else
        cat <<'T'

skhd was not found, so bind these yourself or run them:
  yabai -m window --focus next      (or prev)
  yabai -m window --swap next       (or prev)
  yabai -m space --scroll 1         (or -1)
  yabai -m config scroll_column_width 0.66
T
    fi
    cat <<T

What to look at:
  - Is it clear where a window comes from and where it goes?
  - Does anything flicker, stay behind, or get a wrong size?
  - Close, open, minimize and move windows, and focus a floating one.
  - With several displays: does every window stay on its own? Displays at the right and below matter most.

Speed: yabai -m config layout_animation_duration 0.15 (0.2 by default)
Found something? Add the output of this to your report: $0 report
T
    ;;
width)
    case "$(conf scroll_column_width)" in 0.50*) width=0.66;; 0.66*) width=0.33;; *) width=0.5;; esac
    conf scroll_column_width "$width"
    ;;
stop)
    rc="$(skhdrc)"
    if [ -n "$rc" ] && grep -qxF "$LOAD" "$rc"; then
        temp="$(mktemp)"; grep -vxF "$LOAD" "$rc" > "$temp"
        cat "$temp" > "$rc"; rm -f "$temp"
        command -v skhd >/dev/null && skhd --reload
    fi
    rm -f "$KEYS"
    if [ -f "$STATE/spaces" ]; then
        while read -r space layout gap; do
            yabai -m space "$space" --gap "abs:$gap"
            yabai -m space "$space" --layout "$layout"
        done < "$STATE/spaces"
        while read -r key value; do conf "$key" "$value"; done < "$STATE/config"
        rm -f "$STATE/spaces" "$STATE/config"
    fi
    echo "Layouts, settings and key bindings are back to what they were."
    ;;
report)
    echo "yabai:  $(yabai --version), layouts: $(conf layout_animation_duration >/dev/null 2>&1 && echo yes || echo no)"
    echo "macOS:  $(sw_vers -productVersion) ($(sw_vers -buildVersion)), $(sysctl -n machdep.cpu.brand_string)"
    echo "SIP:    $(csrutil status | head -1)"
    for key in layout_animation_duration scroll_column_width scroll_peek_width scroll_reversed accordion_ribbon_width focus_loop; do
        echo "config: $key $(conf $key 2>/dev/null)"
    done
    osascript -l JavaScript - "$(yabai -m query --displays)" "$(yabai -m query --spaces)" "$(yabai -m query --windows)" <<'J'
function run(argv) {
    const [displays, spaces, windows] = argv.map(JSON.parse);
    const at = f => `${Math.round(f.x)},${Math.round(f.y)} ${Math.round(f.w)}x${Math.round(f.h)}`;
    return [
        ...displays.map(d => `display ${d.index}: ${at(d.frame)}`),
        ...spaces.map(s => `space ${s.index}: display ${s.display}, ${s.type}${s["is-visible"] ? ", visible" : ""}`),
        ...windows.map(w => `window ${w.id}: space ${w.space}, ${w.app}, ${at(w.frame)}${w["is-floating"] ? ", floating" : ""}${w["has-focus"] ? ", focused" : ""}`)
    ].join("\n");
}
J
    ;;
*)
    sed -n '3,10p' "$SELF" | sed 's/^# \{0,1\}//'
    ;;
esac
