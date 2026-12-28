#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
BIN="$(mktemp /tmp/dsimedia-playlist-XXXXXX)"
trap 'rm -f "$BIN"' EXIT
${CC:-cc} -std=c11 -Wall -Wextra -Werror -pedantic src/playlist.c tests/test_playlist.c -o "$BIN"
"$BIN"
