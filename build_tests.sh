#!/usr/bin/env bash
# Usage: build_tests.sh [debug|release]   -> bin/engine_tests and bin/test_game_*.so (see build_linux.sh, which has the flags)
exec bash "$(dirname "${BASH_SOURCE[0]}")/build_linux.sh" tests "$@"
