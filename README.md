# yabai (macOS 27 fork)

A maintained fork of [yabai](https://github.com/asmvik/yabai) that works on macOS 27: instant space switching with SIP on or off, signed and notarized builds.

[![Latest release](https://img.shields.io/github/v/release/Christian-SC26/yabai?color=green)](https://github.com/Christian-SC26/yabai/releases)
[![License: MIT](https://img.shields.io/github/license/Christian-SC26/yabai.svg?color=green)](LICENSE.txt)

yabai is a tiling window manager for macOS. It arranges windows with binary space partitioning and lets you control windows, spaces and displays from the command line. Bind those commands to keys with [skhd](https://github.com/asmvik/skhd) or a similar tool.

<img align="right" width="40%" src="assets/screenshot.png" alt="Two code editor windows tiled side by side by yabai, with a floating terminal window on top">

**Status:** maintained. Commands and config format match upstream. I test fixes on macOS 27.3.

## Real fullscreen

New in this fork: fullscreen without a new space. `yabai -m window --toggle real-fullscreen` stretches a window across the whole display, menu bar and camera-notch row included, on the space it is on. While the window has focus, its app hides the menu bar and Dock, or shows them when the mouse reaches the edge. The title bar can go too. A tiled window leaves its tile to the other windows and takes it back when it leaves real fullscreen.

yabai loads a small library into the app for this, so it needs the [scripting addition](#scripting-addition-optional) and one more sudoers row:

```sh
sudo yabai --load-sa   # installs the library next to the scripting addition

row="$(mktemp)"
echo "$(whoami) ALL=(root) NOPASSWD: sha256:$(shasum -a 256 "$(which yabai)" | cut -d " " -f 1) $(which yabai) --load-rfs [0-9]*" > "$row"
visudo -cf "$row" && sudo install -o root -g wheel -m 0440 "$row" /private/etc/sudoers.d/yabai-rfs
rm "$row"
```

Run the last four lines again after every upgrade of yabai, because the row only allows the build with this `sha256` digest. If you have an older row that ends with `--load-rfs *` and has no digest, replace it: any program that runs as you could swap the file in `/opt/homebrew/bin` and become root. The digest makes that much harder, but does not rule it out, as sudo on macOS checks the file shortly before it starts it.

Toggle the focused window, from a key binding for example:

```sh
yabai -m window --toggle real-fullscreen
```

Set the defaults, and pick apps and options with rules in `yabairc`:

```sh
yabai -m config real_fullscreen_menubar  hide   # hide | hover | show
yabai -m config real_fullscreen_dock     hide   # hide | hover | show
yabai -m config real_fullscreen_titlebar on     # off removes the title bar and toolbar

# load it as the app starts, so its green button and ctrl+cmd+f use real fullscreen
yabai -m rule --add app="^Telegram$" real-fullscreen=on titlebar=off menubar=hover
yabai -m rule --add app="^Notes$"    real-fullscreen=on menubar=show dock=show
yabai -m rule --add app="^Finder$"   real-fullscreen=off   # keep it out of this app
```

What to expect:

- Apps in the App Sandbox work, such as TextEdit, Notes and Telegram.
- Apps whose code signature uses library-validation refuse the library, such as Finder, Safari and Chromium-based browsers. Run `yabai --check-rfs` to see which running apps are ready and which need `amfi_get_out_of_my_way=1` in the boot-args (or `yabai --check-rfs <app|path|pid>` for a single app). `--toggle` also prints the reason. Apps running under Rosetta are not supported.
- Once the library is loaded, the green button and ctrl+cmd+f of that app use real fullscreen instead of a fullscreen space until the app quits.
- If loading fails for an app that a rule matched, yabai does not try again until the app restarts. `--toggle` always tries again and shows the error.

Real fullscreen is a port of [RealFullScreen](https://github.com/Christian-SC26/RealFullScreen). Options and rule keys: `man yabai`.

## What's different from upstream

- **Real fullscreen.** A window fills the whole display without a new space, with the menu bar, Dock and title bar hidden. Pick apps and options with rules. See [Real fullscreen](#real-fullscreen).
- **`scroll` and `accordion` layouts.** `scroll` keeps windows in a horizontal row that moves with focus. `accordion` expands the focused window and keeps the title bars of the others in view. Set one with `yabai -m space --layout scroll`. The windows slide to their place if the scripting addition is loaded.
- **Animated space switch.** `yabai -m config space_animation_duration 0.3` slides to the space you focus, like the swipe of macOS, and `yabai -m config space_animation fade` fades to it instead. It is off by default and needs the scripting addition.
- **Scripting addition on macOS 27.0–27.3.** `sudo yabai --load-sa` works on macOS 27. On 27.2+, where Apple removed the Dock function for moving spaces, `space --move`, `--swap` and `--display` move spaces through the WindowServer instead.
- **Space switching with SIP enabled.** `yabai -m space --focus` works without the scripting addition on macOS 27. Jumps across several spaces land on the right space (7.1.37). The swipe direction follows your natural scrolling setting, or set it with `space_gesture_natural_scrolling`.
- **Focus fixes.** Activating an app switches to its space, even after `space --focus`. Focusing an empty space stays there. Focus and the menu bar stay in sync after Mission Control.
- **Mission Control on macOS 27 (7.2.0).** A swipe down leaves Mission Control on the window under the cursor, like a click. macOS 27.2 activates an app on another space when Mission Control opens ([#7](https://github.com/Christian-SC26/yabai/issues/7)); yabai undoes that, so Mission Control stays on your space.
- **Native macOS tabs in one tile (7.3.0).** With `window_native_tabs on`, the tabs of Terminal, Finder, Ghostty and other apps with native tabs share one tile, so opening, switching and closing tabs no longer changes the layout ([#9](https://github.com/Christian-SC26/yabai/issues/9)).
- **Mouse.** BSP splits resize live while you drag (`mouse_bsp_live_resize`). The mouse event tap runs on its own thread, so clicks are not dropped while an app blocks the Accessibility API.
- **Sessions and layouts.** `yabai -m space --save-session`, `--load-session`, `--save-layout` and `--load-layout` save and restore spaces and window trees.
- **Signed and notarized releases.** Each release binary carries a Developer ID signature and Apple notarization.

Full list with issue links: [CHANGELOG.md](CHANGELOG.md).

## Install

With Homebrew:

```sh
brew install christian-sc26/formulae/yabai
yabai --start-service
```

macOS asks for Accessibility access on first launch. The entry to allow is `~/Library/Application Support/yabai/yabai`:

- **macOS 27.3 and later:** open **System Settings → Privacy & Security → System & App Protection Override** (not *Accessibility*, which is reserved for assistive apps). Add `~/Library/Application Support/yabai/yabai`, click **Override System Protections** (the left button, not *Choose Apps*), confirm each item in the review window, and click **Allow System & App Protection Override** so the entry reads *Control your entire Mac and all apps*. Per-app access and *Input Monitoring* are not enough.
- **macOS 27.2 and earlier:** grant access in **System Settings → Privacy & Security → Accessibility**.

Then run `yabai --restart-service`.

Use the full name `christian-sc26/formulae/yabai` in every brew command. If the upstream tap `asmvik/formulae` is also installed, `brew upgrade yabai` stops with "Formulae found in multiple taps".

To upgrade:

```sh
brew upgrade christian-sc26/formulae/yabai
yabai --restart-service
```

The service runs a copy of yabai at `~/Library/Application Support/yabai/yabai`, and `yabai --start-service` or `--restart-service` refreshes that copy. macOS keeps Accessibility and Screen Recording access by path and signature, so access granted once stays after upgrades. Run `yabai --restart-service` after every upgrade so the service picks up the new version.

Coming from a release before 7.9.0, grant access once more for the new path, then remove the old `yabai` entries from the Accessibility / System & App Protection Override list.

### Switching from upstream yabai

```sh
yabai --stop-service
brew uninstall yabai
brew install christian-sc26/formulae/yabai
yabai --start-service
```

### Without Homebrew

Universal binaries (Apple Silicon and Intel) are on the [releases page](https://github.com/Christian-SC26/yabai/releases). The install script downloads the current release and checks its SHA-256:

```sh
curl -fsSL https://raw.githubusercontent.com/Christian-SC26/yabai/master/scripts/install.sh | sh
```

### Scripting addition (optional)

Some features, such as moving spaces or changing window layers, need the scripting addition injected into Dock.app. That requires [partially disabling SIP](https://github.com/asmvik/yabai/wiki/Disabling-System-Integrity-Protection). Then:

```sh
sudo yabai --load-sa
```

To load it without a password prompt and after every Dock restart, follow [Configure scripting addition](https://github.com/asmvik/yabai/wiki/Installing-yabai-(latest-release)#configure-scripting-addition) in the upstream wiki.

## Usage

yabai reads `~/.config/yabai/yabairc` on start. Copy the example config as a starting point:

```sh
mkdir -p ~/.config/yabai
cp "$(brew --prefix)/share/yabai/examples/yabairc" ~/.config/yabai/yabairc
```

Common commands:

```sh
yabai -m config layout bsp          # tile windows on all spaces
yabai -m window --focus west        # focus the window to the left
yabai -m space --focus 3            # go to space 3
yabai -m window --space 2           # move the focused window to space 2
yabai -m query --windows --window   # print the focused window as JSON
```

Every command and setting is documented in [doc/yabai.asciidoc](doc/yabai.asciidoc) (`man yabai`). The [upstream wiki](https://github.com/asmvik/yabai/wiki) covers configuration and common setups.

## Requirements and caveats

- macOS 11 Big Sur or later on Intel, macOS 12 Monterey or later on Apple Silicon.
- System Settings → Desktop & Dock → Mission Control: turn **on** "Displays have separate Spaces" and turn **off** "Automatically rearrange Spaces based on most recent use".
- Window animations need Screen Recording permission. Nothing else does.
- Do not disable the Finder desktop (`defaults write com.apple.finder CreateDesktop`). Without it, empty spaces cannot be focused.
- Native tabs in NSDocument apps such as Finder and Terminal work best with the optional `window_native_tabs on` config enabled. Without it, avoid tabs there, or make those windows float with a rule.
- Disabling SIP lowers the security of your Mac. Read [Apple's notes on SIP](https://support.apple.com/en-us/HT204899) before you do it. The core features work with SIP enabled.

## When to use upstream instead

If you are not on macOS 27 and upstream yabai works for you, stay with [asmvik/yabai](https://github.com/asmvik/yabai). Its author maintains the project and the wiki. This fork follows upstream and adds fixes on top.

## License and credits

MIT, see [LICENSE.txt](LICENSE.txt). [Åsmund Vikane](https://github.com/asmvik) created and maintains yabai. [@fools-mate](https://github.com/fools-mate) drew the logo and banner, and [@dominiklohmann](https://github.com/dominiklohmann) wrote much of the documentation.
