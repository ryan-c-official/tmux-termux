# Roadmap

Ordered by dependency, not importance. Each item states what it actually costs,
because several of these look easier than they are.

## 1. Even, full-width window tabs (`status.c`) — DONE

**Problem.** tmux renders the window list left to right and pads the *remaining
space* once, at the end (`status.c`, the `list` handling in
`status_redraw()`). Equal tabs are impossible without either a `#()` helper
per tab or a fork.

**Change.** Add `status-tabs` (off/on) which pads each window entry to
`floor(client_width / window_count)` cells inside the render loop. Remainder
cells are distributed to the right-most entries so the bar is always exactly
full width.

**Done.** Implemented in `format.c` (`format_status_tab_width()`,
`format_pad_status_tab()`) and `options-table.c`. Settings are per session, so
a stock `tmux` ignores them. Label alignment inside a tab is
`status-tabs-align` (`left`/`centre`/`right`, default `left`).

**Removes.** The `#()` helper, its per-redraw process spawn, and the
shell-dependency bug entirely.

## 2. Taller tab bar — DONE

**Problem.** One row is ~24dp tall on a phone. Below the recommended 48dp
touch target, which is why the current selector is hard to hit.

**Change.** tmux already supports multiple status rows (`status N` +
`status-format[i]`). The work is making *window entries* span rows rather than
each row being an independent format. Approach: render the tab bar across
`status-tabs-height` rows, repeating the same tab cells per row, with a single
tap region per tab spanning all rows.

**Done.** `status-tabs-height` (1-5) repeats row 0 into the extra rows in
`status_redraw()`, so every row keeps the same tab cells and each tab stays
clickable across the whole block.

`status-tabs-vertical` (`top`/`middle`/`bottom`, default `middle`) decides
which row of that block carries the strip. Rows other than the strip row are
drawn blank with the bar colour, so the active tab's accent colour does *not*
span them — this is why the shipped config uses `status-tabs-height 1`.

`status-tabs-touch-extra` (0/1, default 1) is the alternative to a taller bar:
a tap on the row just above a one-row bar selects the tab at that column.
Nothing is drawn there. Implemented in `server-client.c`
(`server_client_check_mouse()`) by folding `y` into the bar row before the
range lookup.

## 3. Android clipboard

**Problem.** `set-clipboard` emits OSC 52. Termux supports it only in recent
versions and only when the terminal app opts in, so yanks silently fail.

**Change.** Detect the Termux environment; if OSC 52 is unavailable, pipe copy
mode's buffer to `termux-clipboard-set` on yank. Keep OSC 52 for remote/SSH
sessions, where the local clipboard is not the target.

## 4. Termux:API notifications — DONE (tap-to-jump included)

**Problem.** A background window's alert is invisible if you are in another
app. tmux's alerts are internal.

**Change.** Hook `alerts.c`. On bell / activity / silence, if the window is not
focusable by the user right now, call `termux-notification` with:

- title: session + window name
- content: the alerting line if available
- `--id`: stable per-window id so repeats replace rather than stack

**Done.** `termux-notifications` (server option, default on) in `alerts.c`.
The action runs `/proc/PID/exe -S <socket> select-window -t SESSION:INDEX`,
because the action runs under `dash -c` with no `$PATH` and no `$TMUX`. Only
`select-window` runs: an action has no terminal, so `attach` cannot work, and
an attached client is what makes the switch visible.

Not verified end to end yet — see #5.

**Requirement.** `termux-api` package *and* app. Both were missing on the
development device despite the app being "installed" — the package is a
separate install.

## 5. Notification tap: verify end to end

**Done in code.** The action already runs `select-window -t SESSION:INDEX` on
the attached client (see #4). What is missing is a written procedure and a
recorded run.

**Unverified.** Not exercised on the device yet. To test:

```sh
termux-notification --title test --content hello   # bridge works?
tmux new-window -d -n alerttest 'sleep 1; printf "\a"; sleep 30'
```

Stay on the current window; the hidden one should notify. Tap it and the
attached client should move. Log with `tmux kill-server` then `tmux -v` and
grep the server log for `termux notification` to confirm the command was built.

**Known constraint.** Only works against the server the client is attached to:
the action embeds that server's socket path.

## 6. Approve/deny buttons

**Problem.** An agent waiting for approval is the one case where the phone is
away from the keyboard.

**Change.** A notification carries up to 3 action buttons; each invokes
`tmux send-keys -t SESSION:INDEX:PANE` with a configured answer. Approvals are
opt-in per command and must not be able to approve something destructive
silently.

**Security note.** This grants a notification button the power to send keys to
a pane. Any implementation needs explicit opt-in and a visible indicator.

## Non-goals

- Windows / macOS portability of the Termux features
- Replacing the tmux config language
- Beating herdr on agent orchestration — this is a smaller, phone-first take
