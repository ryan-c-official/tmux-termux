# Termux:API integration notes

Everything below was verified on the development device (Samsung S23,
Android 16, Termux aarch64) unless marked **unverified**.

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

## Unverified / open

- Whether `--buttonN-action` receives useful environment (it inherits the
  notification server's, not the session's — assume no `$TMUX`)
- Behaviour when several notifications share an `--id` set from different
  sessions
- Whether tapping the notification body (not a button) can run a command;
  `--on-click` is not in the documented flag set, so the fork may need
  `--on-delete` plus a helper, or a Termux:API app-side change (**unverified**)
