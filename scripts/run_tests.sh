#!/usr/bin/env bash

# Usage: run_tests.sh [category|suite ...] [doctest options]
#
#   run_tests.sh                 quick check: every suite except the slow tests, plus boot
#   run_tests.sh data            one category (or several: run_tests.sh data threading)
#   run_tests.sh serializer      one suite (any name that is not a category is taken as a suite)
#   run_tests.sh boot            only launches bin/engine and bin/editor: each has to render 30 frames, save a
#                                screenshot and exit with 0
#   run_tests.sh slow            only the slow tests (name ending in "(slow)")
#   run_tests.sh all             everything: every suite, the slow tests and boot (not performance)
#   run_tests.sh performance     only the performance tests: the real game in scenarios against its budgets (release build;
#                                never in the quick check nor in all). One: run_tests.sh performance -tc="perf: meshes"
#   run_tests.sh editor          the editor: also the scripts that use the real one, and a start with each kind of tab. Only here:
#                                never in the quick check nor in all (run it when the editor is touched)
#   run_tests.sh cook            the cook: makes the game to give (cook.sh), copies it to a folder nobody can write in and plays every level
#                                from there. Only here too (run it when the cook, or how files are read, is touched)
#   run_tests.sh data -s         options starting with - go to doctest as they are
#
# The project it uses is $PROJECT: the tests read its content. Returns 0 only if everything passed.
# The macOS twin of run_tests.bat.
#
# Categories: one line per category, the suites it runs (TEST_SUITE_BEGIN names). A new suite goes in one of them,
# here and in run_tests.bat.
CATEGORY_core=smoke,log,memory,subsystem,perf,math,light,string_table,platform,window,input,paths,project,project_selector,events,input_manager,actions,player_controller,player_start,gameplay_tags,camera_component,camera,debug_draw,picking,image_writer,image_reader,command_line,ui,assets,asset_file,addon,animation,widgets,perf_budget,config,game_assets,blueprint
CATEGORY_threading=trace,mailbox,actors,game_module,game_module_data,game_mode,component_manager
CATEGORY_data=text,reflection,serializer,level_file,level_change
# editor: the editor logic, with simulated mouse, keys and pick answers (engine_tests is built with the editor); and editor_live, the real
# editor following scripts (--script). That one only when asked: left out of the quick check and of all.
CATEGORY_editor=editor,editor_browser,asset_references,editor_menu,editor_tab,editor_text_import,editor_script,editor_live,telemetry,animation_tool,widget_tool,data_asset_inspector,blueprint_editor
# game: the game's rules (source/game/battle/...), compiled into engine_tests as they are.
CATEGORY_game=battle,dialog,quest,block24
# functional: launches the real game (bin/engine + game.dylib, build.sh) with levels and checks exit code and --dump.
CATEGORY_functional=functional
BOOT_IN_functional=1
# render: levels rendered on the GPU and compared with golden images (tests/data/render/macos/), plus boot.
CATEGORY_render=render
BOOT_IN_render=1
# performance: the performance tests (context/perf_budgets.md). Only when asked: left out of the quick check and of all.
CATEGORY_performance=performance
# cook: what is marked and the pack (cook, in all too), and the game cook.sh makes (cook_live, only when asked).
CATEGORY_cook=cook,cook_live

THIS_DIR="$(cd "$(dirname "$0")/.." && pwd)"
PROJECT=projectphoenix # TESTS_PROJECT (tests/tests_platform.h)

SUITES=""
DOCTEST_OPTIONS=()
B_ANY_SELECTION=0
B_ALL=0
B_SLOW_ONLY=0
B_BOOT=0
B_RUN_DOCTEST=0
B_PERF=0
B_EDITOR=0
B_COOK=0

for argument in "$@"; do
	category_variable="CATEGORY_$argument"
	boot_variable="BOOT_IN_$argument"
	if [ "${argument:0:1}" = "-" ]; then
		DOCTEST_OPTIONS+=("$argument")
	elif [ "$argument" = "all" ]; then
		B_ANY_SELECTION=1
		B_ALL=1
	elif [ "$argument" = "slow" ]; then
		B_ANY_SELECTION=1
		B_SLOW_ONLY=1
	elif [ "$argument" = "boot" ]; then
		B_ANY_SELECTION=1
		B_BOOT=1
	elif [ -n "${!category_variable}" ]; then
		if [ "$argument" = "performance" ]; then
			B_PERF=1
		fi
		if [ "$argument" = "editor" ]; then
			B_EDITOR=1
		fi
		if [ "$argument" = "cook" ]; then
			B_COOK=1
		fi
		B_ANY_SELECTION=1
		B_RUN_DOCTEST=1
		SUITES="$SUITES,${!category_variable}"
		if [ -n "${!boot_variable}" ]; then
			B_BOOT=1
		fi
	else
		B_ANY_SELECTION=1
		B_RUN_DOCTEST=1
		SUITES="$SUITES,$argument"
	fi
done

# No selection: the quick check.
if [ "$B_ANY_SELECTION" = "0" ]; then
	B_RUN_DOCTEST=1
	B_BOOT=1
fi

cd "$THIS_DIR/bin" || exit 1
TESTS_RESULT=0

