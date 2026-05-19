#!/usr/bin/env bash
# Remove the build directory.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

if [[ -d build ]]; then
    rm -rf build
    echo "removed build/"
else
    echo "build/ already absent"
fi
