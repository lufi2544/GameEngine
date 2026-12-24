#!/usr/bin/env bash

# Usage: setup.command   (a double click is enough; again, it only does what is missing. From a terminal: ./setup.command)
# Leaves a Mac with nothing installed ready to build and run the engine: scripts/setup.sh says how. The macOS twin of setup.bat.
# After it: scripts/run_engine.sh.

"$(cd "$(dirname "$0")" && pwd)/scripts/setup.sh"
