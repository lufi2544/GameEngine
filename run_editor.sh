#!/usr/bin/env bash
# The editor: opens the start level (bin/editor, build_linux.sh editor). Extra arguments go to the executable.
cd "$(dirname "${BASH_SOURCE[0]}")/bin" || exit 1
exec ./editor "$@"
