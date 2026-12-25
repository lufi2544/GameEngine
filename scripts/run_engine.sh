#!/usr/bin/env bash
# Usage: run_engine.sh <project> [debug|release] [options of the engine]   (default: debug). The project: its folder in projects/ (projectphoenix)
# Builds the game and the engine without editor (bin/engine, build_engine.sh) and runs it. If it does not build, it does not run.
PROJECT="$1"
if [ -z "$PROJECT" ] || [ ! -d "$(dirname "$0")/../projects/$PROJECT" ]; then
	echo "[run_engine] FAILED: which project? run_engine.sh <its folder in projects/>"
	exit 1
fi
shift
MODE=debug
if [ "$1" = "debug" ] || [ "$1" = "release" ]; then
	MODE="$1"
	shift
fi
"$(dirname "$0")/build_engine.sh" "$MODE" "$PROJECT" || exit 1
cd "$(dirname "$0")/../bin" || exit 1
./engine --project "$PROJECT" "$@"
