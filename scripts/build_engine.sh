#!/usr/bin/env bash
# Usage: build_engine.sh [debug|release] [project]   -> bin/engine (see build.sh)
"$(dirname "$0")/build.sh" engine "$@"
