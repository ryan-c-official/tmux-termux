# Termux:API integration notes

Everything below was verified on the development device (Samsung S23,
Android 16, Termux aarch64) unless marked **unverified**.

## Setup gotchas

Order matters, and each of these fails silently rather than loudly.

1. **Install the package, not just the app.** The Termux:API *app* and the
   `termux-api` *package* are separate. With only the app, every `termux-*`
   command is missing.
2. **Grant the notification permission.** The first `termux-notification` call
   prompts Android for permission. Until it is granted, notifications are
   dropped with no error from the command. Expect to grant it once, on the
   first real notification.
3. **Notifications are per-server.** The action embeds the socket path of the
   tmux server that raised the alert. A notification fired from a test server
   cannot move a window in a different server, so test against the server you
   are actually attached to.
4. **The action cannot attach you.** `tmux attach` from a notification runs
   detached and cannot take over the screen. The useful half is
   `select-window`, which moves an already-attached client.

## The blocker nobody documents

The Termux:API **app** and the `termux-api` **package** are separate installs.
Having only the app installed means:

- `com.termux.api` shows up in `pm list packages`
- every `termux-*` command is missing
- `libexec/termux-api` (the bridge to the app) does not exist
- `dpkg -l termux-api` reports state `un`

Install the package with:

```sh
pkg install termux-api
```

This installs `libexec/termux-api` as a symlink to `termux-api-broadcast`,
which is the actual bridge. Without it nothing else works.

## Verified working

### Clipboard

```sh
termux-clipboard-set "text"
termux-clipboard-get   # returns "text"
```

Round-trip confirmed. This is the fallback for OSC 52 and is the basis for
making copy-mode yanks land in the Android clipboard.

### Notifications with action buttons

```sh
termux-notification \
  --id 9001 \
  --title "tmux" \
  --content "window 2 is waiting" \
  --button1 "Approve" --button1-action "tmux send-keys -t 0:2 y Enter" \
  --button2 "Deny"    --button2-action "tmux send-keys -t 0:2 n Enter" \
  --priority high
```

Confirmed: notification delivered, buttons rendered, `--button1-action` ran.

Key flags for the fork's use case:

| flag | use |
|---|---|
| `--id` | stable id so a repeat alert replaces rather than stacks |
| `--button1..3` + `--button[1-3]-action` | up to 3 actions; the action runs **unquoted shell** |
| `--on-delete` | fires when the notification is dismissed |
| `--priority` | `high` needed to surface while Backgrounded on some OEMs |
| `termux-notification-remove ID` | clear when the alert is handled |

## Security implications

`--buttonN-action` is executed by **bash**, not by the app, and it is not
escaped. Any implementation that builds these strings from window names or
pane content must quote carefully — a window named `x; rm -rf ~` becomes code
unless handled. Assume untrusted input everywhere.

A notification button that runs `tmux send-keys` can approve an agent prompt.
That is a real capability grant. It must be:

- opt-in per pane or per command, never on by default
- visible in the bar while armed
- unable to fire on a pane that has already moved on (check a token)

**Status: designed, not implemented.**

## Implemented in the fork

### Notifications (`alerts.c`)

`termux-notifications` (server option, default on) raises a notification from
`alerts_callback()` when a window alerts and a client is attached to its
session but is looking at a *different* window. Nothing fires when no client
is attached, because a tap would have nothing to switch.

- type is taken from the alert flags: Bell, No output, or Activity
- `--id tmux-<session>-<index>` so a repeat alert replaces rather than stacks
- `--priority high` so it surfaces while another app is in the foreground
- `--action` selects the window then attaches
- launched with `job_run(..., JOB_NOWAIT, ...)` so the server never blocks

Session and window names go through a local single-quote escaper before being
pasted into the command line, because a window named `x'; rm -rf ~; '` would
otherwise be executed. See the security note below.

Not yet done: approve/deny buttons. The capability grant is real and needs a
per-pane opt-in plus a guard against approving a prompt that has already moved
on, so it is deliberately left out of this cut.

### Clipboard

No C change was needed. tmux already fires the `pane-set-clipboard` hook and
adds the data to a paste buffer, so wiring Android is configuration:

```tmux
set -g set-clipboard on
set-hook -g pane-set-clipboard 'run-shell "tmux save-buffer - | termux-clipboard-set"'
```

Keep OSC 52 enabled as well for SSH sessions, where the local clipboard is
not the target.


- Whether `--buttonN-action` receives useful environment (it inherits the
  notification server's, not the session's — assume no `$TMUX`)
- Behaviour when several notifications share an `--id` set from different
  sessions
- Whether tapping the notification body (not a button) can run a command;
  `--on-click` is not in the documented flag set, so the fork may need
  `--on-delete` plus a helper, or a Termux:API app-side change (**unverified**)
