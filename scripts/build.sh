#!/usr/bin/env bash

# Usage: build.sh [all|editor|engine|dll|cooked] [debug|release] [project]   (defaults: all, debug, projectphoenix; any order)
#   project: a folder of projects/, the game whose code is built. The editor and the engine are the same for all of them.
#   editor -> bin/editor (WITH_EDITOR=1): opens the level in the editor, Play to run the game.
#   engine -> bin/engine (WITH_EDITOR=0): runs the game, nothing of the editor compiled in.
#   dll    -> bin/<library>.dylib only: the project's code (projects/<project>/source/game/), which both executables load. Its name, the
#             library of its .project.
#   cooked -> bin/cooked/: engine to give to people: release, for the two kinds of Mac. The same code: that it is the cooked game it sees by
#             itself, by its game.pack (ContentIsCooked). cook.sh calls it and packs it.
#   all    -> everything but cooked (what the tests need, and what to build before a commit).
# editor and engine build the project's code too: without it they do not open it.
# build_editor.sh / build_engine.sh call this one: the flags live only here. The macOS twin of build.bat.

THIS_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$THIS_DIR/source"
TESTS_DIR="$THIS_DIR/tests"
BIN_DIR="$THIS_DIR/bin"
MAIN_FILE="$SRC_DIR/macos_main.mm"
MAYORANA_DIR="$SRC_DIR/MayoranaFramework/source"
MAYORANA_REF="$SRC_DIR/mayorana-reflection/source"
FLAGS=MAYORANA

TARGET=all
MODE=debug
PROJECT=projectphoenix
for argument in "$@"; do
	case "$argument" in
		all|editor|engine|dll|cooked) TARGET="$argument" ;;
		debug|release)         MODE="$argument" ;;
		*)
			if [ -z "$argument" ] || [ ! -d "$THIS_DIR/projects/$argument" ]; then
				echo "build.sh: unknown argument \"$argument\". Usage: build.sh [all|editor|engine|dll|cooked] [debug|release] [a folder of projects/]"
				exit 1
			fi
			PROJECT="$argument"
			;;
	esac
done

# What its code is called: between the quotes of the line of its .project.
PROJECT_DIR="$THIS_DIR/projects/$PROJECT"
LIBRARY="$(cat "$PROJECT_DIR"/*.project 2> /dev/null | sed -n 's/^[[:space:]]*library[[:space:]]*"\([A-Za-z0-9_-]*\)".*$/\1/p' | head -n 1)"
if [ -z "$LIBRARY" ]; then
	echo "build.sh: projects/$PROJECT has no .project that says its library"
	exit 1
fi

if [ "$TARGET" = "cooked" ]; then
	MODE=release
	BIN_DIR="$THIS_DIR/bin/cooked"
fi

# Apple's compiler: the one that knows the SDK and its frameworks (a clang from Homebrew may come first in the PATH).
# The Mac's own CPU, whoever launches the script: an editor running under Rosetta (4coder is x86_64) would make clang
# build for x86_64, and its binaries would not mix with the ones built from a terminal (game.dylib would not load).
if [ "$(sysctl -n hw.optional.arm64 2> /dev/null)" = "1" ]; then
	ARCH="-arch arm64"
else
	ARCH="-arch x86_64"
fi
if [ "$TARGET" = "cooked" ]; then
	# Any Mac, from this version on (cook.sh says the same in Info.plist).
	ARCH="-arch arm64 -arch x86_64 -mmacosx-version-min=14.0"
fi
CXX="xcrun clang++ $ARCH"

# Common flags: C++17, debug info always (also in release, to debug crashes), the warnings of MSVC's /W4.
CFLAGS="-std=c++17 -g -Wall -Wextra -ferror-limit=0"

# Warnings disabled on purpose (the same as build.bat's /wd):
#   unused-parameter, unused-variable, unused-but-set-variable   (callbacks, platform stubs, debug locals)
#   unused-function                                              (unity build: everything is static)
#   gnu-anonymous-struct, nested-anon-types                      (math types: nameless struct/union)
#   missing-field-initializers                                   (= {} and partial tables, like MSVC takes them)
#   writable-strings                                             (string literals passed as char*, MSVC does not warn)
CFLAGS="$CFLAGS -Wno-unused-parameter -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function"
CFLAGS="$CFLAGS -Wno-gnu-anonymous-struct -Wno-nested-anon-types -Wno-missing-field-initializers -Wno-writable-strings"

# No C++ library: no exceptions (of C++ nor of Objective-C), no RTTI, and libc++ is not linked (-nostdlib++), so a std:: by accident does not link.
# libSystem stays: on macOS it IS the operating system (there are no stable system calls without it), like kernel32.
# Statics inside functions are not guarded: that needs libc++abi, and the engine initializes them from one thread.
ENGINE_FLAGS="-fno-exceptions -fno-rtti -fno-threadsafe-statics"

if [ "$MODE" = "release" ]; then
	CFLAGS="$CFLAGS -O2 -DWITH_CRT=0 -DBUILD_RELEASE=1"
else
	CFLAGS="$CFLAGS -O0 -DWITH_CRT=1 -DBUILD_RELEASE=0"
fi

FRAMEWORKS="-framework Cocoa -framework Metal -framework QuartzCore -framework CoreText -framework CoreGraphics"

mkdir -p "$BIN_DIR"
cd "$BIN_DIR" || exit 1

# compile_dll -> <library>.dylib, from its own translation unit (the project's source/game/game_main.cpp).
# Hot reload (game_module.h): an engine running loads a copy of it, so the linker can write this one.
#   <library>.dylib.lock exists while it is written: the engine does not take a library the linker has not finished.
compile_dll()
{
	echo "Building $LIBRARY.dylib, the code of $PROJECT ($MODE)..."
	echo building > "$LIBRARY.dylib.lock"
	$CXX -dynamiclib -o "$LIBRARY.dylib" $CFLAGS $ENGINE_FLAGS -nostdlib++ -I"$PROJECT_DIR/source" -I"$SRC_DIR" -I"$MAYORANA_DIR" -I"$MAYORANA_REF" \
		"$PROJECT_DIR/source/game/game_main.cpp" -D$FLAGS
	local result=$?
	rm -f "$LIBRARY.dylib.lock"
	return $result
}

# compile <executable name> <WITH_EDITOR 0|1>
compile()
{
	echo "Building $1 ($MODE)..."
	$CXX -o "$1" $CFLAGS $ENGINE_FLAGS -nostdlib++ -I"$SRC_DIR" -I"$TESTS_DIR" -I"$MAYORANA_DIR" -I"$MAYORANA_REF" \
		-fno-objc-exceptions "$MAIN_FILE" -D$FLAGS -DWITH_EDITOR=$2 $FRAMEWORKS
}

# Type metadata for the reflection system, rebuilt every time so it never gets out of sync with the code. The engine's
# and the game's: game.dll needs its own too (its components, GameModuleData).
"$THIS_DIR/scripts/generate_reflection.sh" "$PROJECT" || exit 1

# The game's code first: the executables do not start without it.
compile_dll || exit 1
if [ "$TARGET" = "dll" ]; then
	exit 0
fi

if [ "$TARGET" = "cooked" ]; then
	compile engine 0 || exit 1
	exit 0
fi

if [ "$TARGET" != "engine" ]; then
	compile editor 1 || exit 1
fi
if [ "$TARGET" != "editor" ]; then
	compile engine 0 || exit 1
fi
exit 0
