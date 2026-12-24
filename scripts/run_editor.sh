#!/usr/bin/env bash
# The editor: opens the start level (bin/editor, build_editor.sh). Extra arguments go to the executable.
cd "$(dirname "$0")/../bin" || exit 1
./editor "$@"
