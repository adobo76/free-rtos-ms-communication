#!/usr/bin/env bash
# Configure (if needed) and build the FreeRTOS master/slave simulation.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

if [[ ! -f FreeRTOS-Kernel/CMakeLists.txt ]]; then
    echo "FreeRTOS-Kernel submodule is missing. Initializing..." >&2
    git submodule update --init
fi

if [[ ! -f build/CMakeCache.txt ]]; then
    cmake -S . -B build
fi

cmake --build build -j "$(nproc 2>/dev/null || echo 4)"
