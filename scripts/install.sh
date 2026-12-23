#!/data/data/com.termux/files/usr/bin/bash
# install.sh — put the built tmux-termux binary on PATH as `tmux-termux`.
#
# Deliberately does NOT overwrite /usr/bin/tmux. That file belongs to the
# termux package: overwriting it works until the next `pkg upgrade`, which
# silently puts stock tmux back. A separate name survives upgrades and lets
# you switch back by typing `tmux` instead.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN="$ROOT/src/tmux"
DEST="$PREFIX/bin/tmux-termux"

if [[ ! -x "$BIN" ]]; then
	echo "no binary at $BIN — run scripts/build.sh first" >&2
	exit 1
fi

install -m 755 "$BIN" "$DEST"
echo "installed: $DEST"
"$DEST" -V

cat <<EOF

Your existing tmux server keeps running the old binary until it is replaced.
Sessions live in that server, so switching closes them:

  tmux ls                            # see what you would lose
  tmux kill-server                   # all sessions go
  tmux-termux new-session -A -s main # start on the fork

Switch back any time by typing \`tmux\` instead.
EOF