# The game as it is given: cooked, and copied to another folder that cannot be written.
COOK_TEST_DIR="$THIS_DIR/cooked/macos_test"
remove_cook_copy()
{
	if [ -d "$COOK_TEST_DIR" ]; then
		chmod -R u+w "$COOK_TEST_DIR"
		rm -rf "$COOK_TEST_DIR"
	fi
}
if [ "$B_COOK" = "1" ]; then
	remove_cook_copy
	"$THIS_DIR/scripts/cook.sh" "$PROJECT" > "$THIS_DIR/bin/run_tests_cook.log" 2>&1 || { tail -n 20 "$THIS_DIR/bin/run_tests_cook.log"; echo "[run_tests] FAILED"; exit 1; }
	mkdir -p "$COOK_TEST_DIR" && ditto -x -k "$THIS_DIR"/cooked/macos/*.zip "$COOK_TEST_DIR" && chmod -R a-w "$COOK_TEST_DIR" || exit 1
fi

# The performance tests, and the ones that use the real editor, only when asked for.
LEFT_OUT=""
if [ "$B_PERF" = "0" ]; then
	LEFT_OUT="$LEFT_OUT,performance"
fi
if [ "$B_EDITOR" = "0" ]; then
	LEFT_OUT="$LEFT_OUT,editor_live"
fi
if [ "$B_COOK" = "0" ]; then
	LEFT_OUT="$LEFT_OUT,cook_live"
fi
LEFT_OUT_FILTER=()
if [ -n "$LEFT_OUT" ]; then
	LEFT_OUT_FILTER=("-tse=${LEFT_OUT:1}")
fi

# boot_one <engine|editor> [option value]: bin/<name> with the first level of $PROJECT, minimized and without taking the focus. Launches
# the game like a player would and checks it renders and quits cleanly. A crash gives a non zero exit code; a hang is killed
# after 30 seconds.
boot_one()
{
	local executable="$1"
	shift
	local shot="$THIS_DIR/bin/run_tests_boot_$executable.png"
	rm -f "$shot"
	"./$executable" --project "$PROJECT" "$@" --window minimized --log run_tests_boot.log --screenshot "$shot" --frames 30 > /dev/null 2>&1 &
	local pid=$!
	local waited=0
	while kill -0 "$pid" 2> /dev/null; do
		if [ "$waited" -ge 300 ]; then
			kill -9 "$pid" 2> /dev/null
			wait "$pid" 2> /dev/null
			echo "[boot] FAILED: $executable $* did not quit in 30 s"
			return 1
		fi
		sleep 0.1
		waited=$((waited + 1))
	done
	wait "$pid"
	local result=$?
	if [ "$result" != "0" ]; then
		echo "[boot] FAILED: $executable $* exit code $result"
		return 1
	fi
	if [ ! -f "$shot" ]; then
		echo "[boot] FAILED: $executable $* quit without writing the screenshot"
		return 1
	fi
	rm -f "$shot"
	echo "[boot] OK: $executable $* rendered 30 frames, saved a screenshot and quit"
	return 0
}

boot()
{
	boot_one engine || return 1
	boot_one editor || return 1
	# The performance overlay (F3) open, in both builds: it draws with the engine's UI.
	boot_one engine --perf on || return 1
	boot_one editor --perf on || return 1
	# The telemetry tool, in a window of its own.
	boot_one editor --tool telemetry || return 1
	# The list of the projects: what it is without one.
	boot_one editor --tool projects || return 1
	return 0
}

# The editor with an asset of each kind of tab.
boot_tabs()
{
	boot_one editor --asset ../data/actors/hero_kira.asset || return 1
	boot_one editor --asset ../data/animations/kira.asset || return 1
	boot_one editor --asset ../data/widgets/battle_hud.asset || return 1
	boot_one editor --asset ../data/dialogs/intro.asset || return 1
	boot_one editor --asset ../data/examples/blueprints/example_terminal.asset || return 1
	boot_one editor --asset ../data/meshes/drone.asset || return 1
	boot_one editor --asset ../data/textures/crab.asset || return 1
	return 0
}

if [ "$B_ALL" = "1" ]; then
	./engine_tests "${LEFT_OUT_FILTER[@]}" "${DOCTEST_OPTIONS[@]}" || TESTS_RESULT=1
	B_BOOT=1
else
	if [ "$B_RUN_DOCTEST" = "1" ]; then
		SUITE_FILTER=()
		if [ -n "$SUITES" ]; then
			SUITE_FILTER=("-ts=${SUITES:1}")
		fi
		./engine_tests "${SUITE_FILTER[@]}" "${LEFT_OUT_FILTER[@]}" "-tce=*(slow)" "${DOCTEST_OPTIONS[@]}" || TESTS_RESULT=1
	fi
	if [ "$B_SLOW_ONLY" = "1" ]; then
		./engine_tests "-tc=*(slow)" "${LEFT_OUT_FILTER[@]}" "${DOCTEST_OPTIONS[@]}" || TESTS_RESULT=1
	fi
fi

if [ "$B_BOOT" = "1" ]; then
	boot || TESTS_RESULT=1
fi
if [ "$B_EDITOR" = "1" ]; then
	boot_tabs || TESTS_RESULT=1
fi

if [ "$B_COOK" = "1" ]; then
	# Playing it did not change it: its signature still holds.
	codesign --verify --deep --strict "$COOK_TEST_DIR"/*.app || { echo "[cook] FAILED: something changed inside the .app"; TESTS_RESULT=1; }
	remove_cook_copy
fi

if [ "$TESTS_RESULT" = "0" ]; then
	echo "[run_tests] OK"
else
	echo "[run_tests] FAILED"
fi
exit $TESTS_RESULT
