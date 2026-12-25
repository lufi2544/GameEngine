#!/usr/bin/env bash
# Usage: run_editor.sh [project] [options of the editor]
# The editor (bin/editor, build_editor.sh) with this project, its folder in projects/ (run_editor.sh projectphoenix). Without one it shows them all.
cd "$(dirname "$0")/../bin" || exit 1
if [ -n "$1" ] && [ "${1:0:2}" != "--" ]; then
	PROJECT="$1"
	shift
	exec ./editor --project "$PROJECT" "$@"
fi
exec ./editor "$@"
