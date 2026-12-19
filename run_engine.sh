#!/usr/bin/env bash
# The game: bin/engine with the start level (build_engine.sh). Extra arguments go to the executable.
cd "$(dirname "$0")/bin" || exit 1
./engine "$@"
