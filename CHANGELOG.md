# Changelog

All notable changes to this project will be documented in this file.

This project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [7.15.0] - 2027-01-02
### Added
- **`split_algorithm master`**: keeps the first window as the master pane and tiles the others beside it. `master_side` puts it `left` (the default), `right`, `top`, `bottom` or in the `center`, for all spaces or for one ([#49](https://github.com/Christian-SC26/yabai/pull/49))
- **`split_algorithm spiral` and `dwindle` like in bspwm**: `spiral` rotates the tree around the place where a window is inserted or removed, `dwindle` splits the longer side of each window as it is now. Splits set by hand stay as they are ([#48](https://github.com/Christian-SC26/yabai/pull/48))
- **`focus_restore`**: when the focused window is closed, minimized, hidden or sent to another space, focus goes back to the window that had it before on that space. `space --focus` also returns to the last focused window there (`off` by default)
- **`window_hidden_float_follows_space`**: floating windows that are hidden show up on the current space when they come back, instead of switching to the one they were hidden on (`off` by default, needs the scripting addition)
- **`notch`**: with `notch off`, windows can use the row of the camera while the menu bar is hidden (`on` by default)
- **`window --refresh`**: looks for windows that yabai missed, because the application did not report them
- **`window --deminimize last`** brings back the window minimized last and focuses it, and **`window --resize`** takes a percentage of the display (`right:5%:0`)
- **`identifier` in rules and queries**: the accessibility identifier of a window, for windows that can not be told apart by title. Window queries also have `is-pip`
- **`yabai --check-sa`** tells whether the scripting addition is loaded and has the right version
- **`focus_follows_mouse_delay`**: waits for the given number of seconds with the mouse over another window or display before `focus_follows_mouse` switches focus to it (`0.0`, the default, switches immediately). Leaving the window, clicking, scrolling, or changing focus cancels the pending switch ([#45](https://github.com/Christian-SC26/yabai/issues/45))
- **`scroll_edge_switch`**: switches to the neighboring column in the `scroll` layout when pushing the mouse against the left or right outer edge of the display, including when a column is in `zoom-fullscreen`. Top and bottom corners are ignored so macOS Hot Corners stay out of the way, and edges next to another display are skipped (`off` by default) ([#43](https://github.com/Christian-SC26/yabai/issues/43))

### Changed
- **`split_type` is now an alias of `split_algorithm`**, which also takes `vertical` and `horizontal`. `split_type` still works. Changing the algorithm of a space lays out its windows anew ([#47](https://github.com/Christian-SC26/yabai/pull/47))
- **Commands of signals do not use the permissions of yabai anymore**: an action that needs Accessibility or Screen Recording access has to get it for itself. Before, any program could run a command with those of yabai by adding a signal
- **Mistakes in rules and signals are refused**: a key given twice, a filter that the event does not have (`event=space_changed app=...`), and a regex that would take too long

### Security
- **Sudoers row for real fullscreen: please replace it**. The row in the README had no digest, so any program that runs as you could swap `yabai` in `/opt/homebrew/bin` and become root. Set up the new one from [Real fullscreen](README.md#real-fullscreen), and again after every upgrade
- **`--load-rfs`** only takes a process that belongs to the user in every respect, checks that again once it has hold of it, and starts its loader without a shell. Its errors are shown when it is run by hand
- **Commands of root**: `--load-sa` and `--uninstall-sa` ran `chmod`, `codesign` and `rm` from the `PATH` of the user, so a program with one of these names could become root. They now use the ones of macOS

### Fixed
- **Crash when a window closes right before its application quits**: the two events could free the window twice
- **Application in front at the start**: yabai did not notice that an application came to the front while it was still launching
- **Mouse drags that end in Mission Control**: the window went on following the mouse afterwards. Windows dropped into the `scroll` and `accordion` layouts are now laid out right away, also when stacked or put into a column
- **Windows of another space**: stacking a window onto one of another space moves it there, and a window that stops floating is tiled on its own space instead of the active one
- **`space --layout float`**: the windows go back to their normal layer and get their shadow back
- **Mistyped commands acting on the active space or window**: after an unknown command, the rest of the message was still carried out, so `space mail --destroy` destroyed the active space and `window foo --close` closed the focused window
- **Values of commands**: settings that take a fraction also take a whole number (`window_opacity_duration 0`), and a wrong type (`--move foo:1:1`), a grid without rows or columns, a negative duration and a wrong `external_bar` are refused. The selector `recent` fails if the space or display is gone, and `auto_balance` prints the value it was given
- **JSON of queries**: labels and scratchpad names with quotes made it invalid, and so did a display without spaces, for example while displays wake up
- **Exit status of `yabai -m`**: an error after other output was not noticed
- **Focusing a space without the scripting addition**: the command reports it when macOS did not get the swipe
- **Windows found late**: a window that yabai only finds when its application gains focus gets one-shot rules and raises `window_created`
- **Rules for real fullscreen**: removing a rule no longer undoes `real-fullscreen=off` of a one-shot rule or of `rule --apply`, and replacing a rule by its label undoes what the old one did
- **Real fullscreen**: a window in native fullscreen can leave it again, and applications that hide the menu bar themselves are left alone
- **Dock**: a client that hangs up early could end the Dock, and every message left some memory behind there. `--load-sa` reports a payload that did not start. The version of the scripting addition changes to 2.1.54
- **Dock crash after destroying the active space**: seen once. The current space was written to an object that the Dock had already replaced
- **Config files with a space in their path** were not run when executable
- **Swapping windows in the `scroll` layout** keeps `zoom-fullscreen`, and `window --ratio` says that it only works in the `bsp` layout
- **Swapping zoomed windows between two spaces with the `scroll` layout**: each could take the size of the other display, and yabai could crash once one of the spaces was gone
- **Key focus between windows of one application**: `window --focus` makes the requested window the one that gets the keyboard, and a late report about an older focus change no longer takes it back
- **Windows that open without a size** do not take a tile until they have one
- **Windows left untiled**: a window of a space that was not visible at the start is picked up as soon as its space shows
- **Windows that an application closes and shows again** react to yabai again, when they came back as a new accessibility element
- **`focus_follows_mouse` stopping for good** after a menu, a swipe or a focus request whose end was never reported
- **Displays that are connected, wake up or start mirroring** could end yabai or leave windows on the wrong display
- **Empty spaces and picture-in-picture**: focusing a space that only has a sticky window stays there, instead of going back to the previous space
- **Layers of windows that are not tiled anymore**: windows stayed below all others after their space was destroyed
- **Directional commands and `zoom`**: a window covered by a zoomed one is only chosen when nothing else is on that side
- **Clients that stop halfway** hold yabai up for a second at most, and numbers such as `nan` and `inf` are refused
- **Repeating `space --focus` without the scripting addition** while the swipe is still going on is not an error

## [7.14.0] - 2026-12-23
### Added
- **`space_animation_duration` and `space_animation`**: animates the switch when yabai focuses a space, for as many seconds as given (0.0, the default, turns it off). `space_animation slide`, the default, moves the spaces sideways like the swipe of macOS, and `fade` lets the focused space fade in over the previous one. The spaces themselves are animated, so windows keep their shadows and Screen Recording access is not needed. Focus changes at the start of the animation, and focusing another space during it goes on from there. This needs the scripting addition, whose version changes to 2.1.51
- **Column width in the `scroll` layout**: resizing a window with the mouse or `window --resize` changes the width of its column, and the other columns move over instead of being squeezed. `--resize abs:<width>:0` sets a width, `space --balance` puts all columns back to `scroll_column_width` ([#39](https://github.com/Christian-SC26/yabai/issues/39))
- **`mouse_scroll_modifier`**: hold this key and scroll with the mouse wheel or the trackpad to move through the columns of the `scroll` layout, on the display below the cursor and without changing focus. On a trackpad the columns follow the fingers, roll on after a flick and come to rest at the nearest column, if the scripting addition is loaded; a wheel goes by one column per notch. With `mouse_scroll_snap off` the row stays wherever it stops instead. In the `accordion` layout the next window slides over the expanded one along with the fingers, and gains focus when they are lifted. The modifier is `none` by default, and scrolling does not pass through yabai then ([#42](https://github.com/Christian-SC26/yabai/issues/42))
- **`window --toggle zoom-peek`**: like `zoom-fullscreen` in the `scroll` layout, but part of the next columns stays visible at the sides, as much as `scroll_peek_width`
- **Several windows in one column of the `scroll` layout**: `window --toggle column` moves a window into the column before it, below the windows there, and out of it again, and `window --warp` moves it into the column of the given window. With the mouse, dropping a window on the upper or lower part of another one puts it in that column, and on the left or right part beside it, as the preview shows. The heights can be changed with the mouse or `window --resize` ([#41](https://github.com/Christian-SC26/yabai/issues/41))
- **`window --swap-column`**: moves a column of the `scroll` layout with all its windows, by swapping it with the column of the given window, for example `--swap-column next`. Widths and heights stay as they were. In the `accordion` layout it moves the window, so one key binding works in both ([#41](https://github.com/Christian-SC26/yabai/issues/41))

### Changed
- **`zoom-fullscreen` in the `scroll` layout**: the column of the window becomes as wide as the layout and stays that way when it loses focus, and the other columns move aside. Before, the window covered the layout only while it had focus, and changed its size every time focus came and went. Toggling it again brings back the width the column had, and resizing it or `space --balance` ends it as well ([#43](https://github.com/Christian-SC26/yabai/issues/43))

### Fixed
- **Windows with a min width in the `scroll` layout**: a window that can not be as narrow as its column (Spotify) reached past the edge of the display and covered the next column. The column is now as wide as the window needs, also when the application does not report its min width, and part of the next column stays visible beside it ([#40](https://github.com/Christian-SC26/yabai/issues/40))
- **Scrolled windows leaving a second display**: in the `scroll` layout on a display other than the main one, a window sliding past the outer edge could be moved to a space of the main display
- **Next column of the `scroll` layout beside a second display**: at an edge with another display next to it, a column that did not fit was hidden completely, which left an empty strip and no sign that there are more windows. It now goes past the edge by half of its width at most, where macOS cuts it off, and shows from below the column in view, which slides off it when it gains focus. A wide column further away no longer shows in the gaps between the ones in view
- **Scrolled windows jumping to the display beside them**: a column at an edge with another display next to it could be moved to that display when its size changed there, for example a window with `zoom-fullscreen` that gained or lost focus. It is now resized where its center stays on its own display, and put back if the application still moves it across
- **Windows jumping about beside a column of several windows**: in the `scroll` layout, windows out of view that would show in the gaps of such a column were put below the display. Applications bring their windows back from there, so they went back and forth without end, for example after `zoom-fullscreen`. They are now behind a window that covers them, or at the edge of the display
- **`zoom-fullscreen` changing other windows in the `scroll` layout**: the columns that went out of view behind the zoomed one also got another width, and back again when the zoom ended
- **Commands going to a window of the previous space**: after `window --focus` of a window on another space, yabai could still take the last focused window for the one with focus, so the `scroll` layout did not bring a zoomed window into view
- **Scrolled row going back to the focused window**: after `space --scroll`, an update of the layout for another reason, such as a window that got its size late, took the row back to the window with focus. It now stays until focus changes or a command changes that window
- **`mouse_follows_focus` in the `scroll` and `accordion` layouts**: the mouse went by the place of the window from before the layout moved it, so it often stayed where it was, and with `focus_follows_mouse` the next movement gave focus back to the previous window. It now goes to where the window ends up, also when `zoom-fullscreen` or `zoom-peek` moves the focused window away from it ([#43](https://github.com/Christian-SC26/yabai/issues/43))
- **Scrolled windows with an outdated scripting addition**: after an update without `sudo yabai --load-sa`, the Dock ignored the order of the windows but still moved them, so the focused window covered the next column once it was scrolled out of view. yabai now orders the windows in the way the older scripting addition knows, and shows a notification that it is outdated ([#42](https://github.com/Christian-SC26/yabai/issues/42))
- **Other window of an application flashing in the `scroll` and `accordion` layouts**: focusing a window that was in view already also raised the last used window of the same application, which showed on top of the one it was hidden behind for a moment. Focusing a window far out of view, such as going from the first column on to the last, showed that window there as well ([#42](https://github.com/Christian-SC26/yabai/issues/42))
- **Order of scrolled windows**: when the application raised its window at the same moment, a column out of view could end up above the one it belongs behind and cover it
- **Moving on through scrolled windows beside a second display**: from the second `window --focus next` in a row on, the next column showed on top of the one in view at once, instead of being uncovered as that one slides away
- **Windows that move themselves in the `scroll` layout**: some applications (Gemini) pull a window that is partly out of view back to the edge of the display when it gains focus, so its column jumped there instead of sliding in, and flashed over the next one. It now slides from where it was, like the others
- **Animation of the `accordion` layout when going back**: after `window --focus next`, the first `prev` showed the previous window at once instead of sliding the expanded one away
- **Commands blocked by an application that hangs**: after a restart of yabai, an application that does not respond held up every command and event for 7 seconds at a time, up to 10 times in a row. An attempt to connect to it now takes 1 second at most, and the attempts are further apart
- **Windows showing on the space beside theirs during the slide**: with `space_animation slide`, windows that reach past the edge of the display, such as the next columns of the `scroll` layout, slid across the focused space and disappeared at the end. Each space is now cut off where the next one begins.
- **Stacks in the `scroll` and `accordion` layouts**: only the window on top of a stack moved when the layout changed. The ones below it stayed where they were until they gained focus, and could show at the edge of another window
- **Clicking a window in Mission Control on macOS 27**: yabai sometimes put the previous application back in front right after the click, so the clicked window did not get focus. The workaround for macOS 27.2 activating an application by itself ([#7](https://github.com/Christian-SC26/yabai/issues/7)) now leaves an activation alone after a click in Mission Control

## [7.13.0] - 2026-12-22
### Added
- **`zoom-fullscreen` in the `scroll` and `accordion` layouts**: `window --toggle zoom-fullscreen` did nothing there. The window now covers the whole layout while it is the last focused window of it, goes back to its own place when another one gains focus, and covers it again when focus returns ([#38](https://github.com/Christian-SC26/yabai/issues/38))

### Fixed
- **Real fullscreen in the `scroll` and `accordion` layouts**: a window that went into real fullscreen was put back into its column. It is now left alone until it leaves, as in the `bsp` layout ([#38](https://github.com/Christian-SC26/yabai/issues/38))

## [7.12.0] - 2026-12-22
### Added
- **`scroll` and `accordion` layouts**: `scroll` puts windows in a horizontal row of columns that moves to keep the focused one in view, with part of the next column visible at the sides (`scroll_column_width`, `scroll_peek_width`, `scroll_reversed`, `space --scroll`). `accordion` expands the focused window and leaves the title bars of the others visible above and below it (`accordion_ribbon_width`). Windows slide to their place (`layout_animation_duration`), which moves the windows themselves through the scripting addition (2.1.43, run `--load-sa` again) and needs no Screen Recording access. Windows stay on their own display: a column that does not fit next to another display is hidden behind the outermost one ([#32](https://github.com/Christian-SC26/yabai/pull/32), thanks @wiggly-sheets)
- **`examples/try-layouts.sh`**: turns the new layouts and key bindings on for a space, prints what a bug report needs, and puts everything back

### Fixed
- **Scripting addition on Macs whose Dock runs its `arm64e.x1` slice**: `--load-sa` killed the Dock with a pointer authentication violation (seen on an M6 with macOS 27.3), because the `arm64e` loader wrote addresses from its own shared cache into a process that maps another one. The loader now has an `arm64e.x1` slice as well, picks the slice whose shared cache matches the target (the Dock, or an app for real fullscreen), and refuses to inject when none does. Bumps the scripting addition (`OSAX_VERSION`) to `2.1.42` ([#35](https://github.com/Christian-SC26/yabai/issues/35), [#36](https://github.com/Christian-SC26/yabai/pull/36))
- **Windows left floating after capture on an inactive space**: macOS can withhold the role or subrole of a window on an inactive space, and yabai then kept it floating until a restart (seen with WeChat on macOS 27.2). Such a window is now classified again, with a fresh accessibility reference if the application lists one, once its space is visible, also when `rule --apply` runs in between ([#34](https://github.com/Christian-SC26/yabai/pull/34))

## [7.11.1] - 2026-12-15
### Fixed
- **macOS 27.3 Accessibility trust check**: on macOS 27.3+, `AXIsProcessTrusted()` and `AXIsProcessTrustedWithOptions()` without a target return true even when only per-app access (*Choose Apps*) is granted instead of global *Override System Protections*. yabai now passes `kAXTrustedCheckOptionTargetBundleIdentifier = kAXTrustedCheckTargetAllApplications` (resolved via `dlsym` for backwards compatibility) at startup and in the runtime revocation watcher so partial per-app access is rejected instead of starting with a broken mouse event tap and `kAXErrorAPIDisabled` errors on unmanaged apps ([#19](https://github.com/Christian-SC26/yabai/issues/19))
- **Mouse event tap refusal warning**: point the non-fatal event tap retry warning to full Accessibility / *System & App Protection Override* access instead of *Input Monitoring*, since active (`kCGEventTapOptionDefault`) taps require global `kTCCServicePostEvent` ([#19](https://github.com/Christian-SC26/yabai/issues/19))
- **Managed window registration on BSP stack, warp, and swap**: register managed windows after inserting or swapping them into the target view tree during sibling warp onto an insertion point (e.g. `--insert stack` + `--warp`), cross-space warp, and cross-space swap, and clear consumed `insertion_point`. Fixes windows being silently dropped from `managed_window`, becoming unresponsive to window/mouse actions, and duplicating into a second leaf with layout holes ([#30](https://github.com/Christian-SC26/yabai/issues/30))

### Changed
- **macOS 27.3 documentation**: document the macOS 27.3+ *System Settings → Privacy & Security → System & App Protection Override → Override System Protections* setup flow in `README.md` and note verified macOS 27.3 scripting addition support ([#19](https://github.com/Christian-SC26/yabai/issues/19))

## [7.11.0] - 2026-12-08
### Added
- **Real fullscreen new-window policy (`real_fullscreen_new_window`)**: configure how yabai handles focus moving to another non-float window while a window is in real fullscreen (`legacy`, `suspend`, or `above`). `suspend` leaves real fullscreen while another window on the same space is focused and re-enters when the real-fullscreen window is focused again; `above` raises newly created non-float windows onto `LAYER_ABOVE` until they lose focus or real fullscreen ends ([#28](https://github.com/Christian-SC26/yabai/pull/28))
- **Per-window real fullscreen titlebar rules**: `titlebar=on|off` rules now apply only to the matched window rather than the entire application, keeping per-window overrides intact across `configure` updates, cleaning them up when rules are removed (while preserving one-shot overrides), and handling `CGWindowID > INT_MAX` consistently ([#29](https://github.com/Christian-SC26/yabai/pull/29))

### Fixed
- **Real fullscreen correctness and window eligibility**: use unsigned window IDs in the real-fullscreen payload and daemon, refuse real fullscreen for ineligible windows, keep real-fullscreen windows out of the BSP tiling layout, and bump scripting addition (`OSAX_VERSION`) to `2.1.41` ([#25](https://github.com/Christian-SC26/yabai/pull/25))
- **Non-blocking real fullscreen injection**: load the real-fullscreen payload asynchronously off the event loop with a short `hello` grace window, generation guard, timeout handling, manual `--load-rfs` support, and pending toggle cleanup on failure or window destruction ([#26](https://github.com/Christian-SC26/yabai/pull/26))
- **Disabling real fullscreen via rules (`real-fullscreen=off`)**: actively disable and uninstall real fullscreen in already-loaded apps when a rule turns it off, re-enable it when the `off` rule is removed, and document SIP / AMFI security trade-offs in the manual ([#27](https://github.com/Christian-SC26/yabai/pull/27))
- **Real fullscreen `above` policy space fallback**: resolve the target space from a window's managed view or `window_space()` when a rule (such as `space=`) or native tab swap places the window before `WINDOW_CREATED` computes `sid`

## [7.10.0] - 2026-12-07
### Added
- **Real fullscreen compatibility check (`--check-rfs`)**: `yabai --check-rfs` reports whether `amfi_get_out_of_my_way=1` is set in `boot-args` and lists running GUI applications grouped by whether they are ready for real fullscreen or require `amfi_get_out_of_my_way=1` due to `library-validation` (such as Finder, Safari, and Chromium-based browsers), or are unsupported (Rosetta). Passing an app name, `.app` path, or PID (`yabai --check-rfs Finder`) checks that single application and exits 0 if ready or 1 otherwise ([#23](https://github.com/Christian-SC26/yabai/issues/23))

## [7.9.1] - 2026-12-07
### Fixed
- **Windows tiled again after the service restarts**: an application that was busy while yabai started was skipped when yabai looked for its windows, so its windows were never tracked and kept their old frames, as if they were floating. yabai now retries such an application the way it retries one that launches, and tiles its windows. A window that was floated because a capture check answered wrong is now re-checked when its space is validated, and tiled again if it qualifies. A window yabai never saw created, such as one that was ordered out while it captured the application, is captured when the application is next brought to the front.

## [7.9.0] - 2026-12-04
### Changed
- **Accessibility access survives upgrades**: the service now runs a copy of yabai at `~/Library/Application Support/yabai/yabai` instead of the Homebrew path, which changes with every version. macOS keeps Accessibility and Screen Recording access by path and Developer ID signature, so after `brew upgrade` and `yabai --restart-service` the new version keeps it. `--start-service` and `--restart-service` refresh the copy when it differs and point an older service file at it. Grant access once for the new path when coming from an older release, and remove the old entries
- **Reminder to restart after an upgrade**: the copy the service runs is not touched by `brew upgrade`, so yabai checks at startup and every hour whether the `yabai` on `PATH` is a different build, and then logs and notifies once to run `yabai --restart-service`

### Fixed
- **No more frozen clicks after taking Accessibility access away**: a running yabai that lost access kept its mouse event tap enabled, so every click waited for the tap to time out. yabai now quits when the tap times out without access, and checks access every 5 seconds; launchd starts it again, and it waits for access at startup

### Added
- **Real fullscreen**: `window --toggle real-fullscreen` stretches a window across the whole display, menu bar and camera-notch row included, on the space it is on, without a native fullscreen space. While it has focus, the app hides the menu bar and Dock or shows them on hover, and can drop the title bar. A tiled window leaves its tile to its neighbours and gets it back when it leaves. This is RealFullScreen ported into yabai: `sudo yabai --load-sa` installs its library next to the scripting addition, and yabai loads it into an app with `sudo yabai --load-rfs <pid>`, which needs a sudoers row (see [Real fullscreen](README.md#real-fullscreen)). Rules choose the apps and options, and three settings give the defaults:

  ```sh
  yabai -m config real_fullscreen_menubar  hide   # hide | hover | show
  yabai -m config real_fullscreen_dock     hide   # hide | hover | show
  yabai -m config real_fullscreen_titlebar on     # off removes the title bar and toolbar
  yabai -m rule --add app="^Telegram$" real-fullscreen=on titlebar=off menubar=hover
  yabai -m rule --add app="^Finder$"   real-fullscreen=off
  ```

  With `real-fullscreen=on` the library is loaded as the app starts, so its green button and ctrl+cmd+f use real fullscreen. Apps in the App Sandbox work. Apps whose code signature uses library-validation (Safari, Chromium-based browsers) are refused with the reason, unless the boot-args contain `amfi_get_out_of_my_way=1`, and so are apps under Rosetta

  **Open for discussion**: honestly, this feature is questionable and seems to weigh the project down: it loads code into other apps, needs SIP off and a sudoers row, and goes beyond what a tiling window manager does. I am ready to talk it over and, if needed, drop it from yabai ([#23](https://github.com/Christian-SC26/yabai/issues/23))
- **Windows stretched across the display by RealFullScreen are left alone**: a managed window that fills its whole display without yabai putting it there (the standalone `rfs` tool does this too) is no longer flushed back into its tile, which undid the fullscreen at once. yabai stops managing it and tiles it again when it leaves

## [7.8.0] - 2026-12-04
### Changed
- **Windows that can not be resized keep their own size**: the WindowServer reports no size limits at all for a window that is not resizable, so `window_size_constraints` tiled it like any other window. A narrow one left an empty strip in its tile, and a wide one covered its neighbour or went off screen. Its own size is now both its min and its max size, and its neighbours take the rest of the space ([#18](https://github.com/Christian-SC26/yabai/issues/18))

### Fixed
- **Windows with a learned min size can be resized by hand again**: with `window_size_learning`, a resize with the mouse, `--resize` or `--ratio rel:` moved the hidden split ratio rather than the split as shown. While a learned min size held the split away from that ratio, the resize changed nothing and the window snapped back, even when it was made larger. Resizes now start from the split as shown and forget the learned min sizes of the windows under the moved split, so a window that still refuses the smaller tile has its min size learned again ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Min sizes are learned again after a live mouse resize**: a resize with `mouse_modifier` forgot the learned min sizes but never read the window frames back, so a window that refused its smaller tile kept overlapping its neighbour. The space is now laid out once more when the mouse button is released ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Min sizes are learned with window animations on**: while `window_animation_duration` was set, frames were not read back after a layout, so a window that refused its tile after a manual resize forgot its learned min size and overlapped its neighbour for good ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Application icons in the stack indicator no longer stay missing**: with `stack_indicator_style icons`, an application caught while it was still launching got the grey placeholder instead of its icon until it quit. A failed icon load is no longer cached, so the icon appears on the next redraw ([#20](https://github.com/Christian-SC26/yabai/issues/20))

## [7.7.0] - 2026-12-03
### Added
- **Right-side stack indicators**: `stack_indicator` now follows the stack's side in BSP layouts — stacks touching the left edge use `left_padding`, stacks touching the right edge use `right_padding`, and full-width stacks (such as in a `stack` space) prefer `left_padding` and fall back to `right_padding`. Swapping or warping a stack between sides updates the indicator immediately ([#20](https://github.com/Christian-SC26/yabai/issues/20))
- **Application icon stack indicators (`stack_indicator_style`)**: with `yabai -m config stack_indicator_style icons`, the stack indicator draws each window's application icon instead of plain segments (`bar`, the default). Icons size to fit the available padding (requires at least 16 points, capped at 28pt), highlight the focused window with a frosted pill at full opacity, and dim unfocused windows ([#20](https://github.com/Christian-SC26/yabai/issues/20))

## [7.6.0] - 2026-12-02
### Added
- **Size-aware tiling (`window_size_constraints`)**: with `yabai -m config window_size_constraints on`, bsp layouts respect the smallest and largest size that applications allow for their windows. A window that needs more room takes it from its neighbour instead of overlapping it, and the room that a window of a fixed or limited size can not use (System Settings is 754 points wide) goes to its neighbour instead of being left empty. The split ratio is kept, so the layout returns to it once the window with the limit is gone. Disabled by default ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Learn unreported min sizes (`window_size_learning`)**: some applications enforce a min size that they never report, such as Mail with its sidebar shown, so `window_size_constraints` alone can not make room for them. With `yabai -m config window_size_learning on` as well, a window that stays more than 24 points larger than its tile has that size learned as its min, and its neighbour gives way instead of being covered. The learned size is forgotten when the window stops being tiled or the setting is turned off. Disabled by default ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Windows that resize in steps (`window_size_steps`)**: terminals such as Terminal round the size of their tile to their character grid, a few points off, which left a gap or overlapped their neighbour (and shifted their grid when a tab bar was shown). With `yabai -m config window_size_steps on`, the size a window settles at is remembered and given to it right away on the next layout, while its neighbour takes up the difference. Two terminals side by side settle together. Disabled by default ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Windows that do not fit (`window_size_overflow`)**: with `window_size_constraints`, when the min sizes of the windows on a bsp space no longer fit together, `yabai -m config window_size_overflow float` floats the window tiled last so that the others fit without overlapping, while `overlap` (the default) keeps it tiled. Either way the new `window_size_overflow` signal is triggered once for that window, for scripts that want to handle it themselves ([#18](https://github.com/Christian-SC26/yabai/issues/18))
- **Window size limits in queries (`min-size`, `max-size`)**: `yabai -m query --windows` now reports the smallest and largest size the application allows for each window, read from the WindowServer, so scripts can tell a window of a fixed size (System Settings has a fixed width) or a large minimum size (Activity Monitor) before tiling it. A `null` dimension has no limit. This is the groundwork for size-aware tiling ([#18](https://github.com/Christian-SC26/yabai/issues/18))

## [7.5.1] - 2026-12-02
### Fixed
- **Native tabs flicker again on a new tab or a tab switch**: since 7.3.6, with `window_native_tabs on`, the tab that was hidden by `cmd + t` or by a tab switch was taken out of the layout at once, before the new tab could take its tile. The new tab was then tiled as a separate window and the layout reflowed twice, so the window flickered and switching tabs with the mouse could shuffle the layout. yabai now leaves hidden tabs to the tab handover and only untiles a window that is still hidden a moment later
- **yabai no longer aborts when the mouse event tap cannot be created**: when macOS refuses Input Monitoring access (seen on the macOS 27.3 beta with yabai started as a launchd agent), yabai used to exit with `could not start mouse handler! abort..`, and `KeepAlive` restarted it in an endless loop. It now prints a warning once, keeps tiling without the mouse features (`focus_follows_mouse`, `mouse_modifier` actions), and retries every 5 seconds, enabling them as soon as access is granted ([#19](https://github.com/Christian-SC26/yabai/issues/19))

## [7.5.0] - 2026-12-01
### Added
- **Floating windows behind the focused window (`float_layer`)**: with `yabai -m config float_layer focused`, a floating window stays in front of the managed windows only while it has focus. When a managed window gets focus it comes to the front, and the floating windows go behind it, as they would without a window manager. `above` (the default) keeps the current behaviour, where floating windows always cover managed ones. Windows given an explicit `--sub-layer` are left alone. This replaces scripts that re-layer windows from a `window_focused` signal ([#17](https://github.com/Christian-SC26/yabai/pull/17) by @farhantamzid)
- **Summon an application (`window --summon`, `window --return`)**: `yabai -m window --summon Ghostty` brings the application's window to the active space and focuses it, and sends it back to its home space when it is already there. `yabai -m window --return Ghostty` sends it home and focuses that space, or only focuses the space when the application has no window. The home space is where rules put the application: the `space=` of the last matching rule that selects by `app` alone, so rules such as `yabai -m rule --add app="^Ghostty$" space=4` are all it needs. The application name is matched exactly, ignoring case, and the window picked is the one the application last focused, never a hidden tab, a sticky window, a minimized window or a native fullscreen window ([#17](https://github.com/Christian-SC26/yabai/pull/17) by @farhantamzid)

## [7.4.0] - 2026-11-29
### Added
- **Stack indicator**: with `yabai -m config stack_indicator on`, a stack of windows gets a thin vertical bar in the left padding, one segment per window in stack order. The focused window's segment is white and wider, the others grey, so a stack without focus is all grey. `stack_indicator_position top|middle|bottom` places it along the side of the stack (middle by default). It shows only for a stack at the left edge of the space with a `left_padding` of at least 8, and sits just above ordinary windows so their shadows do not dim it. It hides while another window is zoomed over the stack and while Mission Control is open ([#16](https://github.com/Christian-SC26/yabai/pull/16) by @jackielii)

### Fixed
- **Focus picked in Mission Control**: yabai ignores focus changes while Mission Control is open, so a window chosen there could stay unknown to yabai, and the stack order and focused window it keeps were stale. After Mission Control closes, yabai now checks which window has focus and catches up ([#16](https://github.com/Christian-SC26/yabai/pull/16) by @jackielii)

## [7.3.7] - 2026-11-28
### Fixed
- **Windows hidden without quitting left a gap in the layout**: Electron apps such as Slack and Signal can hide their window (`orderOut:`) instead of closing it when you close the window without quitting. When the app does not emit `kAXUIElementDestroyedNotification`, yabai missed the transition and kept the window in the tiling tree even though `is-visible` became `false`, and space validation skipped it because `window_space` falls back to the display's active space. yabai now untiles ordered-out windows on the WindowServer visibility-off notification (`816`) when the space is visible, catches them during space validation, and re-tiles them on the visibility-on notification (`815`) when shown again ([#15](https://github.com/Christian-SC26/yabai/issues/15))

## [7.3.6] - 2026-11-24
### Fixed
- **Space switch undone right after leaving Mission Control**: after Mission Control was cancelled (escape, hotkey or gesture without a click), yabai went back to the space it was opened from when the space changed within 400 ms, and put the previous application and window back for 600 ms, to counter macOS 27.2 showing another space by itself ([#7](https://github.com/Christian-SC26/yabai/issues/7)). A `space --focus`, `space --switch` or `display --space` sent in that time, such as a hotkey pressed right after closing Mission Control with `ctrl + up`, switched the space and was then sent back. yabai now leaves the switch alone and hands focus to the new space when a user space-switch command made it after Mission Control closed ([#14](https://github.com/Christian-SC26/yabai/pull/14) by @pomortl)

## [7.3.5] - 2026-11-20
### Fixed
- **Silent shadow failures**: `window --toggle shadow` and `config window_shadow` exited 0 and printed nothing when the scripting addition was not loaded in the Dock, so the shadow stayed as it was with no hint why. This happens after `--load-sa` updates an outdated payload: it installs the new files and restarts the Dock, and the payload is only injected by the next `--load-sa`, usually from the `dock_did_restart` signal. Both commands now fail with the same scripting addition error as `--sub-layer` and `--opacity`. `window_shadow` still keeps the chosen mode and applies it once the scripting addition is loaded (found while checking [#12](https://github.com/Christian-SC26/yabai/issues/12))
- **Focus fight after leaving Mission Control**: after a Mission Control exit that counts as a cancellation, yabai could restore the top window of the previous space while also forcing the previous application back in front of a space where it had no window. Each round reordered windows across spaces, and a child window such as Rex's empty system dialog could be left over another application's native fullscreen animation. yabai now picks only eligible windows as the top window of a space, never a child or system window above its parent, and lets the front switch through when the activating application owns that window

### Added
- **Debug reports for lost windows**: with `debug_output on`, yabai logs every window an application lists but yabai does not track, checked on startup, space change, front switch and window destroy, and every window drawn on screen while none of its spaces is visible, checked on every space change. Each window is logged once, so the log marks when the problem starts

## [7.3.4] - 2026-11-16
### Fixed
- **Moving windows to hidden spaces on macOS 27**: `window --space` exited 0 but left the window where it was when the target space was not visible, and moving it back to the visible space failed the same way. yabai used the bridged WindowServer operation whenever macOS offered it, and on macOS 27.2 that operation does nothing for hidden spaces. With the scripting addition loaded, yabai now asks the Dock to move the window first, on macOS 15 and later and on recent 12 to 14 point releases, and falls back to the previous ways when the scripting addition is not loaded, so nothing changes with SIP enabled ([#10](https://github.com/Christian-SC26/yabai/issues/10), [#11](https://github.com/Christian-SC26/yabai/pull/11) by @aiguofer)
- **Short messages to the Dock**: the scripting addition read the fields of its fixed-size messages (spaces, window moves, opacity, layer, sticky, shadow, focus, scale, order and moving to a space) without checking how many bytes arrived. A short message made it act on bytes left over from an earlier one. Such messages are now dropped. The scripting addition is now 2.1.39, so run `sudo yabai --load-sa` once after upgrading
- **Installing the service without `~/Library/LaunchAgents`**: `--install-service` and `--start-service` created only the last directory of the plist path, and failed when a parent directory was missing. They now create every missing directory

## [7.3.3] - 2026-11-11
### Fixed
- **Switching to an application running under a debugger**: An application launched from Xcode could not be reached with `cmd + tab` or the Dock while its windows were on another space. yabai ignores such processes so that one stopped at a breakpoint cannot block it, and their activations were dropped too. yabai now follows them to their space through WindowServer, still without sending them any accessibility request
- **Stacks past 32 windows**: yabai keeps the windows of a stack in one layout node with room for 32 of them. `window --stack` and dropping a window onto a stack with the mouse refused a window past that limit, but two other ways into a stack never checked it:
  - a window that appeared on a space with `layout stack` (opened, deminimized, moved there from another space or unfloated). Such a space is a single node, so the limit is 32 windows per space
  - a window opened after `window --insert stack` on a BSP space, when the stack it was meant for was already full

  The 33rd window was written past the end of the node's window list, over the window order, the window count, the split ratio and the insert feedback state of that node. The layout went wrong from then on, and yabai could crash. Now a window past the limit of a stack layout stays out of the layout where it is, like a window on a space with `layout float`, and a window meant for a full stack on a BSP space gets a tile of its own next to the stack. Found by the new benchmarks in `bench/`, which crashed on a stack of 64 windows
- **Full stacks with `window --stack` and mouse drops**: Both refused a window one place early, at 31 windows. And when the stack really was full, `window --stack` had already taken the window out of its tile, so it was left out of the layout. A stack now takes up to 32 windows, and a full one leaves the window where it was. A window yabai could not tile is no longer counted as managed either
- **Insert feedback in stacks**: The insert feedback of a stack was tied to the window that was in front when it was shown. Focusing, swapping or stacking another window in front, or removing the front one, left it ordered against the wrong window or pointing at a node that no longer existed, which could crash yabai. Ending a drag on an error path also left the drag feedback on screen. The feedback now follows the front window of its stack and is always cleaned up
- **Rule order after removing a rule**: `rule --remove` and expired one-shot rules moved the last rule into the gap. Rules are applied in the order they were added, so this could change which rule won. Removing a rule now keeps the order of the others
- **Clients that stop talking to the daemon**: A `yabai -m` client that connected and then stopped sending or reading held up all window management until it went away. Messages with a zero, negative or huge length were trusted too. The daemon now gives a client one second and refuses lengths outside 2 bytes to 1 MB
- **Bursts of events**: Under a long burst of events the event queue could wrap around and overwrite events that had not been handled yet. It now waits for room, and the mouse and event loop threads drop the event instead, since they cannot wait without deadlocking
- **Layout of a display that comes back**: When a display came back, the fresh empty view macOS triggered for one of its new spaces could take the place of the view that held the layout. The view with the layout now wins
- **Long window lists sent to the Dock**: Lists of window ids for animations, ordering and moving windows between spaces were packed into one fixed 4 KB message and ran past it with about a thousand windows. They are now sent in several messages, and the Dock reads a list only as far as the bytes it received. The scripting addition is now 2.1.38, so run `sudo yabai --load-sa` once after upgrading
- **Previous and next space**: `space --focus prev` and `next` now read space ids the same way as the rest of the macOS 27 code. An unknown space gives an error instead of jumping to the last space, and `space --move` to a missing space reports it
- **Layout and session files with wrong value types**: A string where a number was expected, or the other way round, raised an Objective-C exception and stopped the daemon. Such values are now skipped, and a tree that cannot be rebuilt puts its windows back the usual way
- **Smaller crash fixes and leaks**: yabai now handles a display without a uuid, short WindowServer notifications, a full signal buffer, two mouse buttons pressed while a click is held, more than 512 animated windows reported to JankyBorders, deep layout trees and stacks with many windows without crashing. Leaks of accessibility elements and of rule scratchpad names are fixed

## [7.3.2] - 2026-11-05
### Fixed
- **Switching to an application with native tabs**: With `window_native_tabs on`, activating an application from the Dock or with a hotkey could take several tries to reach its space. A hidden tab keeps reporting the space it was last shown on after its group moves to another space, so yabai thought the application already had a window on screen and stayed put. Hidden tabs no longer count when yabai decides where an application is

## [7.3.1] - 2026-11-04
### Fixed
- **Native Tab Opacity ([#9](https://github.com/Christian-SC26/yabai/issues/9))**:
  - With `window_opacity on`, a tab opened with `cmd + t` kept `normal_window_opacity` although it had focus. It now gets `active_window_opacity` right away
  - Switching tabs no longer flashes the selected tab at `normal_window_opacity` for a moment. The tab being hidden was dimmed while still on screen and came back that way when it was selected again
  - After `window_opacity off`, the other tabs of a group stayed dimmed and showed up that way when selected. A tab now gets the opacity it should have when it is shown

## [7.3.0] - 2026-11-03
### Added
- **Native macOS Tabs in a Single Tile (`window_native_tabs`)**:
  - With `yabai -m config window_native_tabs on`, the tabs of an application such as Terminal, Finder or Ghostty share one tile, so opening, switching and closing tabs no longer changes the layout. The setting is off by default
  - Only the selected tab sits in the layout. yabai follows tab switches through WindowServer events (`1325`, `1326`, `815`) and `AXFocusedTabChanged` instead of guessing from window frames, so holding `cmd + t`, `Merge All Windows` and dragging a tab between windows keep the layout intact
  - A tab dragged out of the tab bar becomes its own tile, and the tabs that exist when the setting is enabled are picked up right away
  - `--warp`, `--swap`, `--stack` and `zoom-fullscreen` act on the group, and a floating group stays floating when tabs are switched, opened or closed
  - Based on the work of @jpatrolla in asmvik/yabai#68 ([#9](https://github.com/Christian-SC26/yabai/issues/9))

### Fixed
- **Keyboard Focus After Leaving Mission Control**:
  - Leaving Mission Control any other way than with escape, such as with a gesture, left the application in front without a key window, so the keyboard reached nothing until the next click. The restored window is now made the key window

## [7.2.1] - 2026-11-02
### Fixed
- **Tiled Window Staying Resized After a Mouse Resize**:
  - Releasing a mouse resize skipped the BSP adjustment when the cursor stopped before the button came up. A window resized from an edge with no split stayed outside its tile, and with `mouse_bsp_live_resize off` the split was not updated. Both now apply on release, and a stationary click still changes nothing
  - With `mouse_bsp_live_resize on`, a drag that had already moved a split could stretch the window along the axis with no split, and it stayed that way after release. Those steps are now ignored

## [7.2.0] - 2026-10-30
### Added
- **Swipe Down in Mission Control Selects the Window Under the Cursor (macOS 27)**:
  - Leaving Mission Control with a swipe down now switches to the window under the cursor, on the current space or another one, the same way a click does. Escape, or a swipe with the cursor over empty space, still returns to the window Mission Control was opened from
  - yabai finds the window through the accessibility elements that WindowManager exposes for each Mission Control thumbnail. A window on another space is only selected if you moved the cursor, so a space macOS showed by itself is never selected by accident

### Fixed
- **Mission Control Jumping to Another Space When Opened (macOS 27.2)**:
  - When Mission Control opens, macOS 27.2 activates an app on another space by itself and Mission Control shows that space ([#7](https://github.com/Christian-SC26/yabai/issues/7)). yabai now puts the app you opened Mission Control from back in front right away, so Mission Control stays on your space and cancelling no longer flashes the other one
- **Mission Control Noticed Late After a Swipe**:
  - yabai checks for Mission Control right after a vertical swipe, instead of waiting for the next window or app event

## [7.1.40] - 2026-10-30
### Fixed
- **App Hotkeys Ignored After Cancelling Mission Control**:
  - On macOS 27 the Dock does not always report that Mission Control closed (e.g. cancelled with escape). yabai kept treating app activations as happening inside Mission Control, so app hotkeys only moved menu bar focus for up to ~10 seconds, and the first one was overridden by the late return to the original space. yabai now notices the exit within ~0.3s and returns right away
- **Clicking a Window in Mission Control**:
  - Clicking a window on the current space no longer restores focus to the previously focused window
  - After clicking a window on another space, cancelling the next Mission Control no longer bounces between two spaces

### Known issues
- **macOS 27.2 activates an app on another space when Mission Control opens**:
  - Opening Mission Control activates an app from another space (on our machine, the one on the last space) and switches the preview to its space. This also happens with yabai stopped. yabai returns to the original space when Mission Control is cancelled, so the other space shows briefly. Details and how to report it to Apple: [#7](https://github.com/Christian-SC26/yabai/issues/7)

## [7.1.39] - 2026-10-29
### Added
- **`space --move`, `--swap` and `--display` on macOS 27.2**:
  - macOS 27.2 removed the Dock function that the scripting addition called to move a space. The scripting addition (2.1.37) now moves spaces through the WindowServer with `SLSMoveManagedSpaceToDisplayIndex`, the call the Dock itself uses when it adds a space. The Dock keeps its own space list in sync, so Mission Control shows the new order. Tested on one and two displays, including moving the active space
- **Release check for the scripting-addition version**:
  - `scripts/check-osax-version.sh` fails when `src/osax` changed since the last tag but `OSAX_VERSION` did not. It runs first in `scripts/release.sh` and in CI for changes to `src/osax`

## [7.1.38] - 2026-10-29
### Fixed
- **Scripting Addition Not Updating (macOS 27.2 payload never installed)**:
  - Bumped the scripting-addition version to 2.1.36. The payload changed in 7.1.29 and 7.1.31 without a version bump, so `sudo yabai --load-sa` kept the payload from 7.1.27 installed. On macOS 27.2 that payload matched `moveSpace` and the desktop picture manager with macOS 27.0/27.1 patterns, although those Dock functions no longer exist in 27.2
- **`space --move` Reporting Success on macOS 27.2**:
  - yabai now checks the capabilities reported by the scripting addition before moving a space, and returns an error when the Dock functions it needs are missing, instead of exiting with status 0 and doing nothing
- **Possible Hang in `window --toggle native-fullscreen`**:
  - The wait for the window's space to become active is now limited to 3 seconds instead of looping indefinitely on the event loop thread

## [7.1.37] - 2026-10-29
### Fixed
- **Multi-Space Jumps Without the Scripting Addition (SIP enabled) on macOS 27**:
  - Jumping across several spaces with `yabai -m space --focus` (e.g. 4 -> 1) could stop one space short, because the 25ms pause between synthesized swipes let the Dock drop a step. Steps are now posted back to back, and the ended phase uses the same 9999 velocity as InstantSpaceSwitcher ([asmvik#2822](https://github.com/asmvik/yabai/issues/2822))

## [7.1.36] - 2026-10-29
### Fixed
- **App Activation Not Switching to the App's Space**:
  - After `yabai -m space --focus` (scripting addition), the previous front process stayed active although none of its windows were visible, so re-activating it (e.g. via an app hotkey) produced no front-switched event and no space switch. `SPACE_CHANGED` now hands focus to the top window of the new space, or to Finder when the space is empty
- **Bouncing Away From Empty Spaces**:
  - Focusing an empty space made the system activate the next application in its activation order, and `skip_window_focus_animation` followed it to that application's space. The automatic space switch is now suppressed for 400ms after focusing an empty space

## [7.1.35] - 2026-10-29
### Added
- **Non-Natural Scrolling Space Switching (`space_gesture_natural_scrolling`)**:
  - Automatically detect macOS natural scrolling system preference (`com.apple.swipescrolldirection`) when synthesizing Dock space gestures, inverting gesture swipe velocity when natural scrolling is disabled ([#6](https://github.com/Christian-SC26/yabai/issues/6))
  - Added `yabai -m config space_gesture_natural_scrolling auto|on|off` to allow manual override

## [7.1.34] - 2026-10-26
### Fixed
- **Multi-Monitor Window Drag & Drop Retiling and Gaps**:
  - Skip retiling windows under the cursor mid-drag when crossing display boundaries (`g_mouse_state.window`), preserving drop feedback and waiting for mouse release (`MOUSE_UP`) ([asmvik#2843](https://github.com/asmvik/yabai/issues/2843))
  - Immediately flush the vacated visible view on the source display (`window_node_flush`) to prevent lingering empty gaps
- **Focus-Follows-Mouse Menu Lockup Prevention**:
  - Track open menus per application process (`open_menus` on `struct application`) instead of a single global counter, preventing permanent autofocus lockouts when apps crash or close menus without posting notifications ([asmvik#2834](https://github.com/asmvik/yabai/issues/2834))
  - Clear application menu counts on `APPLICATION_TERMINATED`
  - Added `event_loop_reset_open_menus()` to allow immediate recovery whenever `yabai -m config focus_follows_mouse` is set
- **Tracking Windows Restored on Inactive Spaces at Launch**:
  - Call `window_manager_add_existing_application_windows` on application launch to discover windows restored on inactive spaces via remote token fallback, resolving untracked windows after background updates ([asmvik#2833](https://github.com/asmvik/yabai/issues/2833))
- **Accurate Drop Feedback for Stack Layouts**:
  - Map insert feedback direction to `STACK` when dragging onto a space with stack layout, accurately highlighting the entire stack instead of showing a misleading split preview ([asmvik#2840](https://github.com/asmvik/yabai/issues/2840))
- **Scripting Addition Build Dependency in Makefile**:
  - Add `arm64_payload.m`, `x64_payload.m`, and `common.h` to `OSAX_SRC` make prerequisites to prevent stale payload caching and version-mismatch Dock restart loops ([asmvik#2846](https://github.com/asmvik/yabai/issues/2846))

## [7.1.33] - 2026-10-26
### Fixed
- **BSP Split Live Mouse Resizing Performance & Smoothness**:
  - Respect `animate = false` during live interactive BSP split resizing (`MOUSE_DRAGGED`), avoiding redundant `CVDisplayLink` animation cycles, thread creation, window proxies, and screenshot captures ([#5](https://github.com/Christian-SC26/yabai/issues/5))
  - Added `view_flush_direct` and `window_node_flush_direct` to immediately position resized windows via Accessibility APIs
  - Optimize layout updates to skip redundant Accessibility IPC calls for windows whose geometry did not change
  - Added drag and mouse move event coalescing in `event_loop_run` to prevent event queue buildup from high-polling-rate mice and Apple trackpads
  - Set 30 FPS (`33 ms`) update rate for multi-window live BSP resizing to reduce IPC overhead on running applications, while preserving 60 FPS (`16 ms`) for floating and lone tiled windows

### Added
- **Configurable Live vs Classic BSP Resizing (`mouse_bsp_live_resize`)**:
  - Added `yabai -m config mouse_bsp_live_resize <on|off>` (alias `mouse_live_resize`)
  - `on` (default): Real-time live split adjustment with neighboring windows updating as you drag
  - `off`: Classic yabai behavior, resizing only the grabbed window live and snapping neighboring windows to the BSP grid upon mouse release (`MOUSE_UP`)

## [7.1.32] - 2026-10-25
### Fixed
- **Mission Control Window Focus & Menu Bar Synchronization**:
  - Prevent spurious window focus shifts and menu bar desynchronization caused by hovering thumbnails in Mission Control
  - Intercept and suppress synthetic window activations during and immediately after Mission Control cancellation gestures
  - Force macOS front application and menu bar owner back to the previously active window upon Mission Control exit
  - Ensure thread-safe Mission Control detection across event tap and event loop threads
- **Configuration & Space Switching Defaults**:
  - Restore default `skip_window_focus_animation` to `off` (`false`) to prevent unwanted space jumps when activating applications with off-space windows ([#4](https://github.com/Christian-SC26/yabai/issues/4))
  - Preserve original upstream documentation behavior for scripting addition setups and document opening workflows

## [7.1.31] - 2026-10-25
### Fixed
- **Scripting Addition (SIP OFF) macOS 27 Handshake & Validation Compatibility**:
  - Dynamically adapt expected capability mask based on the running macOS version (`OSAX_ATTRIB_REDUCED` = `0x4D` on macOS 27.2+, `OSAX_ATTRIB_ALL` = `0x7F` on macOS <= 27.1), resolving `--load-sa` validation failure (`payload (0x4D) doesn't support this macOS version!`) on macOS 27.2+ ([#3](https://github.com/Christian-SC26/yabai/issues/3))
  - Restored verified hook patterns and offsets (`dppm`, `move_space`, `set_front_window`) for macOS 27.0 and 27.1 in `arm64_payload.m` while keeping them safely guarded on macOS 27.2+
- **Focus & Menu Bar Owner Synchronization**:
  - Synchronize menu bar application owner with the focused window across spaces to prevent menu bar title and status desynchronization
  - Eliminate focus theft during rapid application switching and trackpad gestures
- **Space Switching & Gesture Rate Limiting**:
  - Ensure instant 1st-press responsiveness for space switching hotkeys
  - Guard against runaway space switching loops and ping-pong oscillation during rapid multi-touch gestures
  - Restore correct focus when dismissing Mission Control

## [7.1.30] - 2026-09-29
### Fixed
- **Mouse Handler Teardown Race & Crash Guard**:
  - Explicitly retain the mouse handler thread's `CFRunLoopRef` on creation and release it only after `pthread_join()` in `mouse_handler_end()` ([#2](https://github.com/Christian-SC26/yabai/pull/2))
  - Resolves a use-after-free crash (`EXC_BREAKPOINT / SIGTRAP` in `__CFCheckCFInfoPACSignature` / `CFRunLoopRemoveSource`) during rapid reconfiguration of `focus_follows_mouse` or mouse rules on modern macOS / Apple Silicon

## [7.1.29] - 2026-09-26
### Changed
- **Scripting Addition (SIP OFF) macOS 27 Enhancements**:
  - Added support for `arm64e.x1` slice on modern Apple Silicon chips (M4 and newer) by wildcarding function prologues (`?? ?? ?? ??`) to match both `pacibsp` and `pacibsppc` instructions during `Dock.app` opcode scanning [#2832](https://github.com/asmvik/yabai/issues/2832)
  - Corrected `currentSpaceForDisplay:` invocation in OSAX payload to pass `CGDirectDisplayID` resolved via `-[Spaces displayForSPID:]`, matching the macOS 27.2 `@20@0:8I16` signature
  - Added NULL/nil guards across `do_space_move`, `do_space_destroy`, `do_space_create`, and `do_space_focus` to prevent `Dock.app` crashes when handling unknown or disappearing spaces
  - Calibrated pattern scan offsets for `add_space`, `remove_space`, and space transition animation duration on macOS 27.2

## [7.1.28] - 2026-09-26
### Changed
- **Clean Instant Space Switching with SIP Enabled on macOS 27 (Golden Gate)**:
  - Instant space switching (`yabai -m space --focus <index|recent|prev|next>`) works fully out-of-the-box with System Integrity Protection (SIP) enabled, with no animation delay and without requiring SIP disabling or scripting addition injection.
  - Implemented reverse-engineered IOHIDSystemQueue fluid touch gesture serialization (field 4205 payload) with calibrated polarity and multi-step phase timing (1ms phase, 25ms step intervals), ensuring seamless multi-space transitions (e.g., 1 -> 3, 4 -> 1).
  - Fixed ghost window duplication and menu bar stacking artifacts by synchronizing transitions through Dock's native space pipeline rather than isolated display space switching.
  - Automatically enables required horizontal trackpad gesture preference if missing, ensuring smooth gesture dispatch by `Dock.app`.
  - Seamlessly falls back to scripting addition payload when running with SIP disabled.

## [7.1.27] - 2026-09-22
### Changed
- Full support for macOS 27 beta 2 (macOS 27.2, build 26B5091g) Dock.app opcode offsets, pattern signatures, and updated `Dock.Spaces` selectors (`currentSpaceForDisplay:`)
- Fix Dock crash (SIGABRT unrecognized selector) when switching spaces on macOS 27 beta 2
- Add resilient fallback for display space lookup via `_displayUUID` and `currentSpace`

### Added
- Save and restore multi-space workspace sessions via `yabai -m space --save-session [<name|path>]`, `--load-session [<name|path>]`, and `--dump-session`, as well as individual space layout templates via `--save-layout`, `--load-layout`, and `--dump-layout` [#902](https://github.com/asmvik/yabai/issues/902)
- Smooth live 60 FPS mouse resizing with real-time BSP grid border dragging across sibling nodes [#2712](https://github.com/asmvik/yabai/issues/2712) [#2714](https://github.com/asmvik/yabai/issues/2714)
- Rule option `ffm=off` / `focus_follows_mouse=off` to exclude specific applications or windows from focus-follows-mouse [#2750](https://github.com/asmvik/yabai/issues/2750)
- Full support for macOS 27 Golden Gate space switching and scripting addition injection into Dock.app [#2846](https://github.com/asmvik/yabai/issues/2846) [#2844](https://github.com/asmvik/yabai/issues/2844) [#2841](https://github.com/asmvik/yabai/issues/2841) [#2840](https://github.com/asmvik/yabai/issues/2840) [#2837](https://github.com/asmvik/yabai/issues/2837) [#2824](https://github.com/asmvik/yabai/issues/2824)
- Automatic detection and cleanup of legacy `com.koekeishiya.yabai` launchd service on service install/start/restart/stop [#2808](https://github.com/asmvik/yabai/issues/2808)

### Changed
- Prevent space jump gestures when focusing sticky / Picture-in-Picture windows with `skip_window_focus_animation` enabled [#2825](https://github.com/asmvik/yabai/issues/2825)
- Fix frame recalculation and animation when dragging the only window on a space into another space with `mouse_drop_action warp` [#2817](https://github.com/asmvik/yabai/issues/2817)
- Run the mouse event tap on its own thread with a dedicated CFRunLoop so clicks are no longer held or dropped while the main thread is blocked in an Accessibility request [#2829](https://github.com/asmvik/yabai/issues/2829)
- Prevent launchd restart loop when another yabai instance is already running by detecting lock owner PID via `fcntl(F_GETLK)` and exiting cleanly with code 0 [#2808](https://github.com/asmvik/yabai/issues/2808)
- Flush root view and validate space on window close to eliminate empty BSP gaps and clean up zombie windows [#2828](https://github.com/asmvik/yabai/issues/2828)
- Fix windowed-fullscreen mode to respect `external_bar` top and bottom padding [#2776](https://github.com/asmvik/yabai/issues/2776)
- Fix scratchpad `--toggle` jumping back to previous space by waiting for asynchronous space assignment before focusing with raise [#2807](https://github.com/asmvik/yabai/issues/2807)
- Fix BSP retiling and geometry recalculation when exiting fullscreen or zoom-fullscreen [#2758](https://github.com/asmvik/yabai/issues/2758) [#2576](https://github.com/asmvik/yabai/issues/2576) [#2653](https://github.com/asmvik/yabai/issues/2653) [#2716](https://github.com/asmvik/yabai/issues/2716)
- Fixed scripting-addition *add_space* pattern for macOS 26.6 Apple Silicon arm64 [#2799](https://github.com/asmvik/yabai/issues/2799)
- Fixed minor memory leak on space destruction, and added a few missing null checks to SkyLight API calls [#2791](https://github.com/asmvik/yabai/issues/2791)

## [7.1.25] - 2026-05-08
### Changed
- Functionality for moving windows between spaces works with SIP enabled again [#2788](https://github.com/asmvik/yabai/issues/2788)

## [7.1.24] - 2026-04-24
### Changed
- Properly reset *focus follows mouse* window id upon window close [#2217](https://github.com/asmvik/yabai/issues/2217)
- Fix scripting addition for macOS 26.4 Intel x64 [#2708](https://github.com/asmvik/yabai/issues/2708)

## [7.1.23] - 2026-04-20
### Changed
- Further improvements to implementation for removing native window focus space animation (`skip_window_focus_animation`), with SIP enabled [#2781](https://github.com/asmvik/yabai/issues/2781)
- Prevent *focus follows mouse* from triggering while inside a space switching gesture [#2781](https://github.com/asmvik/yabai/issues/2781)
- Attempt to resolve *focus follows mouse* incorrectly getting disabled by stale context menu events [#2217](https://github.com/asmvik/yabai/issues/2217)
- Stub out private API that has returned nonsense result for many modern macOS versions [#2147](https://github.com/asmvik/yabai/issues/2147)
- Fix scripting addition space animation disabling on macOS 15.7 Intel x64 [#2708](https://github.com/asmvik/yabai/issues/2708)

## [7.1.22] - 2026-04-19
### Changed
- Improved implementation to remove native window focus space animation, with SIP enabled. Gated behind config option (`skip_window_focus_animation`) [#2781](https://github.com/asmvik/yabai/issues/2781)

## [7.1.21] - 2026-04-19
### Changed
- Remove the space switch animation when using cmd+tab, and clicking on an item in the Dock, with SIP enabled [#2781](https://github.com/asmvik/yabai/issues/2781)

## [7.1.20] - 2026-04-19
### Changed
- Minor performance improvement of `space --focus` command with SIP enabled [#2780](https://github.com/asmvik/yabai/issues/2780)

## [7.1.19] - 2026-04-18
### Changed
- `space --focus` command now works with SIP enabled [#2780](https://github.com/asmvik/yabai/issues/2780)
- Lockfile descriptor should not be kept alive by the signal system [#2775](https://github.com/asmvik/yabai/issues/2775)

## [7.1.18] - 2026-03-29
### Changed
- Validate scripting-addition socket message length to prevent possbility of stack corruption [#2751](https://github.com/asmvik/yabai/issues/2751)
- Update scripting addition for 26.4 Apple Silicon [#2764](https://github.com/asmvik/yabai/issues/2764)

## [7.1.17] - 2026-02-21
### Changed
- Update scripting addition for macOS 26.2 and 26.3 Apple Silicon [#2693](https://github.com/asmvik/yabai/issues/2693)
- Fix window sub-level query for macOS 26 [#2726](https://github.com/asmvik/yabai/issues/2726)

## [7.1.16] - 2025-10-07
### Changed
- Preliminary support for macOS Tahoe (mostly for Apple Silicon) [#2634](https://github.com/asmvik/yabai/issues/2634) [#2680](https://github.com/asmvik/yabai/issues/2680)

## [7.1.15] - 2025-05-18
### Changed
- Fetching NSRunningApplication for some processes will fail randomly; delay and retry when this happens [#2595](https://github.com/asmvik/yabai/issues/2595)
- Fixed crash when sequence of window commands initiated while focused window is untracked [#2606](https://github.com/asmvik/yabai/issues/2606)
- Change when window_unobserve is called [#2605](https://github.com/asmvik/yabai/issues/2605)

## [7.1.14] - 2025-04-05
### Changed
- Update scripting addition for macOS 15.4 Intel x86-64 [#2589](https://github.com/asmvik/yabai/issues/2589)

## [7.1.13] - 2025-03-23
### Changed
- Implement different method of focusing displays without synthesizing mouse-events [#2452](https://github.com/asmvik/yabai/issues/2452) [#2289](https://github.com/asmvik/yabai/issues/2289)
- Display --focus command should return an error if the target display already has focus [#2574](https://github.com/asmvik/yabai/issues/2574)

## [7.1.12] - 2025-03-22
### Changed
- Ignore applications that are being debugged [#599](https://github.com/asmvik/yabai/issues/599)
- Fixed query output for `config auto_balance`; regression after [#190](https://github.com/asmvik/yabai/issues/190) in v7.1.6 [#2579](https://github.com/asmvik/yabai/issues/2579)
- Workaround to acquire AX-References for windows on inactive spaces should only run at startup [#2575](https://github.com/asmvik/yabai/issues/2575)

## [7.1.11] - 2025-03-09
### Changed
- Update scripting addition for macOS Sequoia 15.4 Beta 2 [#2558](https://github.com/asmvik/yabai/issues/2558)
- Implement cached values for window query system to fix responsiveness issues for slow/frozen applications [#2377](https://github.com/asmvik/yabai/issues/2377)
- Properly escape control characters U+0000 - U+001f in queries [#2517](https://github.com/asmvik/yabai/issues/2517)

## [7.1.10] - 2025-02-14
### Changed
- Adjust to macOS API change in Sequoia 15.3 altering the behaviour of SPACE_CREATED and SPACE_DESTROYED event notifications [#2548](https://github.com/asmvik/yabai/issues/2548)
- Resolved weird issues after making assumptions in changes made for v7.1.7 [#2551](https://github.com/asmvik/yabai/issues/2551)

## [7.1.9] - 2025-02-12
### Changed
- Resolved issue with window query partially including non-windows, causing malformed json output (comma separators) [#2533](https://github.com/asmvik/yabai/issues/2533)

## [7.1.8] - 2025-02-09
### Changed
- Resolved window query flag serialization issue introduced in v7.1.7.... [#2532](https://github.com/asmvik/yabai/issues/2532)

## [7.1.7] - 2025-02-09
### Changed
- Implemented workaround to acquire AX-References for windows on inactive spaces [#2320](https://github.com/asmvik/yabai/issues/2320) [#2480](https://github.com/asmvik/yabai/issues/2480)

### Removed
- The window query property `has-ax-reference` has been removed because of the implemented workaround for AX-References rendering the information useless/unnecessary [#2320](https://github.com/asmvik/yabai/issues/2320) [#2480](https://github.com/asmvik/yabai/issues/2480)

## [7.1.6] - 2025-01-22
### Added
- New config option `window_insertion_point` to specify where new windows are inserted [#2510](https://github.com/asmvik/yabai/issues/2510)

### Changed
- Update scripting addition for macOS Sonoma 14.7.2 and Sequoia 15.3 [#2497](https://github.com/asmvik/yabai/issues/2497)
- Fix issue with patching macOS space switching animation on macOS 14.7 Intel x86-64 [#2440](https://github.com/asmvik/yabai/issues/2440)
- Config *global setting* `split_type` is now categorized as a *space setting* instead [#2479](https://github.com/asmvik/yabai/issues/2479)
- Additional options `x-axis` and `y-axis` can now be used with `config auto_balance` command [#190](https://github.com/asmvik/yabai/issues/190)
- Minor adjustment to screen-padding and window-gap [#2502](https://github.com/asmvik/yabai/issues/2502)
- Fix issue that could cause a crash when a newly launched application terminates rapidly during/after launch [#2522](https://github.com/asmvik/yabai/issues/2522)

## [7.1.5] - 2024-11-01
### Changed
- Update scripting addition for macOS Sequoia 15.1 [#2441](https://github.com/asmvik/yabai/issues/2441)

## [7.1.4] - 2024-09-26
### Changed
- Implement fallback method for macOS Sequoia to detect when a window is destroyed, because of weird system problems when other third-party software is in use [#2431](https://github.com/asmvik/yabai/issues/2431)

## [7.1.3] - 2024-09-17
### Changed
- Fix issue causing sticky scratchpad windows to not work as expected [#2394](https://github.com/asmvik/yabai/issues/2394)
- Fix window query scratchpad property flag [#2391](https://github.com/asmvik/yabai/issues/2391)
- When a new window is added to a stack it is placed after the currently focused window (instead of the end) [#2387](https://github.com/asmvik/yabai/issues/2387)
- Moving windows to other spaces requires SIP to be partially disabled for macOS Monterey 12.7.x [#2408](https://github.com/asmvik/yabai/issues/2408)

## [7.1.2] - 2024-08-10
### Changed
- Allow *window_animation_duration* to be set to `0.0` without requesting *Screen Capture* permissions [#2378](https://github.com/asmvik/yabai/issues/2378)
- Add new *window --toggle* option `windowed-fullscreen` to fullscreen a window, ignoring all configured padding for both managed and unmanaged windows [#2221](https://github.com/asmvik/yabai/issues/2221)
- Moving windows to other spaces requires SIP to be disabled on macOS Sequoia [#2324](https://github.com/asmvik/yabai/issues/2324) [#2331](https://github.com/asmvik/yabai/issues/2331)
- Updated scripting-addition mach loader/injection and payload to work for macOS Sequoia Beta 1, 2, 3, 4, and 5 [#2324](https://github.com/asmvik/yabai/issues/2324) [#2331](https://github.com/asmvik/yabai/issues/2331)
- Extend *stack window selector* to allow numeric indices: `yabai -m window --focus stack.3` [#2342](https://github.com/asmvik/yabai/issues/2342)

## [7.1.1] - 2024-05-18
### Changed
- Assigning a window to scratchpad using rules would incorrectly hide that window immediately [#2203](https://github.com/asmvik/yabai/issues/2203)
- Moving windows to other spaces should once again work on macOS Sonoma 14.5 (and newer) [#2240](https://github.com/asmvik/yabai/issues/2240)
- Update scripting addition for macOS Sonoma 14.5 Intel (Apple Silicon is already supported in v7.1.0) [#2277](https://github.com/asmvik/yabai/issues/2277)

## [7.1.0] - 2024-04-04
### Added
- Added window commands `--raise ['<WINDOW_SEL>']` and `--lower ['<WINDOW_SEL>']` [#2198](https://github.com/asmvik/yabai/issues/2198)
- Added window commands `--scratchpad ['<LABEL>|recover']` and `--toggle <LABEL>` [#2203](https://github.com/asmvik/yabai/issues/2203)
- Added rule property `scratchpad='<LABEL>'` to automatically assign a window to a scratchpad [#2203](https://github.com/asmvik/yabai/issues/2203)
- Added window and rule query property `scratchpad` [#2203](https://github.com/asmvik/yabai/issues/2203)

### Changed
- Config *global setting* `auto_balance` is now categorized as a *space setting* instead [#2200](https://github.com/asmvik/yabai/issues/2200)
- Rule property space should have higher precedence than display [#2206](https://github.com/asmvik/yabai/issues/2206)
- Properly escape app and title, role and subrole, regex when listing rules [#2205](https://github.com/asmvik/yabai/issues/2205)
- Properly escape app and title regex when listing signals [#2207](https://github.com/asmvik/yabai/issues/2207)
- Fixed issue that could cause a crash when trying to detect windows opened before yabai launch [#2208](https://github.com/asmvik/yabai/issues/2208)
- Fixed issue that could cause a crash when terminating an application in rare cases where there is a large backlog of events [#2210](https://github.com/asmvik/yabai/issues/2210)

## [7.0.4] - 2024-03-30
### Changed
- Consecutive window resize operations would not work correctly because it used a cached value for the window frame [#2182](https://github.com/asmvik/yabai/issues/2182)
- Fix weird delay caused by interaction between macOS System APIs on Sonoma when using `--insert` in combination with other commands in rapid succession [#2188](https://github.com/asmvik/yabai/issues/2188)
- Change how background processes are detected and handled [#2190](https://github.com/asmvik/yabai/issues/2190) [#2168](https://github.com/asmvik/yabai/issues/2168) [#2194](https://github.com/asmvik/yabai/issues/2194)

## [7.0.3] - 2024-03-22
### Changed
- Whitelist zathura process for management because it incorrectly identifies as a background-only process [#2168](https://github.com/asmvik/yabai/issues/2168)
- Config should be executed if the exec-bit is set, but interpreted if it is not [#2169](https://github.com/asmvik/yabai/issues/2169)
- Window query property is-sticky would sometimes show the wrong value [#2175](https://github.com/asmvik/yabai/issues/2175)
- Query commands now take an optional list of properties to select which fields should be included in the output [#2180](https://github.com/asmvik/yabai/issues/2180)

## [7.0.2] - 2024-03-13
### Changed
- Decouple/normalize timer used for mouse_action resize throttling because event timestep varies between macOS versions [#2160](https://github.com/asmvik/yabai/issues/2160)

## [7.0.1] - 2024-03-13
### Changed
- Fix mouse_action resize throttling issue caused by friggin Apple event timestep garbage [#2160](https://github.com/asmvik/yabai/issues/2160)

## [7.0.0] - 2024-03-13
### Added
- Make space visible on display without stealing focus (the space must belong to the display) [#2113](https://github.com/asmvik/yabai/issues/2113)
- Restore application_activated and application_deactivated signals [#2122](https://github.com/asmvik/yabai/issues/2122)
- Restore system_woke signal [#2124](https://github.com/asmvik/yabai/issues/2124)
- Added new window rules command `--apply` to apply the effects of (specific or all existing rules), or an ad-hoc rule that should only apply once, to all known windows [#2123](https://github.com/asmvik/yabai/issues/2123)
- Added new argument `--one-shot` to window rules command `--add` to specify that this rule only runs once [#2123](https://github.com/asmvik/yabai/issues/2123)
- Window rules marked as `--one-shot` will be ignored completely by the `--apply` command [#2123](https://github.com/asmvik/yabai/issues/2123)
- Window queries include a new property `has-ax-reference` [#2126](https://github.com/asmvik/yabai/issues/2126)
- Window command `--sub-layer` and rule property `sub-layer` has been added to replace `--layer` and `layer` respectively [#2128](https://github.com/asmvik/yabai/issues/2128)
- Added new command `config window_animation_easing ..` to select easing function [#2131](https://github.com/asmvik/yabai/issues/2131)
- Added new command `space --equalize .. ` to reset split ratios of all nodes within a space to default value [#2133](https://github.com/asmvik/yabai/issues/2133)
- Added new command `space --switch ..` to focus a space (substitute with current focus) regardless of its display [#549](https://github.com/asmvik/yabai/issues/549)
- Added new command `config display_arrangement_order ..` to change how yabai interprets arrangement indices used to select displays [#550](https://github.com/asmvik/yabai/issues/550)
- Added new command `display --label ..` and display query property `label` (works like space labels) [#1616](https://github.com/asmvik/yabai/issues/1616)
- Added display query property `has-focus` [#1616](https://github.com/asmvik/yabai/issues/1616)

### Changed
- Preserve relative space ordering when moving spaces to other displays [#2114](https://github.com/asmvik/yabai/issues/2114)
- Make window animations compatible with window opacity fade effect [#2116](https://github.com/asmvik/yabai/issues/2116)
- Better filter for background processes [#2118](https://github.com/asmvik/yabai/issues/2118)
- Managed windows should snap back into place when moved incorrectly using the mouse [#1199](https://github.com/asmvik/yabai/issues/1199) [#2066](https://github.com/asmvik/yabai/issues/2066)
- Managed windows should correct their frame when modified by external means [#2117](https://github.com/asmvik/yabai/issues/2117)
- Window frame would sometimes not be set correctly when using window animations [#2120](https://github.com/asmvik/yabai/issues/2120)
- Allow resetting window opacity in window rules [#2127](https://github.com/asmvik/yabai/issues/2127)
- When adding new window rules, their effects will only apply to *windows that open after the rule has been added* [#2123](https://github.com/asmvik/yabai/issues/2123)
- Window queries will now list information about all windows even if yabai does not yet have an AX-reference. Windows that are missing an AX-reference cannot be acted upon until its space has become active [#2126](https://github.com/asmvik/yabai/issues/2126)
- Fixed window animation flickering [#2129](https://github.com/asmvik/yabai/issues/2129)
- Fixed weird issue with memory ownership when synthesizing events for autofocus [#2130](https://github.com/asmvik/yabai/issues/2130)
- Combine effects of all matching window rules before applying rule effects [#2123](https://github.com/asmvik/yabai/issues/2123)
- Window insert feedback visual should use same layer as parent window [#2132](https://github.com/asmvik/yabai/issues/2132)
- Updated scripting-addition mach loader/injection and payload to work for macOS Sonoma 14.4 [#2146](https://github.com/asmvik/yabai/issues/2146) [#2150](https://github.com/asmvik/yabai/issues/2150)
- Some space and display signals (where possible) now pass additional env.vars. containing the user-facing index that can be used with yabai commands [#2152](https://github.com/asmvik/yabai/issues/2152)
- Fixed some window commands that would incorrectly require a focused window to exist in order to operate on an arbitrary window through its id [#2153](https://github.com/asmvik/yabai/issues/2153)
- Window grid command will now apply the configured space window gap [#932](https://github.com/asmvik/yabai/issues/932)
- Config file no longer requires the exec-permission-bit to be set [#1993](https://github.com/asmvik/yabai/issues/1993)
- Allow `space --swap ..` command to swap spaces between displays. This works by swapping all windows (and interior state) rather than macOS spaces [#549](https://github.com/asmvik/yabai/issues/549)
- Focus-follows-mouse should now be a lot more responsive [#1958](https://github.com/asmvik/yabai/issues/1958)
- Fixed issue causing Dock to not hide if the cursor is moved before animation finishes [#1552](https://github.com/asmvik/yabai/issues/1552)
- Fixed issue causing Dock to not respect autohide-delay preference [#1951](https://github.com/asmvik/yabai/issues/1951)
- Fixed issue where using alt as mouse_modifier would trigger macOS functionality that hides all windows [#2154](https://github.com/asmvik/yabai/issues/2154) [#1809](https://github.com/asmvik/yabai/issues/1809)
- Fixed absurd issue where subscribing to mouse_events would cause delayed input in some cases when magic mouse is connected [#1877](https://github.com/asmvik/yabai/issues/1877)

### Removed
- When adding new window rules, their effects will only apply to *windows that open after the rule has been added*. To restore old behavior, run `yabai -m rule --apply` after adding all rules [#2123](https://github.com/asmvik/yabai/issues/2123)
- Window command `--layer` and rule property `layer` has been renamed to `--sub-layer` and `sub-layer` respectively [#2128](https://github.com/asmvik/yabai/issues/2128)

## [6.0.15] - 2024-02-22
### Changed
- Fix weird segfault with consumed mouse-event [#1801](https://github.com/asmvik/yabai/issues/1801)
- Implement visual feedback for mouse_drag actions, controlled by `insert_feedback_color` [#2109](https://github.com/asmvik/yabai/issues/2109)

## [6.0.14] - 2024-02-21
### Changed
- Mouse actions could stop working if the acting window was destroyed while a mouse action was in progress [#2038](https://github.com/asmvik/yabai/issues/2038)
- Replicate consumed mouse-click when no mouse-drag action is initiated [#1801](https://github.com/asmvik/yabai/issues/1801)

## [6.0.13] - 2024-02-19
### Changed
- Lock assigned handle while mouse_action resize is in progress [#2102](https://github.com/asmvik/yabai/issues/2102)
- Modify "no click-zone" when using focus_follows_mouse to activate an empty display [#1892](https://github.com/asmvik/yabai/issues/1892) [#863](https://github.com/asmvik/yabai/issues/863)

## [6.0.12] - 2024-02-12
### Added
- New config option `menubar_opacity` to make the menubar transparent (or even completely hidden, ignoring mouse-events) [#2091](https://github.com/asmvik/yabai/issues/2091)

### Changed
- Using `--toggle native-fullscreen` to exit native-fullscreen mode could sometimes leave the window unmanaged/untiled [#2090](https://github.com/asmvik/yabai/issues/2090)

## [6.0.11] - 2024-02-11
### Changed
- Adjustments to mission control integration on Ventura and Sonoma due to subtle issues with window operations that cross monitor boundaries [#2088](https://github.com/asmvik/yabai/issues/2088)

## [6.0.10] - 2024-02-10
### Changed
- Fixed caching issue when using focus_follows_mouse to switch focus between monitors with no windows [#2075](https://github.com/asmvik/yabai/issues/2075)
- Attempt to resolve issue where some applications do not incorrectly pass along NSRunningApplication isObservable and isFinishedLaunching properties [#1367](https://github.com/asmvik/yabai/issues/1367)
- Add compatibility between window animations and JankyBorders [#2087](https://github.com/asmvik/yabai/issues/2087)

### Removed
- Config option `window_animation_frame_rate` has been removed. Animations use CVDisplayLink to match monitor refresh rate [#2087](https://github.com/asmvik/yabai/issues/2087)

## [6.0.9] - 2024-02-04
### Changed
- Fix detection of windows that are minimized before yabai is launched [#1833](https://github.com/asmvik/yabai/issues/1833)

## [6.0.8] - 2024-02-04
### Changed
- All windows that report a non-standard window_level should be treated as floating (permanently), unless otherwise specified through manage=on rules [#2055](https://github.com/asmvik/yabai/issues/2055)
- Fix detection of windows that are minimized before yabai is launched [#1833](https://github.com/asmvik/yabai/issues/1833)

## [6.0.7] - 2024-01-25
### Changed
- Update scripting addition for macOS Sonoma 14.3 Intel (Apple Silicon is already supported in v6.0.6) [#2065](https://github.com/asmvik/yabai/issues/2065)
- Fix regression causing window_destroyed signal to not trigger [#2048](https://github.com/asmvik/yabai/issues/2048)
- Improved snappiness of window animations (time from trigger to start of animation) [#2060](https://github.com/asmvik/yabai/issues/2060)
- Change window sublayer instead of layer, resulting in a more pleasant user experience [#2062](https://github.com/asmvik/yabai/issues/2062)

## [6.0.6] - 2024-01-08
### Changed
- Cleanup handling of root-windows, child-windows, and window belonging to roles that are considered eligible for management [#2044](https://github.com/asmvik/yabai/issues/2044) [#2036](https://github.com/asmvik/yabai/issues/2036)

## [6.0.5] - 2024-01-07
### Changed
- Attempt to separate root-windows from child/sub-windows to improve window detection and management logic [#2044](https://github.com/asmvik/yabai/issues/2044)

## [6.0.4] - 2024-01-03
### Changed
- Changes to window detection logic [#2036](https://github.com/asmvik/yabai/issues/2036)

## [6.0.3] - 2024-01-03
### Changed
- Changing window layer using rules or `window --layer` commands will exempt that window from automatic layer changes [#1929](https://github.com/asmvik/yabai/issues/1929)
- Running `yabai --stop-service` should properly prevent yabai from starting after a reboot [#1921](https://github.com/asmvik/yabai/issues/1921)
- `mission_control_enter/exit` signals include an environment variable to identify which mode was activated/deactivated [#2026](https://github.com/asmvik/yabai/issues/2026)
- Stricter window type filter to avoid issues with e.g Text Completion, Input Source changes and other non-windows-that-report-as-windows [#1919](https://github.com/asmvik/yabai/issues/1919) [#1910](https://github.com/asmvik/yabai/issues/1910) [#1997](https://github.com/asmvik/yabai/issues/1997)
- Expand process blacklist filter to ignore irrelevant processes (background services and helper services)

## [6.0.2] - 2023-12-23
### Changed
- Update scripting addition for macOS Sonoma 14.2 and 14.2.1 [#2007](https://github.com/asmvik/yabai/issues/2007)
- Spaces in stack layout should no longer incorrectly trigger a layout refresh on mouse down [#1493](https://github.com/asmvik/yabai/issues/1493)
- Fix frame rounding issues causing small window displacement [#1680](https://github.com/asmvik/yabai/issues/1680)

## [6.0.1] - 2023-11-12
### Changed
- Update scripting addition for macOS 14.1.1 (and probably 14.1) [#1936](https://github.com/asmvik/yabai/issues/1936)
- Fix issue with focusing stacked windows due to layer changes [#1918](https://github.com/asmvik/yabai/issues/1918)
- Allow window swap command to work on windows that are in the same space (with layout: stack), using the stack window selectors [#1952](https://github.com/asmvik/yabai/issues/1952)
- Fix rare crash when processing window destroyed events [#1965](https://github.com/asmvik/yabai/issues/1965)

## [6.0.0] - 2023-10-10
### Added
- Window query property `layer` has been added [#1887](https://github.com/asmvik/yabai/issues/1887)

### Changed
- Fix issue causing window animations to flicker on macOS Ventura and Sonoma [#1879](https://github.com/asmvik/yabai/issues/1879)
- All managed (read: tiled) windows are now automatically placed in the *below* layer. All unmanaged (read: floating) windows will use the default macOS *normal* layer and appear above the tiled layer, replicating the `window_topmost` functionality in a robust way [#1887](https://github.com/asmvik/yabai/issues/1887)
- Automatic window opacity changes will now only apply to focus switches within the same space [#1887](https://github.com/asmvik/yabai/issues/1887)
- `space --create` command now takes an optional `<DISPLAY_SEL>` instead of an optional `<SPACE_SEL>`

### Removed
- Config option `window_topmost` has been removed [#1887](https://github.com/asmvik/yabai/issues/1887)
- Window command `--toggle` option `topmost` has been removed [#1887](https://github.com/asmvik/yabai/issues/1887)
- Window query property `is-topmost` has been removed [#1887](https://github.com/asmvik/yabai/issues/1887)
- Signal `application_activated` and `application_deactivated` has been removed; use `application_front_switched` instead [#1887](https://github.com/asmvik/yabai/issues/1887)
- Window borders (and all related options/properties) have been removed [#1889](https://github.com/asmvik/yabai/issues/1889)

## [5.0.9] - 2023-10-01
### Changed
- Updated scripting-addition to support macOS Sonoma 14.0 [#1772](https://github.com/asmvik/yabai/issues/1772)
- Fix window focusing (autofocus, and autoraise across multiple monitors [#109](https://github.com/asmvik/yabai/issues/109)) for macOS Sonoma [#1772](https://github.com/asmvik/yabai/issues/1772)
- Fix scripting-addition functionality that uses Dock.app connection to the WindowServer for macOS Sonoma [#1772](https://github.com/asmvik/yabai/issues/1772)
- Fix mission-control integration for macOS Sonoma [#1772](https://github.com/asmvik/yabai/issues/1772)
- Prevent *focus follows mouse* from activating the menubar in vertical display arrangements [#1857](https://github.com/asmvik/yabai/issues/1857)

## [5.0.8] - 2023-09-12
### Changed
- Workaround for macOS Ventura reporting bad window levels when running yabai as a service, causing issues with window topmost [#1704](https://github.com/asmvik/yabai/issues/1704)

## [5.0.7] - 2023-08-27
### Added
- Add launch argument `--help, -h` to print available options. [#1825](https://github.com/asmvik/yabai/issues/1825)

### Changed
- Allow window swap commands to work on windows that are in the same stack, using the stack window selectors [#960](https://github.com/asmvik/yabai/issues/960)
- Properly remove assigned label when a space is destroyed [#1678](https://github.com/asmvik/yabai/issues/1678)
- Add signals for `space_created` and `space_destroyed` [#1365](https://github.com/asmvik/yabai/issues/1365)

## [5.0.6] - 2023-05-27
### Changed
- Change launchd service to only restart automatically upon crashes. You will need to run `yabai --uninstall-service` and `yabai --install-service`. [#1755](https://github.com/asmvik/yabai/issues/1755)

## [5.0.5] - 2023-05-21
### Changed
- Create `LaunchAgents` folder in `~/Library` when installing service file, if the directory does not already exist [#1728](https://github.com/asmvik/yabai/issues/1728)
- Changed how the users home directory is determined when managing service file [#1742](https://github.com/asmvik/yabai/issues/1742)
- Calculate memory requirement of service file path and contents instead of using static storage [#1749](https://github.com/asmvik/yabai/issues/1749)
- Window selector `stack.first` and `stack.last` should return an error when there is no stack [#1748](https://github.com/asmvik/yabai/issues/1748)
- Fixed off-by-one when checking frame positions in `xxx_in_direction` [#1511](https://github.com/asmvik/yabai/issues/1511) [#1463](https://github.com/asmvik/yabai/issues/1463)

## [5.0.4] - 2023-05-01
### Added
- Added launch arguments to manage launchd service: `--install-service`, `--uninstall-service`, `--start-service`, `--restart-service`, `--stop-service` [#1619](https://github.com/asmvik/yabai/issues/1619)
- Check for `-arm64e_preview_abi` bootflag on Apple Silicon before attempting to load scripting addition.

## [5.0.3] - 2023-03-28
### Changed
- Updated scripting-addition to support macOS Ventura 13.3 [#1297](https://github.com/asmvik/yabai/issues/1297)
- Fixed issue with window focusing caused by incorrectly intercepting a synthesized mouse event [#1551](https://github.com/asmvik/yabai/issues/1551)
- Fixed issue with window warping across displays with only a single window tiled at both displays [#1577](https://github.com/asmvik/yabai/issues/1577)
- Fixed issue preventing window split from being toggled for windwos on an inactive space/display [#1557](https://github.com/asmvik/yabai/issues/1557)
- Make window zoom persistence configurable (*config window_zoom_persist*) [#1481](https://github.com/asmvik/yabai/issues/1481)
- Make frame rate of window animations configurable (*config window_animation_frame_rate*) [#148](https://github.com/asmvik/yabai/issues/148)

## [5.0.2] - 2022-12-16
### Changed
- Updated scripting-addition to support macOS Ventura 13.0.0-13.1.0 [#1297](https://github.com/asmvik/yabai/issues/1297)
- Properly escape application name when returned in window queries [#1489](https://github.com/asmvik/yabai/issues/1489)
- Remove window tags used for debugging purposes from result of window query because it could cause a crash under certain conditions when a window closes [#1475](https://github.com/asmvik/yabai/issues/1475)
- Change window placement of warp command to be more natural when warping windows within the same space [#1435](https://github.com/asmvik/yabai/issues/1435)

## [5.0.1] - 2022-09-26
### Changed
- Only allow *window_animation_duration* to be set if System Integrity Protection is partially disabled [#148](https://github.com/asmvik/yabai/issues/148)
- Output useless dummy .plist file for scripting addition to silence weird AppleScript warning [#1449](https://github.com/asmvik/yabai/issues/1449)

## [5.0.0] - 2022-09-23
### Added
- Support for animating window move/resize operations (*config window_animation_duration*) [#148](https://github.com/asmvik/yabai/issues/148)
- Command to manually specify the default *split_type* [#1423](https://github.com/asmvik/yabai/issues/1423)
- Window borders are now placed below and outside the window; new commands to specify hidpi, blur to act as a backdrop, and corner radius [#1430](https://github.com/asmvik/yabai/issues/1430)
- Add *split-child* to output of window query and introduce new options for WINDOW_SEL: *sibling*, *first_nephew*, *second_nephew*, *uncle*, *first_cousin*, *second_cousin* [#192](https://github.com/asmvik/yabai/issues/192)

### Changed
- Implemented a workaround to support *window_opacity_duration*, bypassing the Apple bug [#1406](https://github.com/asmvik/yabai/issues/1406)
- Fix regression causing a window to be moved to the active space of an inactive display when sent to an inactive space of an inactive display [#1053](https://github.com/asmvik/yabai/issues/1053)
- Fix regression causing hidden windows to not show in window queries [#1421](https://github.com/asmvik/yabai/issues/1421)
- Clamp split ratio instead of resetting when an out of range / invalid value is given [#1401](https://github.com/asmvik/yabai/pull/1401)
- Applying rule with property *manage=on* would cause both minimized and hidden windows to be managed, even though the window is not visible [#1418](https://github.com/asmvik/yabai/issues/1418)
- Fix regression causing window sticky to not work properly [#1424](https://github.com/asmvik/yabai/issues/1424)
- Make window zoom more flexible, allow parent-zoomed window to enter fullscreen and vice versa [#1429](https://github.com/asmvik/yabai/issues/1429)
- Fix border size issue when moving a window to a different display on macOS Big Sur [#1229](https://github.com/asmvik/yabai/issues/1229)
- Check Dock.app isFinishedLaunching property before attempting to inject scripting addition [#749](https://github.com/asmvik/yabai/issues/749)
- Properly update window ordering when a window is added to the top of a stack [#1311](https://github.com/asmvik/yabai/issues/1311)
- Properly update insertion point in a window stack when the marked window is removed from the stack [#1275](https://github.com/asmvik/yabai/issues/1275)
- Window zoom will now persist through changes to the bsp layout [#864](https://github.com/asmvik/yabai/issues/864)

### Removed
- Removed support for macOS High Sierra, Mojave, and Catalina.
- Removed launch arguments *--install-sa* and *--check-sa*. Running *--load-sa* will automatically install/update the scripting-addition when necessary [#1287](https://github.com/asmvik/yabai/issues/1287)

## [4.0.4] - 2022-09-08
### Changed
- Fix null-deref when an application is spawned with a non-standard window [#1399](https://github.com/asmvik/yabai/issues/1399)

## [4.0.3] - 2022-09-07
### Changed
- Allow combining commands for *config*, *space*, and *window* domains [#1371](https://github.com/asmvik/yabai/issues/1371)
- Fallback to using the AX API for *mouse_action move* if the scripting-addition is not available [#1376](https://github.com/asmvik/yabai/issues/1376)
- Add *role* and *subrole* filter to window rules [#1398](https://github.com/asmvik/yabai/issues/1398)

## [4.0.2] - 2022-08-24
### Changed
- Fixed an issue that in rare occasions caused yabai to freeze when focusing an inactve space on an inactive display [#1309](https://github.com/asmvik/yabai/issues/1309).
- Fixed an issue that caused a window to incorrectly become focused when assigned to a space through rules [#1370](https://github.com/asmvik/yabai/issues/1370)
- Fixed an issue that caused windows to snap back to its original position when moved between displays (to an inactive space) using mission-control [#820](https://github.com/asmvik/yabai/issues/820)

## [4.0.1] - 2022-05-17
### Changed
- The scripting-addition will now also remove the space switch animation when using cmd+tab, clicking on an item in the Dock, and using the numeric macOS mission-control keyboard shortcuts [#1235](https://github.com/asmvik/yabai/issues/1235)
- Improved logic used to determine the target window in a given direction [#1220](https://github.com/asmvik/yabai/issues/1220)
- Improve behaviour of *focus_follows_mouse autoraise*, preventing a window from being raised if it would occlude some other **floating window** [#1246](https://github.com/asmvik/yabai/issues/1246)
- The rule option *mouse_follows_focus* should now work properly (values were inverted) [#1267](https://github.com/asmvik/yabai/issues/1267)
- Remove minor shadow artifact from border windows [#1056](https://github.com/asmvik/yabai/issues/1056)

## [4.0.0] - 2022-03-16
### Added
- New config *window_origin_display* to specify which display a window should become managed at upon creation [#951](https://github.com/asmvik/yabai/issues/951)

### Changed
- Window borders no longer require SIP to be disabled [#1054](https://github.com/asmvik/yabai/issues/1054)
- WINDOW_SEL *prev* should correctly identify the correct window in a nested tree [#1114](https://github.com/asmvik/yabai/issues/1114)
- Fixed an issue with the way unix sockets were handled that would cause an incoming connection to drop in rare occasions [#1107](https://github.com/asmvik/yabai/issues/1107)
- Update scripting addition to support macOS 12.0.0 -> 12.3 [#1054](https://github.com/asmvik/yabai/issues/1054)
- Fixed an issue that would cause the target window to snap back to its previous position when moved between displays using the cursor inside mission-control [#820](https://github.com/asmvik/yabai/issues/820)
- Properly drain autoreleased objects (from Apple frameworks) [#751](https://github.com/asmvik/yabai/issues/751)
- Detect and manage windows that are moved into the first space of a display when a space with active windows on it is destroyed [#813](https://github.com/asmvik/yabai/issues/813)
- The command *space --balance* now takes an optional axis as its argument [#985](https://github.com/asmvik/yabai/issues/985)
- Malformed windows that are managed through rules should be eligible for window alpha, focus follows mouse, and window borders [#788](https://github.com/asmvik/yabai/issues/788)
- Improve behaviour of *focus_follows_mouse autoraise*, preventing a window from being raised if it would occlude some other window. autoraise is temporarily disabled while a menu is opened. [#407](https://github.com/asmvik/yabai/issues/407)
- Work around broken Apple code for retrieving menubar dimensions on Apple Silicon M1 [#793](https://github.com/asmvik/yabai/issues/793)
- Rework query attributes and define dataformat as part of the API [#775](https://github.com/asmvik/yabai/issues/775)
- Properly clear space.last-window and space.first-window query attributes when the last window is made floating [#786](https://github.com/asmvik/yabai/issues/786)
- Reworked signal system; events are no longer coupled 1-1 with observed system events.
Some events are now eligible for a new filter, *active*, only triggering for the application/window with key-focus.
The *window_focused* signal is now triggered when the key-window changes, regardless of whether its application is frontmost or not.
The *window_created* signal is now triggered for windows that are implicitly created at application launch.
The *window_destroyed* signal is now triggered for windows that are implicitly destroyed at application exit; it is also eligible for *app* filter [#581](https://github.com/asmvik/yabai/issues/581)

### Removed
- The following signals have been removed: *mouse_up*, *mouse_down*, *mouse_dragged*, *mouse_moved*, *mission_control_check_for_exit*, *menu_opened*, *system_woke*, *daemon_message*

## [3.3.10] - 2021-05-26
### Changed
- Update scripting addition to support macOS 10.15.7 Supplemental Update

## [3.3.9] - 2021-05-25
### Changed
- Update scripting addition to support macOS 11.4

## [3.3.8] - 2021-04-28
### Changed
- Update scripting addition to support macOS 11.3

## [3.3.7] - 2021-02-02
### Changed
- Update scripting addition to support macOS 11.2 [#823](https://github.com/asmvik/yabai/issues/823)

## [3.3.6] - 2020-12-18
### Changed
- Update scripting addition to support macOS 11.1 [#762](https://github.com/asmvik/yabai/issues/762)
- Try to workaround resizing issues in some applications due to weird undocumented accessibility properties [#109](https://github.com/asmvik/yabai/issues/109)
- A sticky window will implicitly be treated as floating, but should not actually set the floating property [#760](https://github.com/asmvik/yabai/issues/760)

## [3.3.5] - 2020-12-03
### Changed
- Improved SIP detection logic [#716](https://github.com/asmvik/yabai/issues/716)
- Windows that do not report a title at all should be treated as having the empty string as its title [#707](https://github.com/asmvik/yabai/issues/707)
- Allow *SPACE_SEL* to be used instead of *mission-control index* when specifying config options for a specific space [#705](https://github.com/asmvik/yabai/issues/705)
- Native fullscreen transitions would freeze on macOS Mojave due to internal API differences between macOS version [#690](https://github.com/asmvik/yabai/issues/690)
- Report proper error message when trying to use absolute resizing on a managed window [#661](https://github.com/asmvik/yabai/issues/661)
- Space/Window commands that utilize the scripting addition should correctly return a non-zero exit code upon failure [#181](https://github.com/asmvik/yabai/issues/181)
- Undo [#545](https://github.com/asmvik/yabai/issues/545) because it created weird issues with focus [#660](https://github.com/asmvik/yabai/issues/660)
- Allow enabling/disabling *mouse_follows_focus* for specific windows using rules, overriding the global setting [#675](https://github.com/asmvik/yabai/issues/675)
- Space labels are now allowed to start with a digit, as long as it is followed by at least one or more non-digit character(s) [#739](https://github.com/asmvik/yabai/issues/739)

## [3.3.4] - 2020-11-14
### Changed
- Fixed an issue (exposed on Big Sur, maybe didn't exist on prior macOS versions ??) that caused yabai' message receiver to block in *read* [#714](https://github.com/asmvik/yabai/issues/714)

## [3.3.3] - 2020-11-13
### Changed
- Prevent *window_opacity_duration* from being used on Big Sur, because of an Apple bug [#277](https://github.com/asmvik/yabai/issues/277)

## [3.3.2] - 2020-11-13
### Changed
- Focusing a space incorrectly returned a non-zero exit code even when the operation succeeded [#181](https://github.com/asmvik/yabai/issues/181)

## [3.3.1] - 2020-11-13
### Changed
- New self-signed certificate used to sign the released binaries. You will have to re-enable accessibility permissions after this install.
- Update scripting-addition to support macOS Big Sur 11.0.1 [#589](https://github.com/asmvik/yabai/issues/589)
- Return a non-zero exit code when focusing a space fails due to an issue with the scripting-addition [#181](https://github.com/asmvik/yabai/issues/181)

## [3.3.0] - 2020-09-03
### Added
- Implemented support for stacking multiple windows in the same region (bsp node) [#203](https://github.com/asmvik/yabai/issues/203)
- Implemented a fullscreen layout, using stacking as its backing mechanism [#337](https://github.com/asmvik/yabai/issues/337)

### Changed
- Fixed an issue that caused a window to not become unmanaged when a space with a single window changed to float [#586](https://github.com/asmvik/yabai/issues/586)
- Restore opacity back to full if *window_opacity* is disabled [#585](https://github.com/asmvik/yabai/issues/585)
- Prevent *window_opacity_duration* from being used on Catalina, because of an Apple bug [#277](https://github.com/asmvik/yabai/issues/277)
- Update scripting-addition to support macOS Big Sur 11.0 Build 20A5354i [#589](https://github.com/asmvik/yabai/issues/589)
- Border windows should not have shadows [#617](https://github.com/asmvik/yabai/issues/617)
- *external_bar* should not have to be set before regular padding [#615](https://github.com/asmvik/yabai/issues/615)
- Adjust reported mouse location to use when synthesizing events for ffm autofocus [#637](https://github.com/asmvik/yabai/issues/637)
- Extend *SPACE_SEL* and *DISPLAY_SEL* to include the option *mouse* [#644](https://github.com/asmvik/yabai/issues/644)

## [3.2.1] - 2020-06-17
### Changed
- Fixed a race condition upon receiving window destroy notifications from macOS because their API is garbage and reports duplicate notifications for the same window [#580](https://github.com/asmvik/yabai/issues/580)
- focus-follows-mouse *autofocus* needs to perform some validation in order to see if the window is focusable [#578](https://github.com/asmvik/yabai/issues/578)
- Properly set mouse location for synthesized events used by ffm autofocus [#545](https://github.com/asmvik/yabai/issues/545)

## [3.2.0] - 2020-06-14
### Added
- Re-introduce a more efficient window border system [#565](https://github.com/asmvik/yabai/issues/565)
- New command *window --opacity* to explicitly set the opacity of a window [#503](https://github.com/asmvik/yabai/issues/503)

### Changed
- Re-construct application switched and window created events in the correct order when the window is moved through a rule upon creation [#564](https://github.com/asmvik/yabai/issues/564)
- Improve interaction between *window_topmost* and windows that enter native-fullscreen mode [#566](https://github.com/asmvik/yabai/issues/566)
- Properly set focused window id cache upon window detection at first space activation [#567](https://github.com/asmvik/yabai/issues/567)
- Don't modify the properties of AXUnknown and AXPopover windows [#535](https://github.com/asmvik/yabai/issues/535)
- The window attribute *visible* should be 0 for minimized windows [#569](https://github.com/asmvik/yabai/issues/569)
- Prevent *mouse_action move* from placing the y-coordinate of a window outside valid display boundaries [#570](https://github.com/asmvik/yabai/issues/570)
- Properly allow the user to float windows that are forced to tile using window rules (manage=on) [#571](https://github.com/asmvik/yabai/issues/571)
- Improve visual feedback effect of the *window --insert* message selection [#572](https://github.com/asmvik/yabai/issues/572)
- Fix inconsistencies when mixing floating and sticky properties on a window [#574](https://github.com/asmvik/yabai/issues/574)

## [3.1.2] - 2020-06-09
### Changed
- Revert changes because they can trigger a loop, causing slow window move/resize [#16](https://github.com/asmvik/yabai/issues/16)

## [3.1.1] - 2020-06-08
### Changed
- If *focus follows mouse* is enabled, moving the cursor to a different display will now focus that display even if it is empty [#459](https://github.com/asmvik/yabai/issues/459)
- Extend definition of *DISPLAY_SEL* to include *DIR_SEL* so that displays can be targetted using cardinal directions [#225](https://github.com/asmvik/yabai/issues/225)
- When an application is launched or a window is created; tile the window on the space that has focus, rather than the display it spawned at [#467](https://github.com/asmvik/yabai/issues/467)
- Properly re-adjust window frame of managed windows if they break the assigned region in response to an event not invoked directly by the user [#16](https://github.com/asmvik/yabai/issues/16)
- Cardinal directions for *WINDOW_SEL* will only consider managed windows due to various issues with detecting the correct window [#562](https://github.com/asmvik/yabai/issues/562)

## [3.1.0] - 2020-06-05
### Added
- New command to output list of registered rules and remove by index [#511](https://github.com/asmvik/yabai/issues/511)
- New command to output list of registered signals and remove by index [#458](https://github.com/asmvik/yabai/issues/458)

### Changed
- Blacklist loginwindow and ScreenSaverEngine processes [#537](https://github.com/asmvik/yabai/issues/537)
- Resolve some issues with the lifetime of NSRunningApplication [#543](https://github.com/asmvik/yabai/issues/543)
- Resolve some obscure issue that would in some cases lead to a double-free upon process termination [#543](https://github.com/asmvik/yabai/issues/543)
- Properly clear insert feedback settings if active on the root node when it is closed [#546](https://github.com/asmvik/yabai/issues/546)
- Window selector **recent** should properly work across spaces [#544](https://github.com/asmvik/yabai/issues/544)

## [3.0.2] - 2020-05-22
### Changed
- Properly clear focus-follows-mouse cache upon space change [#528](https://github.com/asmvik/yabai/issues/528)
- Revised process type restrictions and observation requirements to correctly track some applications that don't identify correctly [#529](https://github.com/asmvik/yabai/issues/529)
- Translate newline (0x0a) and carriage return (0x0d) when outputting window titles through the query system [#533](https://github.com/asmvik/yabai/issues/533)

## [3.0.1] - 2020-05-09
### Changed
- Update scripting addition for macOS 10.15.5 Beta (19F72f) [#501](https://github.com/asmvik/yabai/issues/501)
- Allow calling `space --label` without an argument to intentionally remove a previously assigned label [#514](https://github.com/asmvik/yabai/issues/514)
- Fixed an issue where a window moved across displays using *mouse action move* would be invisible [#506](https://github.com/asmvik/yabai/issues/506)
- Fixed an issue where the last window on a display would not properly update the focused window of the original display upon move, causing selectors to not work as expected [#505](https://github.com/asmvik/yabai/issues/505)

## [3.0.0] - 2020-05-01
### Removed
- The deprecated rule option *topmost='<BOOL_SEL>'* has been removed.
- The built-in status bar has been removed. [#486](https://github.com/asmvik/yabai/issues/486)
- Window borders have been removed. [#487](https://github.com/asmvik/yabai/issues/487)

### Added
- New window commands `--minimize` and `--deminimize`. Minimized windows are now reported through window queries and there is a new attribute `minimized` to identify the current state [#379](https://github.com/asmvik/yabai/issues/379)
- New config option `external_bar` to specify special padding compatible with the `space --toggle padding` option [#454](https://github.com/asmvik/yabai/issues/454)

### Changed
- New self-signed certificate used to sign the released binaries because the previous one expired at april 21th, 2020. You will have to re-enable accessibility permissions after this install. Sorry about that.
- Window commands using cardinal directions use euclidean distance to identify best target window [#301](https://github.com/asmvik/yabai/issues/301)
- Config option `insert_window_border_color` changed to `insert_feedback_color` [#487](https://github.com/asmvik/yabai/issues/487)
- Fixed an issue that would invalidate a manual insertion point, if a mouse action triggered [#492](https://github.com/asmvik/yabai/issues/492)

## [2.4.3] - 2020-04-14
### Changed
- Changed how *mouse down* events are handled to reduce cycles spent in macOS event tap callback [#376](https://github.com/asmvik/yabai/issues/376)
- Fixed an issue that would cause a border to persist on fullscreen videos playing in Safari [#360](https://github.com/asmvik/yabai/issues/360)

## [2.4.2] - 2020-04-12
### Changed
- Fix memory leak that would occur if realloc failed when reading from a socket [#436](https://github.com/asmvik/yabai/issues/436)
- Increase number of window and space commands that return a non-zero exit code upon failure [#187](https://github.com/asmvik/yabai/issues/187)
- Fixed a repositioning issue that would occur when a managed window was moved through click & drag through macOS native titlebar [#473](https://github.com/asmvik/yabai/issues/473)

## [2.4.1] - 2020-03-01
### Changed
- Fixed a crash that could occur when reading from a socket (EBADF) or writing to a socket (SIGPIPE) [#430](https://github.com/asmvik/yabai/issues/430)

## [2.4.0] - 2020-03-01
### Added
- Support exclusion for command arguments of type REGEX [#173](https://github.com/asmvik/yabai/issues/173)
- Add ability to specify window layers; below (desktop), normal, and above (topmost) [#429](https://github.com/asmvik/yabai/issues/429)

### Changed
- Properly return focus to the active window on the current space when a window is moved through a rule [#418](https://github.com/asmvik/yabai/issues/418)
- Prevent space operations (create, destroy, focus, swap, move and send to display) from applying while mission-control is active or the display is animating [#417](https://github.com/asmvik/yabai/issues/417)

## [2.3.0] - 2020-02-14
### Added
- New command *space --swap SPACE_SEL* command to swap the selected space with a given space. The selected and given space must belong to the same display [#127](https://github.com/asmvik/yabai/issues/127)

### Changed
- Allow use of *DISPLAY_SEL* and *SPACE_SEL* for specifying display and space in rules [#378](https://github.com/asmvik/yabai/issues/378)
- Extend *space --move* command to operate on *SPACE_SEL* instead of prev/next. However, the selected and given space must belong to the same display [#127](https://github.com/asmvik/yabai/issues/127)
- Fixed issue where some window event would trigger a signal with an invalid window causing an invalid memory access [#412](https://github.com/asmvik/yabai/issues/412)

## [2.2.3] - 2020-02-12
### Changed
- Ignore minimized windows when an application is unhidden (required by some applications like Chrome..) [#300](https://github.com/asmvik/yabai/issues/300)
- Don't add window to the window tree when moved to a different space when the window is minimized (required by some applications like Chrome..) [#382](https://github.com/asmvik/yabai/issues/382)
- Config file is no longer required for yabai to start [#393](https://github.com/asmvik/yabai/issues/393)
- Clear umask before trying to install scripting addition [#400](https://github.com/asmvik/yabai/issues/400)
- Update scripting addition to work with macos Catalina 10.15.4 Beta [#404](https://github.com/asmvik/yabai/issues/404)
- Don't forward MOUSE_UP event to the target application if we consumed the corresponding MOUSE_DOWN event [#376](https://github.com/asmvik/yabai/issues/376)
- Only float small windows if they are NOT resizable [#179](https://github.com/asmvik/yabai/issues/179)
- Fixed an issue that caused filtering signals by window title to not work properly [#410](https://github.com/asmvik/yabai/issues/410)

## [2.2.2] - 2020-01-20
### Changed
- Fix use after free.. [#375](https://github.com/asmvik/yabai/issues/375)

## [2.2.1] - 2020-01-19
### Changed
- Specify minimum macOS target version 10.13 when compiling [#371](https://github.com/asmvik/yabai/issues/371)

## [2.2.0] - 2020-01-19
### Added
- Ability to do real picture-in-picture of any arbitrary window [#286](https://github.com/asmvik/yabai/issues/286)

### Changed
- Disable live-resizing of bsp-layout when using mouse-drag so that we are consistent with other mouse-interactions [#341](https://github.com/asmvik/yabai/issues/341)
- Improved spin-lock while waiting for native-fullscreen enter/exit animation to end [#339](https://github.com/asmvik/yabai/issues/339)
- New attribute uuid returned through display queries [#346](https://github.com/asmvik/yabai/issues/346)
- Ignore window moved events for windows in native-fullscreen mode. This is necessary because of weird macOS behaviour where a window in fullscreen-mode would trigger a window_moved event upon entering mission-control [#347](https://github.com/asmvik/yabai/issues/347)
- Allow borders to join native-fullscreen spaces because some applications create sub-windows that are visible in fullscreen spaces [#353](https://github.com/asmvik/yabai/issues/353)
- Ignore mouse-up event after clicking on a window maximize button [#354](https://github.com/asmvik/yabai/issues/354)
- Proper error reporting for rules and signals [#357](https://github.com/asmvik/yabai/issues/357)
- Properly preserve layout of spaces belonging to 4k and 5k displays after waking from sleep [#259](https://github.com/asmvik/yabai/issues/259)
- Add guard to make sure that we cannot incorrectly tile a window twice in case of weird macOS event behaviour [#348](https://github.com/asmvik/yabai/issues/348)
- Properly detect when mission-control is exited (with dock visible, hidden, and while a fullscreen space is active) [#319](https://github.com/asmvik/yabai/issues/319)

## [2.1.3] - 2019-11-29
### Changed
- Fix regression causing window_destroyed signal to not be triggered (after adding app and title filter) [#308](https://github.com/asmvik/yabai/issues/308)
- Fixed an invalid memory access when using mouse-drag to warp a window to another display when both displays contain only a single window [#309](https://github.com/asmvik/yabai/issues/309)
- Reset zoom of all nodes in the subtree of the node that got removed [#289](https://github.com/asmvik/yabai/issues/289)
- Adding/removing nodes to/from the tree should properly reset the zoom-state [#227](https://github.com/asmvik/yabai/issues/227)
- Ability to enable/disable debug output at runtime [#312](https://github.com/asmvik/yabai/issues/312)
- Fix improper calculation of overlapping parts of status_bar when truncating title, and resolve an invalid free if the title could not be truncated [#313](https://github.com/asmvik/yabai/issues/313)
- Automatically offset the position of the status_bar if the macOS Menubar is not set to autohide [#220](https://github.com/asmvik/yabai/issues/220)
- Remove the line drawn at the bottom of the status_bar in a *poorly dimmed* version of the background color.

## [2.1.2] - 2019-11-10
### Changed
- Fix regression causing windows to be added more than once in some circumstances [#297](https://github.com/asmvik/yabai/issues/297)

## [2.1.1] - 2019-11-10
### Changed
- Remove buffer-size restriction when reading data from socket [#221](https://github.com/asmvik/yabai/issues/221)
- Replace strtok with custom function to parse key-value arguments in rules and signals [#307](https://github.com/asmvik/yabai/issues/307)

## [2.1.0] - 2019-11-09
### Added
- Config option *window_border_radius* to specify roundness of corners [#281](https://github.com/asmvik/yabai/issues/281)
- Config option *window_border_placement* to specify placement of window borders (exterior, interior, inset) [#216](https://github.com/asmvik/yabai/issues/216)
- Config option *active_window_border_topmost* to specify if the active border should always stay on top of other windows (off, on) [#216](https://github.com/asmvik/yabai/issues/216)
- Ability to label spaces, making the given label an alias that can be passed to any command taking a `<SPACE_SEL>` parameter [#119](https://github.com/asmvik/yabai/issues/119)
- New command to adjust the split percentage of a window [#184](https://github.com/asmvik/yabai/issues/184)

### Changed
- Don't draw borders for minimized or hidden windows when a display is (dis)connected [#250](https://github.com/asmvik/yabai/issues/250)
- Sticky windows are no longer automatically topmost. New option to toggle window always on top through command or rule. New attribute topmost returned in window queries. [#255](https://github.com/asmvik/yabai/issues/255)
- Prevent the last user-space from being destroyed or moved to another display, because macOS does not actually support this [#182](https://github.com/asmvik/yabai/issues/182)
- Properly read window titles on macOS Catalina [#278](https://github.com/asmvik/yabai/issues/278)
- Smart swap/warp for window drag actions - the decision to swap or warp is based on where in the window the cursor is [#142](https://github.com/asmvik/yabai/issues/142)
- Fix subtle lock-free multithreading bug in the event processing code [#240](https://github.com/asmvik/yabai/issues/240)
- Changing border properties should not cause borders of minimized windows or hidden applications to be redrawn [#305](https://github.com/asmvik/yabai/issues/305)
- Automatically truncate title of window drawn in status_bar if it would overlap with other parts of the bar [#214](https://github.com/asmvik/yabai/issues/214)
- Remove throttling for mouse-drag move and lessen throttling for mouse-drag resize [#285](https://github.com/asmvik/yabai/issues/285)
- Properly float/unfloat windows that are tiled/untiled when marked as managed=on|off with a rule [#297](https://github.com/asmvik/yabai/issues/297)

## [2.0.1] - 2019-09-04
### Changed
- *window_opacity_duration* was a *copy-pasta* job [#208](https://github.com/asmvik/yabai/issues/208)

## [2.0.0] - 2019-09-03
### Added
- Commands to toggle mission-control, show-desktop, and application expose [#147](https://github.com/asmvik/yabai/issues/147)
- Command to close windows that provide a close button in its titlebar [#84](https://github.com/asmvik/yabai/issues/84)
- Expose window shadow as a property in window queries and add shadow as an option to *window --toggle* [#171](https://github.com/asmvik/yabai/issues/171)
- Config option to set the duration of the transition between active / normal window opacity [#208](https://github.com/asmvik/yabai/issues/208)

### Changed
- Automatically restart Dock.app after installing the scripting-addition, and tweak messages shown when a payload gets loaded, is already loaded or does not support the version of macOS it's running on [#135](https://github.com/asmvik/yabai/issues/135)
- Work around macOS craziness so that we can properly tile a window after it leaves native fullscreen mode [#36](https://github.com/asmvik/yabai/issues/36)
- Return an error for queries with invalid, named selectors [#158](https://github.com/asmvik/yabai/issues/158)
- Resolve a potential multi-threaded issue due to "undefined behaviour" regarding x86 instruction ordering [#153](https://github.com/asmvik/yabai/issues/153)
- Fix space padding and gap underflow when modified with a relative value [#141](https://github.com/asmvik/yabai/issues/141)
- Window_* signals no longer pass the application pid [#154](https://github.com/asmvik/yabai/issues/154)
- Ignore all windows that report a main role of AXPopover [#162](https://github.com/asmvik/yabai/issues/162)
- Ignore all windows that report a sub role of AXUnknown [#164](https://github.com/asmvik/yabai/issues/164)
- Track when the Dock changes preferences [#147](https://github.com/asmvik/yabai/issues/147)
- Properly detect when mission-control is deactivated [#169](https://github.com/asmvik/yabai/issues/169)
- Pass arguments to signals through environment variables instead [#167](https://github.com/asmvik/yabai/issues/167)
- Revert change that made the status bar draw above other windows because of compatibility with "windowed fullscreen" applications [#170](https://github.com/asmvik/yabai/issues/170)
- Warping a window should respect insert direction in scenarios where the default warp is equal to a swap operation [#146](https://github.com/asmvik/yabai/issues/146)
- Exiting mission-control will invalidate the region assigned to Spaces/Views as because a Space may have been dragged to a different monitor [#118](https://github.com/asmvik/yabai/issues/118)
- Application_Launched signal incorrectly fired multiple times due to accessibility retries [#175](https://github.com/asmvik/yabai/issues/175)
- Global space settings should properly apply again [#176](https://github.com/asmvik/yabai/issues/176)
- Fixed an issue that could cause windows to be overlapped when tiled [#183](https://github.com/asmvik/yabai/issues/183)
- Verify that a message was given before trying to connect to the running yabai instance [#197](https://github.com/asmvik/yabai/issues/197)
- Properly re-zoom a window when toggling its border [#211](https://github.com/asmvik/yabai/issues/211)
- Workaround to make sure a window actually set the proper dimensions [#226](https://github.com/asmvik/yabai/issues/226) [#188](https://github.com/asmvik/yabai/issues/188)
- Moving window to a different space using rules could leave an empty tile [#232](https://github.com/asmvik/yabai/issues/232)
- Windows spawned while the owning application is hidden should not cause an empty tile to be created [#233](https://github.com/asmvik/yabai/issues/233)
- Properly handle destruction and re-creation of view when layout changes between bsp and float [#230](https://github.com/asmvik/yabai/issues/230)

## [1.1.2] - 2019-07-15
### Changed
- Float native macOS fullscreen spaces [#130](https://github.com/asmvik/yabai/issues/130)
- Write error messsages returned to the client through *stderr* [#131](https://github.com/asmvik/yabai/issues/131)
- Allow window focus command to work without the existence of a focused window [#133](https://github.com/asmvik/yabai/issues/133)

## [1.1.1] - 2019-07-14
### Changed
- The status bar should be disabled by default, if setting is missing from the config [#126](https://github.com/asmvik/yabai/issues/126)

## [1.1.0] - 2019-07-14
### Added
- Make loading scripting-addition more robust - validating version and functionality [#108](https://github.com/asmvik/yabai/issues/108)
- Merge options for query constraints with command selectors to have a unified method for addressing displays, spaces, and windows,
  as well as allowing commands to specify both a *selected* and a *given entity* of its type [#112](https://github.com/asmvik/yabai/issues/112)

### Changed
- Dragging a tiled window to another display using the mouse will cause the window to be warped to that display upon release [#103](https://github.com/asmvik/yabai/issues/103)
- Escape quotes in window titles returned through query commands [#114](https://github.com/asmvik/yabai/issues/114)
- Extend window, space and display properties exposed through *query* commands [#116](https://github.com/asmvik/yabai/issues/116)
- Native macOS fullscreen spaces can now be addressed using their mission-control index, and can also be moved [#117](https://github.com/asmvik/yabai/issues/117)
- Opacity changes only apply to windows that properly identify as  "standard" or "dialog" windows [#120](https://github.com/asmvik/yabai/issues/120)
- The status bar should now properly draw above any potential window that overlaps its frame [#124](https://github.com/asmvik/yabai/issues/124)
- Support *XDG_CONFIG_HOME* when locating the config file [#125](https://github.com/asmvik/yabai/issues/125)
- Allow every single config setting to be applied at runtime with immediate effect. Run config asynchronously after initialization [#122](https://github.com/asmvik/yabai/issues/122)

## [1.0.6] - 2019-07-09
### Changed
- No longer necessary to depend on the scripting-addition to focus a window [#102](https://github.com/asmvik/yabai/issues/102)
- Extend definition of *WINDOW_SEL* to include *smallest* and *largest* [#105](https://github.com/asmvik/yabai/issues/105)

## [1.0.5] - 2019-07-07
### Changed
- Fix missing quotation of string value outputted through *window query* commands [#90](https://github.com/asmvik/yabai/issues/90)

## [1.0.4] - 2019-07-06
### Changed
- Fixed an issue that prevented *yabai* from running under multiple users simultaneously [#95](https://github.com/asmvik/yabai/issues/95)
- Extend window properties exposed through *query* commands [#90](https://github.com/asmvik/yabai/issues/90)
- Extend definition of *WINDOW_SEL*, *SPACE_SEL* and *DISPLAY_SEL* to include *first*, *last*, and *recent* [#85](https://github.com/asmvik/yabai/issues/85)

## [1.0.3] - 2019-06-30
### Changed
- Prevent *status_bar* and *window borders* from displaying in native fullscreen spaces [#71](https://github.com/asmvik/yabai/issues/71)
- Fixed an issue with the *status_bar* where *has_battery* and *charging* would not be default initialized when macOS report that there are zero power sources [#60](https://github.com/asmvik/yabai/issues/60)
- Properly destroy the underlaying *view* when a *space* changes layout [#81](https://github.com/asmvik/yabai/issues/81)

## [1.0.2] - 2019-06-25
### Changed
- Hide power indicator from the status-bar if a battery could not be found [#60](https://github.com/asmvik/yabai/issues/60)
- Disable focus follows mouse while the *mouse_modifier* key is held down [#62](https://github.com/asmvik/yabai/issues/62)
- Silence meaningless warning reported by the scripting-bridge framework [#55](https://github.com/asmvik/yabai/issues/55)
- Extend definition of *WINDOW_SEL* to include *mouse*, targeting the window below the cursor [#66](https://github.com/asmvik/yabai/issues/66)
- Allow all *config* (except *status_bar*) settings to be edited at runtime [#69](https://github.com/asmvik/yabai/issues/69)
- Window should not be added to the window-tree twice when deminimized on an inactive display [#70](https://github.com/asmvik/yabai/issues/70)
- Expose *window_placement* as a config setting to specify if windows become the first or second child [#65](https://github.com/asmvik/yabai/issues/65)

## [1.0.1] - 2019-06-23
### Added
- First official release

[Unreleased]: https://github.com/Christian-SC26/yabai/compare/v7.15.0...HEAD
[7.15.0]: https://github.com/Christian-SC26/yabai/compare/v7.14.0...v7.15.0
[7.14.0]: https://github.com/Christian-SC26/yabai/compare/v7.13.0...v7.14.0
[7.13.0]: https://github.com/Christian-SC26/yabai/compare/v7.12.0...v7.13.0
[7.12.0]: https://github.com/Christian-SC26/yabai/compare/v7.11.1...v7.12.0
[7.11.1]: https://github.com/Christian-SC26/yabai/compare/v7.11.0...v7.11.1
[7.11.0]: https://github.com/Christian-SC26/yabai/compare/v7.10.0...v7.11.0
[7.10.0]: https://github.com/Christian-SC26/yabai/compare/v7.9.1...v7.10.0
[7.9.1]: https://github.com/Christian-SC26/yabai/compare/v7.9.0...v7.9.1
[7.9.0]: https://github.com/Christian-SC26/yabai/compare/v7.8.0...v7.9.0
[7.8.0]: https://github.com/Christian-SC26/yabai/compare/v7.7.0...v7.8.0
[7.7.0]: https://github.com/Christian-SC26/yabai/compare/v7.6.0...v7.7.0
[7.6.0]: https://github.com/Christian-SC26/yabai/compare/v7.5.1...v7.6.0
[7.5.1]: https://github.com/Christian-SC26/yabai/compare/v7.5.0...v7.5.1
[7.5.0]: https://github.com/Christian-SC26/yabai/compare/v7.4.0...v7.5.0
[7.4.0]: https://github.com/Christian-SC26/yabai/compare/v7.3.7...v7.4.0
[7.3.7]: https://github.com/Christian-SC26/yabai/compare/v7.3.6...v7.3.7
[7.3.6]: https://github.com/Christian-SC26/yabai/compare/v7.3.5...v7.3.6
[7.3.5]: https://github.com/Christian-SC26/yabai/compare/v7.3.4...v7.3.5
[7.3.4]: https://github.com/Christian-SC26/yabai/compare/v7.3.3...v7.3.4
[7.3.3]: https://github.com/Christian-SC26/yabai/compare/v7.3.2...v7.3.3
[7.3.2]: https://github.com/Christian-SC26/yabai/compare/v7.3.1...v7.3.2
[7.3.1]: https://github.com/Christian-SC26/yabai/compare/v7.3.0...v7.3.1
[7.3.0]: https://github.com/Christian-SC26/yabai/compare/v7.2.1...v7.3.0
[7.2.1]: https://github.com/Christian-SC26/yabai/compare/v7.2.0...v7.2.1
[7.2.0]: https://github.com/Christian-SC26/yabai/compare/v7.1.40...v7.2.0
[7.1.40]: https://github.com/Christian-SC26/yabai/compare/v7.1.39...v7.1.40
[7.1.39]: https://github.com/Christian-SC26/yabai/compare/v7.1.38...v7.1.39
[7.1.38]: https://github.com/Christian-SC26/yabai/compare/v7.1.37...v7.1.38
[7.1.37]: https://github.com/Christian-SC26/yabai/compare/v7.1.36...v7.1.37
[7.1.36]: https://github.com/Christian-SC26/yabai/compare/v7.1.35...v7.1.36
[7.1.35]: https://github.com/Christian-SC26/yabai/compare/v7.1.34...v7.1.35
[7.1.34]: https://github.com/Christian-SC26/yabai/compare/v7.1.33...v7.1.34
[7.1.33]: https://github.com/Christian-SC26/yabai/compare/v7.1.32...v7.1.33
[7.1.32]: https://github.com/Christian-SC26/yabai/compare/v7.1.31...v7.1.32
[7.1.31]: https://github.com/Christian-SC26/yabai/compare/v7.1.30...v7.1.31
[7.1.26]: https://github.com/Christian-SC26/yabai/compare/v7.1.25...v7.1.26
[7.1.25]: https://github.com/Christian-SC26/yabai/compare/v7.1.24...v7.1.25
[7.1.24]: https://github.com/Christian-SC26/yabai/compare/v7.1.23...v7.1.24
[7.1.23]: https://github.com/Christian-SC26/yabai/compare/v7.1.22...v7.1.23
[7.1.22]: https://github.com/Christian-SC26/yabai/compare/v7.1.21...v7.1.22
[7.1.21]: https://github.com/Christian-SC26/yabai/compare/v7.1.20...v7.1.21
[7.1.20]: https://github.com/Christian-SC26/yabai/compare/v7.1.19...v7.1.20
[7.1.19]: https://github.com/Christian-SC26/yabai/compare/v7.1.18...v7.1.19
[7.1.18]: https://github.com/Christian-SC26/yabai/compare/v7.1.17...v7.1.18
[7.1.17]: https://github.com/Christian-SC26/yabai/compare/v7.1.16...v7.1.17
[7.1.16]: https://github.com/Christian-SC26/yabai/compare/v7.1.15...v7.1.16
[7.1.15]: https://github.com/Christian-SC26/yabai/compare/v7.1.14...v7.1.15
[7.1.14]: https://github.com/Christian-SC26/yabai/compare/v7.1.13...v7.1.14
[7.1.13]: https://github.com/Christian-SC26/yabai/compare/v7.1.12...v7.1.13
[7.1.12]: https://github.com/Christian-SC26/yabai/compare/v7.1.11...v7.1.12
[7.1.11]: https://github.com/Christian-SC26/yabai/compare/v7.1.10...v7.1.11
[7.1.10]: https://github.com/Christian-SC26/yabai/compare/v7.1.9...v7.1.10
[7.1.9]: https://github.com/Christian-SC26/yabai/compare/v7.1.8...v7.1.9
[7.1.8]: https://github.com/Christian-SC26/yabai/compare/v7.1.7...v7.1.8
[7.1.7]: https://github.com/Christian-SC26/yabai/compare/v7.1.6...v7.1.7
[7.1.6]: https://github.com/Christian-SC26/yabai/compare/v7.1.5...v7.1.6
[7.1.5]: https://github.com/Christian-SC26/yabai/compare/v7.1.4...v7.1.5
[7.1.4]: https://github.com/Christian-SC26/yabai/compare/v7.1.3...v7.1.4
[7.1.3]: https://github.com/Christian-SC26/yabai/compare/v7.1.2...v7.1.3
[7.1.2]: https://github.com/Christian-SC26/yabai/compare/v7.1.1...v7.1.2
[7.1.1]: https://github.com/Christian-SC26/yabai/compare/v7.1.0...v7.1.1
[7.1.0]: https://github.com/Christian-SC26/yabai/compare/v7.0.4...v7.1.0
[7.0.4]: https://github.com/Christian-SC26/yabai/compare/v7.0.3...v7.0.4
[7.0.3]: https://github.com/Christian-SC26/yabai/compare/v7.0.2...v7.0.3
[7.0.2]: https://github.com/Christian-SC26/yabai/compare/v7.0.1...v7.0.2
[7.0.1]: https://github.com/Christian-SC26/yabai/compare/v7.0.0...v7.0.1
[7.0.0]: https://github.com/Christian-SC26/yabai/compare/v6.0.15...v7.0.0
[6.0.15]: https://github.com/Christian-SC26/yabai/compare/v6.0.14...v6.0.15
[6.0.14]: https://github.com/Christian-SC26/yabai/compare/v6.0.13...v6.0.14
[6.0.13]: https://github.com/Christian-SC26/yabai/compare/v6.0.12...v6.0.13
[6.0.12]: https://github.com/Christian-SC26/yabai/compare/v6.0.11...v6.0.12
[6.0.11]: https://github.com/Christian-SC26/yabai/compare/v6.0.10...v6.0.11
[6.0.10]: https://github.com/Christian-SC26/yabai/compare/v6.0.9...v6.0.10
[6.0.9]: https://github.com/Christian-SC26/yabai/compare/v6.0.8...v6.0.9
[6.0.8]: https://github.com/Christian-SC26/yabai/compare/v6.0.7...v6.0.8
[6.0.7]: https://github.com/Christian-SC26/yabai/compare/v6.0.6...v6.0.7
[6.0.6]: https://github.com/Christian-SC26/yabai/compare/v6.0.5...v6.0.6
[6.0.5]: https://github.com/Christian-SC26/yabai/compare/v6.0.4...v6.0.5
[6.0.4]: https://github.com/Christian-SC26/yabai/compare/v6.0.3...v6.0.4
[6.0.3]: https://github.com/Christian-SC26/yabai/compare/v6.0.2...v6.0.3
[6.0.2]: https://github.com/Christian-SC26/yabai/compare/v6.0.1...v6.0.2
[6.0.1]: https://github.com/Christian-SC26/yabai/compare/v6.0.0...v6.0.1
[6.0.0]: https://github.com/Christian-SC26/yabai/compare/v5.0.9...v6.0.0
[5.0.9]: https://github.com/Christian-SC26/yabai/compare/v5.0.8...v5.0.9
[5.0.8]: https://github.com/Christian-SC26/yabai/compare/v5.0.7...v5.0.8
[5.0.7]: https://github.com/Christian-SC26/yabai/compare/v5.0.6...v5.0.7
[5.0.6]: https://github.com/Christian-SC26/yabai/compare/v5.0.5...v5.0.6
[5.0.5]: https://github.com/Christian-SC26/yabai/compare/v5.0.4...v5.0.5
[5.0.4]: https://github.com/Christian-SC26/yabai/compare/v5.0.3...v5.0.4
[5.0.3]: https://github.com/Christian-SC26/yabai/compare/v5.0.2...v5.0.3
[5.0.2]: https://github.com/Christian-SC26/yabai/compare/v5.0.1...v5.0.2
[5.0.1]: https://github.com/Christian-SC26/yabai/compare/v5.0.0...v5.0.1
[5.0.0]: https://github.com/Christian-SC26/yabai/compare/v4.0.4...v5.0.0
[4.0.4]: https://github.com/Christian-SC26/yabai/compare/v4.0.3...v4.0.4
[4.0.3]: https://github.com/Christian-SC26/yabai/compare/v4.0.2...v4.0.3
[4.0.2]: https://github.com/Christian-SC26/yabai/compare/v4.0.1...v4.0.2
[4.0.1]: https://github.com/Christian-SC26/yabai/compare/v4.0.0...v4.0.1
[4.0.0]: https://github.com/Christian-SC26/yabai/compare/v3.3.10...v4.0.0
[3.3.10]: https://github.com/Christian-SC26/yabai/compare/v3.3.9...v3.3.10
[3.3.9]: https://github.com/Christian-SC26/yabai/compare/v3.3.8...v3.3.9
[3.3.8]: https://github.com/Christian-SC26/yabai/compare/v3.3.7...v3.3.8
[3.3.7]: https://github.com/Christian-SC26/yabai/compare/v3.3.6...v3.3.7
[3.3.6]: https://github.com/Christian-SC26/yabai/compare/v3.3.5...v3.3.6
[3.3.5]: https://github.com/Christian-SC26/yabai/compare/v3.3.4...v3.3.5
[3.3.4]: https://github.com/Christian-SC26/yabai/compare/v3.3.3...v3.3.4
[3.3.3]: https://github.com/Christian-SC26/yabai/compare/v3.3.2...v3.3.3
[3.3.2]: https://github.com/Christian-SC26/yabai/compare/v3.3.1...v3.3.2
[3.3.1]: https://github.com/Christian-SC26/yabai/compare/v3.3.0...v3.3.1
[3.3.0]: https://github.com/Christian-SC26/yabai/compare/v3.2.1...v3.3.0
[3.2.1]: https://github.com/Christian-SC26/yabai/compare/v3.2.0...v3.2.1
[3.2.0]: https://github.com/Christian-SC26/yabai/compare/v3.1.2...v3.2.0
[3.1.2]: https://github.com/Christian-SC26/yabai/compare/v3.1.1...v3.1.2
[3.1.1]: https://github.com/Christian-SC26/yabai/compare/v3.1.0...v3.1.1
[3.1.0]: https://github.com/Christian-SC26/yabai/compare/v3.0.2...v3.1.0
[3.0.2]: https://github.com/Christian-SC26/yabai/compare/v3.0.1...v3.0.2
[3.0.1]: https://github.com/Christian-SC26/yabai/compare/v3.0.0...v3.0.1
[3.0.0]: https://github.com/Christian-SC26/yabai/compare/v2.4.3...v3.0.0
[2.4.3]: https://github.com/Christian-SC26/yabai/compare/v2.4.2...v2.4.3
[2.4.2]: https://github.com/Christian-SC26/yabai/compare/v2.4.1...v2.4.2
[2.4.1]: https://github.com/Christian-SC26/yabai/compare/v2.4.0...v2.4.1
[2.4.0]: https://github.com/Christian-SC26/yabai/compare/v2.3.0...v2.4.0
[2.3.0]: https://github.com/Christian-SC26/yabai/compare/v2.2.3...v2.3.0
[2.2.3]: https://github.com/Christian-SC26/yabai/compare/v2.2.2...v2.2.3
[2.2.2]: https://github.com/Christian-SC26/yabai/compare/v2.2.1...v2.2.2
[2.2.1]: https://github.com/Christian-SC26/yabai/compare/v2.2.0...v2.2.1
[2.2.0]: https://github.com/Christian-SC26/yabai/compare/v2.1.3...v2.2.0
[2.1.3]: https://github.com/Christian-SC26/yabai/compare/v2.1.2...v2.1.3
[2.1.2]: https://github.com/Christian-SC26/yabai/compare/v2.1.1...v2.1.2
[2.1.1]: https://github.com/Christian-SC26/yabai/compare/v2.1.0...v2.1.1
[2.1.0]: https://github.com/Christian-SC26/yabai/compare/v2.0.1...v2.1.0
[2.0.1]: https://github.com/Christian-SC26/yabai/compare/v2.0.0...v2.0.1
[2.0.0]: https://github.com/Christian-SC26/yabai/compare/v1.1.2...v2.0.0
[1.1.2]: https://github.com/Christian-SC26/yabai/compare/v1.1.1...v1.1.2
[1.1.1]: https://github.com/Christian-SC26/yabai/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/Christian-SC26/yabai/compare/v1.0.6...v1.1.0
[1.0.6]: https://github.com/Christian-SC26/yabai/compare/v1.0.5...v1.0.6
[1.0.5]: https://github.com/Christian-SC26/yabai/compare/v1.0.4...v1.0.5
[1.0.4]: https://github.com/Christian-SC26/yabai/compare/v1.0.3...v1.0.4
[1.0.3]: https://github.com/Christian-SC26/yabai/compare/v1.0.2...v1.0.3
[1.0.2]: https://github.com/Christian-SC26/yabai/compare/v1.0.1...v1.0.2
[1.0.1]: https://github.com/Christian-SC26/yabai/releases/tag/v1.0.1
