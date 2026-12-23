# tmux-termux

A fork of [tmux](https://github.com/tmux/tmux) tuned for **Termux on Android**:
phone-sized status bars, tappable window tabs, real Android clipboard support,
and notifications through [Termux:API](https://github.com/termux/termux-api).

Upstream tmux is a desktop multiplexer. On a phone you get 65x29 usable cells,
a soft keyboard that covers the bottom third of the screen, no modifier keys,
and a finger instead of a mouse. This fork targets those constraints directly.

> **Status: early.** The fork builds and the status-bar work is verified.
> Notification, clipboard, and tall-tab features are in progress — see
> [ROADMAP.md](ROADMAP.md). Nothing here is production ready yet.

## Why a fork instead of just a `.tmux.conf`

Most of this *is* achievable in config, and this repo started that way. The
config-only approach hit hard limits:

- **Even tabs require an external process.** tmux pads the window list once, at
  its end — it never distributes space between tabs. Getting equal-width tabs
  today needs a `#()` helper spawned per tab per redraw. On a phone that is
  measurable and it flickers.
- **`#()` runs through `default-shell`.** If that is `fish`, bash-style
  `printf` padding silently produces wrong widths. A whole class of
  config hacks breaks depending on the user's shell.
- **Android clipboard is not OSC 52.** Termux support is partial, so yanks
  need a real fallback path.
- **Notifications have no way back in.** "Tap to jump to the tab that alerted"
  and approve/deny buttons need server-side state, not a shell wrapper.

## Features

### Working

- Builds cleanly on Termux aarch64 (tmux 3.8a base)

### In progress

- [ ] **Even, full-width window tabs** — computed in `status.c`, no helper
      process, no per-redraw `fork()`
- [ ] **Taller tab bar** — multi-row tappable tabs so a thumb can hit a window
      without aiming
- [ ] **Android clipboard** — `y` in copy mode lands in the system clipboard
      via a `termux-clipboard-set` fallback when OSC 52 is unavailable
- [ ] **Termux:API notifications** — alert/bell/bell-in-background raise a
      real notification; tapping focuses the exact window that fired it
- [ ] **Notification action buttons** — approve/deny wired to a pane command

### Design decisions

- **Not config-compatible with upstream by default.** New options like
  `status-tabs` and a taller default bar change behavior. A stock tmux will
  reject these options, so a tmux-termux `.tmux.conf` will not run unmodified
  on upstream tmux. Compatibility is a non-goal where it costs quality.
- **Requires `termux-api`** for notification and clipboard features. Without
  it those features degrade to no-ops rather than errors.

## Install

Not yet packaged. To build from source:

```sh
pkg install clang make autoconf automake bison pkg-config libevent libutf8proc
git clone https://github.com/ryan-c-official/tmux-termux
cd tmux-termux
./scripts/build.sh
```

`scripts/build.sh` configures and builds `src/`, producing `src/tmux`.

## Requirements

- Termux on Android (aarch64 tested)
- `termux-api` package **and** the Termux:API app installed
- The Termux:API app must be granted notification permission

## License

ISC, same as tmux. See [COPYING](COPYING). This is a downstream fork; upstream
copyright notices are preserved in `src/`. Not affiliated with the tmux
project.

Upstream tmux: <https://github.com/tmux/tmux>
