#!/usr/bin/env bash

# Generates the type metadata of everything marked MY_STRUCT / MY_ENUM, twice:
#   - source/generated/reflection_generated.h: the engine's (mayorana.h + every source/*.h);
#   - source/game/generated/game_reflection_generated.h: the game's (mayorana.h + math_lib.h + name.h + asset_types.h + every source/game/*.h and
#     source/game/*/*.h), which game.dll compiles and hands to the engine (GameModuleData, game_api.h). Its numbers are its own:
#     the engine puts its types after its own when it loads the DLL (game_module_data.h).
# Called by build.sh and build_tests.sh. Not meant to be run alone. Same steps as generate_reflection.bat:
#   1. Builds the reflection tool into bin/, against the engine's own MayoranaFramework (one framework version).
#   2. Runs it over each list of headers. Marking a type is enough, there is no list to update.
# Returns 1 on failure, so the caller stops the build.

THIS_DIR="$(cd "$(dirname "$0")" && pwd)"
SRC_DIR="$THIS_DIR/source"
BIN_DIR="$THIS_DIR/bin"
MAYORANA_DIR="$SRC_DIR/MayoranaFramework/source"
TOOL_DIR="$SRC_DIR/mayorana-reflection/source"
TOOL_EXE="$BIN_DIR/mayorana-reflection"
OUT_DIR="$SRC_DIR/generated"
OUT_FILE="$OUT_DIR/reflection_generated.h"
GAME_DIR="$SRC_DIR/game"
GAME_OUT_DIR="$GAME_DIR/generated"
GAME_OUT_FILE="$GAME_OUT_DIR/game_reflection_generated.h"

mkdir -p "$BIN_DIR" "$OUT_DIR" "$GAME_OUT_DIR"

# The Mac's own CPU, whoever launches the script: an editor running under Rosetta (4coder is x86_64) would make clang
# build for x86_64, and its binaries would not mix with the ones built from a terminal (game.dylib would not load).
if [ "$(sysctl -n hw.optional.arm64 2> /dev/null)" = "1" ]; then
	ARCH="-arch arm64"
else
	ARCH="-arch x86_64"
fi


# The tool is offline code (not the game) and still uses the C library, which mayorana.h no longer brings: -include brings it.
if ! xcrun clang++ $ARCH -std=c++17 -g -w -include stdio.h -include stdlib.h -include string.h -include assert.h \
	-I"$MAYORANA_DIR" -I"$TOOL_DIR" "$TOOL_DIR/mayorana-reflection.cpp" -DMAYORANA -o "$TOOL_EXE" \
	> "$BIN_DIR/mayorana-reflection-build.log" 2>&1
then
	cat "$BIN_DIR/mayorana-reflection-build.log"
	echo "Reflection: building the tool FAILED"
	exit 1
fi

HEADERS=("$MAYORANA_DIR/mayorana.h")
for header in "$SRC_DIR"/*.h; do
	HEADERS+=("$header")
done

if ! "$TOOL_EXE" -o "$OUT_FILE" "${HEADERS[@]}"; then
	echo "Reflection: generation FAILED"
	exit 1
fi

echo "Reflection: generated $OUT_FILE"

# The game's: the engine types it may use in its structs (vec3_t... with math_lib.h, name_t with name.h, soft_asset_t with asset_types.h), under the game's own numbers.
GAME_HEADERS=("$MAYORANA_DIR/mayorana.h" "$SRC_DIR/math_lib.h" "$SRC_DIR/name.h" "$SRC_DIR/asset_types.h")
for header in "$GAME_DIR"/*.h "$GAME_DIR"/*/*.h; do
	if [ -f "$header" ] && [ "$header" != "$GAME_OUT_FILE" ]; then
		GAME_HEADERS+=("$header")
	fi
done

if ! "$TOOL_EXE" -o "$GAME_OUT_FILE" "${GAME_HEADERS[@]}"; then
	echo "Reflection: generation of the game's FAILED"
	exit 1
fi

echo "Reflection: generated $GAME_OUT_FILE"
exit 0
