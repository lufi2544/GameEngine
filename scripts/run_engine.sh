#!/usr/bin/env bash
# Usage: run_engine.sh [debug|release] [options of the engine]   (default: debug)
# Builds the game and the engine without editor (bin/engine, build_engine.sh) and runs it. If it does not build, it does not run.
MODE=debug
if [ "$1" = "debug" ] || [ "$1" = "release" ]; then
	MODE="$1"
	shift
fi
"$(dirname "$0")/build_engine.sh" "$MODE" || exit 1
cd "$(dirname "$0")/../bin" || exit 1
./engine "$@"
