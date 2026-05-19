#!/usr/bin/env bash
# Build the sim (if needed) and run the pytest scenario suite.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

"$repo_root/scripts/build.sh"

if ! command -v pytest >/dev/null 2>&1; then
    echo "pytest not found. Install with: pip install pytest" >&2
    exit 1
fi

exec pytest tests/ "$@"
