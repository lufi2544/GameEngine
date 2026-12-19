#!/usr/bin/env bash
set -uo pipefail

# Usage: run_tests.sh [category|suite ...] [doctest options]      The twin of run_tests.bat:
#   run_tests.sh                 quick check: every suite except the slow tests, plus boot
#   run_tests.sh data            one category (or several: run_tests.sh data threading)
#   run_tests.sh serializer      one suite
#   run_tests.sh boot            only launches bin/engine and bin/editor: each has to render 30 frames, save a screenshot
#                                and exit with 0
#   run_tests.sh slow            only the slow tests (name ending in "(slow)")
#   run_tests.sh all             everything: every suite, the slow tests and boot
#   run_tests.sh data -s         options starting with - go to doctest as they are
#
# Runs from bin/ like the game, so ../data paths resolve the same way. Returns 0 only if everything asked for ran and
# passed: an executable that is missing, a suite nobody knows or no screen is a failure, never a test skipped.

# Keep in sync with run_tests.bat. A new suite goes in one of them.
declare -A CATEGORIES=(
	[core]=smoke,log,memory,math,light,string_table,platform,window,input,camera,debug_draw,picking,image_writer,image_reader,command_line,ui,assets,asset_file,addon,animation
	[threading]=trace,mailbox,actors,game_loader
	[data]=text,reflection,serializer,level_file,level_change
	[editor]=editor,telemetry,animation_tool
	[functional]=functional
	[render]=render
)
KNOWN_SUITES=",$(IFS=,; echo "${CATEGORIES[*]}"),"

SUITES=
OPTIONS=()
B_ANY=0
B_ALL=0
B_SLOW=0
B_BOOT=0
B_DOCTEST=0
for ARG in "$@"
do
	case "$ARG" in
		-*) OPTIONS+=("$ARG"); continue ;;
		all) B_ALL=1 ;;
		slow) B_SLOW=1 ;;
		boot) B_BOOT=1 ;;
		*)
			B_DOCTEST=1
			if [ -n "${CATEGORIES[$ARG]:-}" ]
			then
				SUITES="$SUITES,${CATEGORIES[$ARG]}"
				if [ "$ARG" = functional ] || [ "$ARG" = render ]
				then
					B_BOOT=1
				fi
			elif [[ "$KNOWN_SUITES" == *",$ARG,"* ]]
			then
				SUITES="$SUITES,$ARG"
			else
				# doctest would run 0 tests and call it a success.
				echo "[run_tests] FAILED: \"$ARG\" is not a category nor a suite" >&2
				exit 1
			fi
			;;
	esac
	B_ANY=1
done

# No selection: the quick check.
if [ "$B_ANY" = 0 ]
then
	B_DOCTEST=1
	B_BOOT=1
fi

cd "$(dirname "${BASH_SOURCE[0]}")/bin" || exit 1
RESULT=0

run_doctest()
{
	if [ ! -x ./engine_tests ]
	then
		echo "[run_tests] FAILED: bin/engine_tests does not exist (build_tests.sh)" >&2
		RESULT=1
		return
	fi
	./engine_tests "$@" ${OPTIONS[@]+"${OPTIONS[@]}"} || RESULT=1
}

# boot_one <engine|editor> [option value]: bin/<name> with the start level, like a player would launch it. A hang is
# killed after 30 seconds (exit code 124).
boot_one()
{
	local NAME="$1" SHOT="$PWD/run_tests_boot_$1.png" CODE=0
	shift
	if [ ! -x "./$NAME" ]
	then
		echo "[boot] FAILED: bin/$NAME does not exist (build_linux.sh)" >&2
		return 1
	fi
	rm -f "$SHOT"
	timeout -k 5 30 "./$NAME" "$@" --log run_tests_boot.log --screenshot "$SHOT" --frames 30 || CODE=$?
	if [ "$CODE" != 0 ]
	then
		echo "[boot] FAILED: $NAME $* exit code $CODE (124 = did not quit in 30 s)" >&2
		return 1
	fi
	if [ ! -f "$SHOT" ]
	then
		echo "[boot] FAILED: $NAME $* quit without writing the screenshot" >&2
		return 1
	fi
	rm -f "$SHOT"
	echo "[boot] OK: $NAME $* rendered 30 frames, saved a screenshot and quit"
}

boot()
{
	if [ -z "${DISPLAY:-}" ]
	then
		echo "[boot] FAILED: no screen (DISPLAY is empty). Without one: xvfb-run bash run_tests.sh ..." >&2
		return 1
	fi
	boot_one engine && boot_one editor && boot_one editor --tool telemetry && boot_one editor --tool animation
}

if [ "$B_ALL" = 1 ]
then
	run_doctest
	B_BOOT=1
else
	if [ "$B_DOCTEST" = 1 ]
	then
		if [ -n "$SUITES" ]
		then
			run_doctest "-ts=${SUITES#,}" "-tce=*(slow)"
		else
			run_doctest "-tce=*(slow)"
		fi
	fi
	if [ "$B_SLOW" = 1 ]
	then
		run_doctest "-tc=*(slow)"
	fi
fi
if [ "$B_BOOT" = 1 ]
then
	boot || RESULT=1
fi

if [ "$RESULT" = 0 ]
then
	echo "[run_tests] OK"
else
	echo "[run_tests] FAILED"
fi
exit "$RESULT"
