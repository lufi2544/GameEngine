#!/usr/bin/env bash

# Usage: build_tests.sh [debug|release]   (default: debug)
# Builds bin/engine_tests from tests/engine_tests.cpp (its only translation unit), and the test games
# (bin/test_game_*.dylib, all from tests/game/test_game.cpp) that the tests load in place of game.dylib.
# Same compiler flags and frameworks as build.sh, so the tests compile the engine exactly like the game.
# With the editor (WITH_EDITOR=1), so its logic can be tested too. The macOS twin of build_tests.bat.

THIS_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$THIS_DIR/source"
TESTS_DIR="$THIS_DIR/tests"
PROJECT=projectphoenix # the game whose content and rules the tests read
BIN_DIR="$THIS_DIR/bin"
MAIN_FILE="$TESTS_DIR/engine_tests.cpp"
MAYORANA_DIR="$SRC_DIR/MayoranaFramework/source"
MAYORANA_REF="$SRC_DIR/mayorana-reflection/source"
FLAGS=MAYORANA
BINARY_NAME=engine_tests

MODE="${1:-debug}"

# The Mac's own CPU, whoever launches the script: an editor running under Rosetta (4coder is x86_64) would make clang
# build for x86_64, and its binaries would not mix with the ones built from a terminal (game.dylib would not load).
if [ "$(sysctl -n hw.optional.arm64 2> /dev/null)" = "1" ]; then
	ARCH="-arch arm64"
else
	ARCH="-arch x86_64"
fi
CXX="xcrun clang++ $ARCH"

# Keep in sync with build.sh.
CFLAGS="-std=c++17 -g -Wall -Wextra -ferror-limit=0"
CFLAGS="$CFLAGS -Wno-unused-parameter -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function"
CFLAGS="$CFLAGS -Wno-gnu-anonymous-struct -Wno-nested-anon-types -Wno-missing-field-initializers -Wno-writable-strings"
# doctest uses C++ exceptions and the C++ library: the tests link it (the engine does not).

if [ "$MODE" = "release" ]; then
	CFLAGS="$CFLAGS -O2 -DBUILD_RELEASE=1"
else
	CFLAGS="$CFLAGS -O0 -DBUILD_RELEASE=0"
fi

FRAMEWORKS="-framework Cocoa -framework Metal -framework QuartzCore -framework CoreText -framework CoreGraphics"

mkdir -p "$BIN_DIR"
cd "$BIN_DIR" || exit 1

# The real game too: the tests that read data/ know its components (game_module_data.h).
# First: it generates the reflection, which the rest needs.
"$THIS_DIR/scripts/build.sh" dll "$MODE" "$PROJECT" || exit 1

# test_game <name> <its define> -> test_game_<name>.dylib
test_game()
{
	$CXX -dynamiclib -o "test_game_$1.dylib" $CFLAGS -DWITH_CRT=1 $2 -I"$SRC_DIR" -I"$TESTS_DIR" -I"$MAYORANA_DIR" -I"$MAYORANA_REF" \
		"$TESTS_DIR/game/test_game.cpp" -D$FLAGS
}

echo "Building the test games..."
test_game a "-DTEST_GAME_CODE=1" || exit 1
test_game b "-DTEST_GAME_CODE=2" || exit 1
test_game move "-DTEST_GAME_MOVE" || exit 1
test_game animate "-DTEST_GAME_ANIMATE" || exit 1
test_game old "-DTEST_GAME_VERSION=1" || exit 1
test_game other_structs "-DTEST_GAME_OTHER_STRUCTS" || exit 1
test_game incomplete "-DTEST_GAME_INCOMPLETE" || exit 1
test_game components "-DTEST_GAME_COMPONENTS=1" || exit 1
test_game components_b "-DTEST_GAME_COMPONENTS=2" || exit 1
test_game modes "-DTEST_GAME_MODES" || exit 1
test_game overlay "-DTEST_GAME_OVERLAY" || exit 1
test_game widgets "-DTEST_GAME_WIDGETS" || exit 1
test_game travel "-DTEST_GAME_TRAVEL" || exit 1
test_game mirror "-DTEST_GAME_MIRROR" || exit 1

echo "Building tests $MODE..."
# Objective-C++: the engine's macOS layer (Cocoa, Metal) is in the same translation unit.
$CXX -x objective-c++ -o "$BINARY_NAME" $CFLAGS -DWITH_CRT=1 -I"$THIS_DIR/projects/$PROJECT/source" -I"$SRC_DIR" -I"$TESTS_DIR" -I"$MAYORANA_DIR" -I"$MAYORANA_REF" \
	"$MAIN_FILE" -D$FLAGS -DWITH_EDITOR=1 $FRAMEWORKS
exit $?
