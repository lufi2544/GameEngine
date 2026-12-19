#!/usr/bin/env bash
set -euo pipefail

# Usage: build_linux.sh [all|editor|engine|dll|tests] [debug|release]   (defaults: all, debug; any order)
#   editor -> bin/editor   (WITH_EDITOR=1): opens the level in the editor, Play to run the game.
#   engine -> bin/engine   (WITH_EDITOR=0): runs the game, nothing of the editor compiled in.
#   dll    -> bin/game.so  only: the game's code (source/game/), which both executables load.
#   all    -> the three of them (what the tests need, and what to build before a commit).
#   tests  -> bin/engine_tests and the test games (bin/test_game_*.so). build_tests.sh calls it.
# editor and engine build game.so too: without it they do not start.
# The Linux twin of build.bat (build.sh is the Mac's): the only place with compiler flags.

THIS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$THIS_DIR/source"
TESTS_DIR="$THIS_DIR/tests"
BIN_DIR="$THIS_DIR/bin"
MAYORANA_DIR="$SRC_DIR/MayoranaFramework/source"
MAYORANA_REF="$SRC_DIR/mayorana-reflection/source"
CXX=g++

TARGET=all
MODE=debug
for ARG in "$@"
do
	case "$ARG" in
		all|editor|engine|dll|tests) TARGET="$ARG" ;;
		debug|release) MODE="$ARG" ;;
		*)
			echo "build_linux.sh: unknown argument \"$ARG\". Usage: build_linux.sh [all|editor|engine|dll|tests] [debug|release]" >&2
			exit 1
			;;
	esac
done

INCLUDES=("-I$SRC_DIR" "-I$TESTS_DIR" "-I$MAYORANA_DIR" "-I$MAYORANA_REF")
# The system's FreeType (font_linux.cpp), only for the executables: game.so draws no text.
EXE_INCLUDES=(-isystem /usr/include/freetype2)
EXE_LIBS=(-lX11 -lGL -lfreetype -ldl -lpthread)

# Common flags: C++17, debug info always (also in release, to debug crashes).
#   -fno-strict-aliasing, -fwrapv   what MSVC does: memory read as another type, integers that wrap around.
#   -ffp-contract=off               a * b + c in two steps: the same floats as on Windows.
#   -fvisibility=hidden             a .so exports only what says GAME_EXPORT, like a DLL.
#   -fno-gnu-unique                 without it dlclose may keep the old game.so loaded: no hot reload.
#   -fpermissive                    MSVC takes (b ? "a" : "b") as a char*, g++ calls it an error: here, a warning.
CFLAGS=(-std=c++17 -g -DMAYORANA -fno-strict-aliasing -fwrapv -ffp-contract=off -fvisibility=hidden -fno-gnu-unique
        -fpermissive -Wall -Wextra)

# Warnings disabled on purpose: the ones build.bat disables too (parameters, locals and static functions not used), and
# three MSVC does not have at /W4: text as char* (no const here), {} with members left at 0, a case that goes on.
CFLAGS+=(-Wno-unused-parameter -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function
         -Wno-write-strings -Wno-missing-field-initializers -Wno-implicit-fallthrough)

# WITH_CRT=1 also in release: X11, OpenGL and dlopen need the C library, so it is in the process anyway. Our code must not
# call it except to reach the system: check_symbols looks at it in release.
CFLAGS+=(-DWITH_CRT=1)
if [ "$MODE" = release ]
then
	CFLAGS+=(-O2 -DBUILD_RELEASE=1 -fno-stack-protector -U_FORTIFY_SOURCE)
else
	CFLAGS+=(-O0 -DBUILD_RELEASE=0)
fi

# The game and the engine have no exceptions nor RTTI. The tests do: doctest uses them.
ENGINE_FLAGS=(-fno-exceptions -fno-rtti)

# What game.so may ask from outside: the system's write (console_write, of a failed assert), the copies the compiler makes on
# its own, and what the linker adds to every .so.
GAME_ALLOWED_SYMBOLS='^(write|memcpy|memset|memmove|__cxa_finalize|__gmon_start__|_ITM_(de)?registerTMCloneTable)$'

