#!/usr/bin/env bash
set -euo pipefail

# Generates source/generated/reflection_generated.h (type metadata of everything marked MY_STRUCT / MY_ENUM).
# The twin of generate_reflection.bat, called by build_linux.sh:
#   1. Builds the reflection tool into bin/, against the engine's own MayoranaFramework (one framework version).
#   2. Runs it over mayorana.h + every source/*.h. Marking a type is enough, there is no list to update.

THIS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$THIS_DIR/source"
BIN_DIR="$THIS_DIR/bin"
MAYORANA_DIR="$SRC_DIR/MayoranaFramework/source"
TOOL_DIR="$SRC_DIR/mayorana-reflection/source"
TOOL_EXE="$BIN_DIR/mayorana-reflection"
TOOL_LOG="$BIN_DIR/mayorana-reflection-build.log"
OUT_FILE="$SRC_DIR/generated/reflection_generated.h"

# The same order of headers on every PC: it decides the numbers of the types.
export LC_ALL=C

mkdir -p "$BIN_DIR" "$SRC_DIR/generated"

# The tool is offline code (not the game) and still uses the C library, which mayorana.h no longer brings: -include does.
if ! g++ -std=c++17 -g -fpermissive -w -include stdio.h -include stdlib.h -include string.h -include assert.h \
	"-I$MAYORANA_DIR" "-I$TOOL_DIR" "$TOOL_DIR/mayorana-reflection.cpp" -DMAYORANA -o "$TOOL_EXE" > "$TOOL_LOG" 2>&1
then
	cat "$TOOL_LOG" >&2
	echo "Reflection: building the tool FAILED" >&2
	exit 1
fi

if ! "$TOOL_EXE" -o "$OUT_FILE" "$MAYORANA_DIR/mayorana.h" "$SRC_DIR"/*.h
then
	echo "Reflection: generation FAILED" >&2
	exit 1
fi
echo "Reflection: generated $OUT_FILE"
