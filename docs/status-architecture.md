# Status bar architecture (tmux 3.8a)

Notes for whoever implements `status-tabs`, including future me.

## How a status line is actually drawn

`status_redraw()` in `src/status.c`:

1. Gets `lines = status_line_size(c)` — from the session's `status` option.
2. Resizes an off-screen `struct screen` to `client_width x lines`.
3. For each row `i < lines`, fetches `status-format[i]` and expands it with
   `format_draw()` at `(0, i)`.

The key detail: **the window list is not drawn by C code at all.** It is a
chunk of the `status-format` string (`options-table.c`, the
`options_table_status_format_default[]` array):

```
#[list=on align=#{status-justify}]#[list=left-marker]<#[list=right-marker]>#[list=on]#{W: ... }
```

`#{W:...}` loops over windows; `#[range=window|N ...]` makes each entry a
clickable region. Everything else — separators, styles, padding — comes from
the format string.

## Consequence 1: even tabs need code, not config

`#[list=on align=left]` measures all entries, then pads **once** at the end of
the list. There is no per-entry width. Confirmed empirically: with 4 tabs of
16 cells the buffer gets `…16C` then a single trailing pad, not three pads
between entries.

**Implementation (fork):** `status-tabs` pads each window entry inside
`format_loop_windows()` in `format.c`, where the loop already has the window
count `n`. Each entry's expanded string is padded to

```
base  = client_width / n
rem   = client_width % n
want  = base + (1 if this tab is among the right-most rem tabs else 0)
```

Right-most tabs take the remainder so the strip stays flush at the right edge.
Padding happens **before** the entries are concatenated and handed to
`format_draw()`, so the drawn cells and the `range=window` click regions are
produced from the same widths — padding at draw time would look right but be
unclickable.

Long names are clipped with `format_trim_left()` (keeps the first N cells,
honours `#[...]` and wide characters via `utf8proc_wcwidth`/`wcwidth`) and the
result gets a trailing `…`. Note `format_trim_right()` is the *wrong* helper —
it strips from the left.

Nothing in `#{W:}` or `format_draw()` was changed; the existing list
machinery still lays the tabs out. Previously the same job needed a `#()`
helper spawned once per window per redraw (~105ms for 3 windows); doing it
here removes the subprocess entirely.

## Consequence 2: tall tabs need NO C changes

Verified empirically (see below): a taller bar is built with the existing
`status` / `status-format[i]` options. Each row renders the same window list
and each row records its own `range=window` entries, so a tap on either row
switches windows.

```
set -g status 2
set -g status-format[0] "#[align=left]#{W:...}"
set -g status-format[1] "#[align=left]#{W:...}"
```

Cost: 2 rows of a 29-row screen is ~7% of usable height, which matters with
the soft keyboard open. Make the height configurable, not a hard default.

### Measurement pitfall (cost me an hour)

Testing clicks with a fresh `tmux attach` per click gives **false offsets**:
the first click after attach can arrive during redraw and resolve against the
previous range table. Attach once, then send several clicks down the same
connection. With that done, plain `range=window|N` entries agree exactly on
both rows.

## Consequence 3: `#{W:...}` + `#()` is broken for padded tabs

Attempting even tabs *at the format level* — `#{W:#[range=window|N]#(...) ,}`
with the helper padding each name to `W` — does not work. Observed on 3
windows, 65 cols:

```
expected:  Alpha(21) | Beta(21) | Gamma(21)
actual:                Beta@8    Gamma@27      <- Alpha clipped off entirely
```

Two compounding problems:

1. `client_width` is **0** when the format is expanded with no attached
   client, so `W` collapses to 0 and every name is clipped to nothing.
2. Even with a client attached (`W` = 21 correctly), `#{W:...}` measures the
   entry *before* the `#()` output is known, so the list layout and the drawn
   text disagree — and `range=window` entries are recorded against the
   mis-measured layout, so **taps land on the wrong window**.

This is the decisive argument for doing the padding in `status.c` instead of a
format string: the range table and the drawn cells must be produced from the
same widths, and formats cannot guarantee that.

## Consequence 3: `x` coordinates are the hard part

Touch hits are resolved in `status_get_range()` / `tty.c` mouse handling by
converting the click to `(x, y)` and looking up which `range=` entry covers
it. If the fork changes entry widths, the region table must change with it —
padding applied only at draw time would make tabs *look* even but be
mis-clickable. Any `status-tabs` implementation must pad **before** the range
entries are recorded, or the bar will lie about where it is clickable.

That is the single most important correctness constraint in this feature.

## Where to change things

| change | file |
|---|---|
| per-entry width for window lists | `format.c` (`format_loop_windows`, `format_pad_status_tab`) |
| default formats (add `status-tabs`) | `options-table.c` |
| rows / height | `status.c`, `status_line_size()` |
| click region lookup | `status.c` (`status_get_range`) |
| alert → notification hook | `alerts.c` |

## Shipped

`status-tabs`, `status-tabs-height` and `status-tabs-align` are implemented as
described. Padding happens in `format_loop_windows()` before `format_draw()`
builds the ranges, which is what Consequence 3 requires. Left padding for
`status-tabs-align centre|right` is inserted after the leading `#[...]` run and
right padding before the trailing one, so both stay inside the `range=window`
region. `scripts/test-tabs-align.py` asserts label columns for all three
alignments.
