#!/usr/bin/env bash
# Usage: build_editor.sh [debug|release]   -> bin/editor (see build.sh)
"$(dirname "$0")/build.sh" editor "$@"
