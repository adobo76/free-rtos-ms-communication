#!/usr/bin/env bash
# Remove build artifacts: ./build, all __pycache__ directories, and .pytest_cache.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

removed_any=0

if [[ -d build ]]; then
    rm -rf build
    echo "removed build/"
    removed_any=1
fi

if [[ -d .pytest_cache ]]; then
    rm -rf .pytest_cache
    echo "removed .pytest_cache/"
    removed_any=1
fi

# Recursively remove __pycache__ dirs. -prune on FreeRTOS-Kernel/ avoids
# descending into the submodule (defensive — the kernel has no Python).
while IFS= read -r -d '' dir; do
    rm -rf "$dir"
    echo "removed ${dir#./}"
    removed_any=1
done < <(find . -path ./FreeRTOS-Kernel -prune -o -type d -name __pycache__ -print0)

if [[ $removed_any -eq 0 ]]; then
    echo "nothing to clean"
fi
