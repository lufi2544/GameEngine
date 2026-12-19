#!/usr/bin/env bash
# The game in the engine without editor (bin/engine + bin/game.so, build_linux.sh engine). Extra arguments go to the executable.
cd "$(dirname "${BASH_SOURCE[0]}")/bin" || exit 1
exec ./engine "$@"