# What the executables may ask for: the libraries they are made with (OpenGL, GLX, X11, FreeType) by their prefix and, of the
# C library, what reaches the system, one by one, plus what the compiler and the linker add on their own. A new call is added
# here on purpose, never because the build stopped: malloc, printf or sin would mean that our code uses the C library.
EXE_ALLOWED_SYMBOLS='^('
EXE_ALLOWED_SYMBOLS+='gl[A-Z][A-Za-z0-9]*|X[A-Za-z]+|FT_[A-Za-z_]+'
EXE_ALLOWED_SYMBOLS+='|memcpy|memset|memmove|memcmp|__libc_start_main|__cxa_finalize|__gmon_start__|_ITM_(de)?registerTMCloneTable'
EXE_ALLOWED_SYMBOLS+='|open|close|read|write|lseek|fstat|fstatat|stat|access|rename|unlink|mkdir|fsync|ftruncate|futimens|flock|readlink|getdents64'
EXE_ALLOWED_SYMBOLS+='|fork|execvp|_exit|waitid|waitpid|pipe2|dup2|fcntl|chdir|setsid|getpid|gettid|setenv|mmap|__errno_location'
EXE_ALLOWED_SYMBOLS+='|clock_gettime|clock_nanosleep|localtime_r|dlopen|dlsym|dlclose|dlerror'
EXE_ALLOWED_SYMBOLS+='|pthread_(create|join|mutex_(init|lock|unlock)|cond_(init|wait|signal))'
EXE_ALLOWED_SYMBOLS+=')$'

# check_symbols <file> <regular expression of the allowed ones>
check_symbols()
{
	local SYMBOLS FORBIDDEN
	SYMBOLS="$(nm -D -P --undefined-only "$1" | cut -d ' ' -f 1 | sed 's/@.*//')"
	FORBIDDEN="$(grep -Ev "$2" <<< "$SYMBOLS" || true)"
	if [ -n "$FORBIDDEN" ]
	then
		echo "$1 calls what it must not (C library?):" $FORBIDDEN >&2
		return 1
	fi
}

# compile_so <output> <source> [flags]. -z defs: a function that is nowhere fails here, not when it is loaded.
compile_so()
{
	local OUTPUT="$1" SOURCE="$2"
	shift 2
	"$CXX" -shared -fPIC "${CFLAGS[@]}" "${ENGINE_FLAGS[@]}" "$@" "${INCLUDES[@]}" "$SOURCE" -Wl,-z,defs -o "$OUTPUT"
}

# game.so.lock exists while it is written: an engine running does not take a .so that is not finished (game_loader.h).
compile_game()
{
	echo "Building game.so ($MODE)..."
	trap 'rm -f "$BIN_DIR/game.so.lock"' EXIT
	echo building > game.so.lock
	compile_so game.so "$SRC_DIR/game/game_main.cpp"
	if [ "$MODE" = release ]
	then
		check_symbols game.so "$GAME_ALLOWED_SYMBOLS"
	fi
	rm -f game.so.lock
}

# compile_executable <name> <WITH_EDITOR 0|1>
compile_executable()
{
	echo "Building $1 ($MODE)..."
	"$CXX" "${CFLAGS[@]}" "${ENGINE_FLAGS[@]}" "-DWITH_EDITOR=$2" "${INCLUDES[@]}" "${EXE_INCLUDES[@]}" "$SRC_DIR/linux_main.cpp" \
		"${EXE_LIBS[@]}" -o "$1"
	if [ "$MODE" = release ]
	then
		check_symbols "$1" "$EXE_ALLOWED_SYMBOLS"
	fi
}

# With the editor (WITH_EDITOR=1), so its logic can be tested too.
compile_tests()
{
	echo "Building the test games ($MODE)..."
	local GAME="$TESTS_DIR/game/test_game.cpp"
	compile_so test_game_a.so "$GAME" -DTEST_GAME_CODE=1
	compile_so test_game_b.so "$GAME" -DTEST_GAME_CODE=2
	compile_so test_game_move.so "$GAME" -DTEST_GAME_MOVE
	compile_so test_game_animate.so "$GAME" -DTEST_GAME_ANIMATE
	compile_so test_game_old.so "$GAME" -DTEST_GAME_VERSION=1
	compile_so test_game_other_structs.so "$GAME" -DTEST_GAME_OTHER_STRUCTS
	compile_so test_game_incomplete.so "$GAME" -DTEST_GAME_INCOMPLETE

	echo "Building engine_tests ($MODE)..."
	# The old one goes first: if this fails, run_tests.sh must not pass with the tests of another day.
	rm -f engine_tests
	"$CXX" "${CFLAGS[@]}" -DWITH_EDITOR=1 "${INCLUDES[@]}" "${EXE_INCLUDES[@]}" "$TESTS_DIR/engine_tests.cpp" \
		"${EXE_LIBS[@]}" -o engine_tests
}

mkdir -p "$BIN_DIR"
cd "$BIN_DIR"

if [ "$TARGET" = tests ]
then
	bash "$THIS_DIR/generate_reflection.sh"
	compile_tests
	exit 0
fi

# The game's code first: it does not need the reflection, and the executables do not start without it.
compile_game
if [ "$TARGET" = dll ]
then
	exit 0
fi

# Once for both executables: the same headers.
bash "$THIS_DIR/generate_reflection.sh"
if [ "$TARGET" != engine ]
then
	compile_executable editor 1
fi
if [ "$TARGET" != editor ]
then
	compile_executable engine 0
fi
