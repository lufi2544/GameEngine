#!/usr/bin/env bash

# Everything a Mac needs to build and run the engine (setup.command, in the project's folder, calls it). Each step only does what is
# missing, so it can be run again. The macOS twin of setup.ps1.
#   1. the C++ compiler, the macOS SDK and git: Apple's Command Line Tools, if there are none nor Xcode. First here: git comes with them;
#   2. the submodules (source/MayoranaFramework, source/mayorana-reflection), in the version the project asks for, by https: no SSH
#      key nor GitHub account. One with changes of its own (files, or commits not pushed) stays as it is;
#   3. builds everything, which is also the check that it works.
# Metal, its shader compiler and the rest the engine uses come with macOS.
# It downloads nothing by itself but the submodules: the tools are installed by macOS, from Apple.

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPOSITORY="https://github.com/lufi2544/GameEngine.git"
MACOS_MIN=14 # the same as cook.sh

step()
{
	printf '\n\033[36m[setup] %s\033[0m\n' "$1"
}

fail()
{
	printf '\n\033[31m[setup] FAILED: %s\033[0m\n' "$1"
	exit 1
}

# The compiler and the SDK, as the build finds them. xcode-select first: without tools, xcrun opens the installer's window by itself.
has_compiler()
{
	xcode-select -p > /dev/null 2>&1 && xcrun --find clang++ > /dev/null 2>&1 && xcrun --show-sdk-path > /dev/null 2>&1
}

# git, on the project. A submodule inside another, or a clone from before, can have an SSH address: here it goes by https.
project_git()
{
	git -C "$ROOT" -c "url.https://github.com/.insteadOf=git@github.com:" "$@" || fail "git $*"
}

has_submodules()
{
	[ -f "$ROOT/source/MayoranaFramework/source/mayorana.h" ] && [ -f "$ROOT/source/mayorana-reflection/source/mayorana-reflection.cpp" ]
}

# Each submodule in the version the project asks for. What is not there is brought; what is in another version is moved, unless that would
# touch someone's work.
update_submodules()
{
	local lines line state path
	lines="$(git -C "$ROOT" submodule status)" || fail "git submodule status"
	while IFS= read -r line; do
		# "-<commit> <path>" not there, "+<commit> <path> (<name>)" another version, "U..." a merge not finished, " ..." as it has to be.
		state="${line:0:1}"
		path="${line#* }"
		if [ -z "$line" ] || [ "$state" = " " ]; then
			continue
		fi
		path="${path% (*}"
		if [ "$state" != "-" ]; then
			if [ "$state" = "U" ] || [ -n "$(git -C "$ROOT/$path" status --porcelain)" ] ||
				[ -n "$(git -C "$ROOT/$path" rev-list HEAD --not --remotes)" ]; then
				printf '\033[33m%s is not in the version the project asks for, but it has changes of yours: left as it is\033[0m\n' "$path"
				continue
			fi
			echo "$path is in another version: moved to the one the project asks for"
		fi
		project_git submodule update --init --recursive -- "$path" < /dev/null
	done <<< "$lines"
}

if [ "$(sw_vers -productVersion | cut -d. -f1)" -lt "$MACOS_MIN" ]; then
	fail "the engine needs macOS $MACOS_MIN or later"
fi

step "C++ compiler, macOS SDK and git"
if ! has_compiler; then
	if xcode-select -p > /dev/null 2>&1; then
		# There are tools, but they do not run (the license of Xcode not accepted, half an update...): they say why.
		xcrun --find clang++
		fail "Apple's tools are in this Mac but they do not work (above)"
	fi
	echo "Not in this Mac: Apple's Command Line Tools. macOS opens a window to install them; it can take a while."
	xcode-select --install || fail "macOS did not open the installer of the Command Line Tools"
	printf 'When it says that they are installed, press Enter here... '
	read -r
	has_compiler || fail "the Command Line Tools are not installed: run setup.command again when they are"
fi
echo "OK: $(xcode-select -p)"

step "Submodules"
if [ ! -e "$ROOT/.git" ]; then
	# Downloaded as a .zip: made a repository, which knows the version of each submodule. The files stay as they are.
	project_git init --quiet
	project_git remote add origin "$REPOSITORY"
fi
if ! git -C "$ROOT" rev-parse --quiet --verify HEAD > /dev/null; then
	project_git fetch --quiet origin main
	project_git reset --quiet --mixed FETCH_HEAD
fi
update_submodules
has_submodules || fail "the submodules are not in source/"
echo "OK"

step "Building everything"
"$ROOT/scripts/build.sh" all debug || fail "it did not build (above)"

printf '\n\033[32m[setup] OK. The game: scripts/run_engine.sh   The editor: scripts/run_editor.sh\033[0m\n'
