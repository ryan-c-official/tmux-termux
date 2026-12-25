#!/data/data/com.termux/files/usr/bin/bash
# install.sh — put the built tmux-termux binary on PATH.
#
# One-shot interactive installer. With no stock tmux on the machine it installs
# the fork as `tmux`. With stock tmux present it asks whether to replace it.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN="$ROOT/src/tmux"
PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
STOCK="$PREFIX/bin/tmux"
FORKDEST="$PREFIX/bin/tmux-termux"

if [[ ! -x "$BIN" ]]; then
	echo "no binary at $BIN — run scripts/build.sh first" >&2
	exit 1
fi

echo "Built binary: $("$BIN" -V)"

if [[ -x "$STOCK" ]]; then
	echo
	echo "A stock tmux already exists at $STOCK:"
	"$STOCK" -V 2>/dev/null || true
	echo
	echo "Replacing it means \`pkg upgrade\` will put stock tmux back the next"
	echo "time the termux package updates."
	echo
	read -r -p "Replace it with the fork? [y/N] " ans
	case "$ans" in
	[Yy]*)
		install -m 755 "$BIN" "$STOCK"
		echo "replaced: $STOCK"
		;;
	*)
		install -m 755 "$BIN" "$FORKDEST"
		echo "installed: $FORKDEST"
		echo
		echo "Stock tmux still owns \`tmux\`. To use the fork:"
		echo
		echo "  tmux-termux new-session -A -s main"
		echo
		echo "Or alias it in your shell, for example in fish:"
		echo
		echo "  function tmux; command tmux-termux \$argv; end"
		exit 0
		;;
	esac
else
	install -m 755 "$BIN" "$STOCK"
	echo "installed: $STOCK"
fi

cat <<EOF

Your existing tmux server keeps running the old binary until it is replaced.
Sessions live in that server, so switching closes them:

  tmux ls                  # see what you would lose
  tmux kill-server         # all sessions go
  tmux new-session -A -s main
EOF
