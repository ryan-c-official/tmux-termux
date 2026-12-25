# tmux-termux

A fork of [tmux](https://github.com/tmux/tmux) tuned for **Termux on Android**:
phone-sized status bars, tappable window tabs, real Android clipboard support,
and notifications through [Termux:API](https://github.com/termux/termux-api).

Upstream tmux is a desktop multiplexer. On a phone you get 65x29 usable cells,
a soft keyboard that covers the bottom third of the screen, no modifier keys,
and a finger instead of a mouse. This fork targets those constraints directly.

> **Status: early, tagged `3.8a-termux`.** Status-bar work is verified on device
> and tagged. Clipboard and the notification tap path are implemented but not
> yet exercised end to end — see [ROADMAP.md](ROADMAP.md). Not production ready.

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
- **Even, full-width window tabs** (`status-tabs`) — computed in `status.c`,
  no helper process. Clickable.
- **Taller tab bar** (`status-tabs-height`, 1-5) — rows repeat row 0, so a tap
  anywhere in the block selects that window.
- **Tab label alignment** (`status-tabs-align`, `left`|`centre`|`right`, default
  `left`) — places each window label inside its equal-width tab. Padding stays
  inside the clickable `range=window` region.
- **Taller taps than the bar** (`status-tabs-touch-extra`, default 1) — a
  one-row bar is shorter than the 48dp touch target Android recommends, so a
  tap on the row just above it selects the tab at the same column. Nothing is
  drawn there.
- **Which row carries a multi-row strip** (`status-tabs-vertical`,
  `top`|`middle`|`bottom`, default `middle`).
- **Android notification on alert** (`termux-notifications`) — tap selects the
  window that alerted.

### In progress

- [ ] **Android clipboard** — `y` in copy mode lands in the system clipboard
      via a `termux-clipboard-set` fallback when OSC 52 is unavailable
- [ ] **Approve/deny notification buttons** — needs a per-pane opt-in and a
      guard against stale prompts

### Stock tmux cannot click tabs

Worth stating plainly, because it looks like a bug and is not one.

The even-tabs trick that works on stock tmux replaces the window list with a
helper's finished output. That output is plain text: it contains no
`range=window` regions, so tmux has nothing to click. Tabs render but cannot
be tapped.

Two config traps found while chasing this:

- A `#()` written inside a user option and pulled in with `#{E:@opt}` does
  **not** run. tmux draws the command text. It must be written literally in
  `status-format`.
- Nesting `#{E:...}` inside `#{E:...}` loses the call entirely.

Clicking tabs is a fork-only feature: the fork renders a real window list, so
the regions exist.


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
