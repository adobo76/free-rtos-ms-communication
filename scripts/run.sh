#!/usr/bin/env bash
# Build (if needed) and run the simulation. Forwards any arguments to ./build/sim.
# Press Ctrl-C to stop.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

"$repo_root/scripts/build.sh"

exec ./build/sim "$@"
