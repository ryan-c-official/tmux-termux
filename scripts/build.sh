#!/data/data/com.termux/files/usr/bin/bash
# build.sh — configure and build tmux-termux from source.
#
# The source lives in ./src (a clone of upstream tmux). This script does not
# patch anything yet: patches/ will be applied here once the first fork change
# lands, so builds stay reproducible from a clean clone.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/src"
PREFIX="${PREFIX:-$ROOT/inst}"

cd "$SRC"

if [[ ! -x ./configure || configure.ac -nt ./configure ]]; then
	echo "==> generating configure"
	sh autogen.sh
fi

echo "==> configuring (prefix: $PREFIX)"
./configure --prefix="$PREFIX"

echo "==> building"
make -j"$(nproc)"

echo
echo "built: $SRC/tmux"
"$SRC/tmux" -V
