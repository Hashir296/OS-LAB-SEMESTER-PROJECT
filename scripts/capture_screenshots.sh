#!/usr/bin/env bash
# HashirOS (G=242729) - Genuine GUI Screenshot Helper (invoked only after user GUI confirmation)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

export DISPLAY="${DISPLAY:-:0}"

if ! command -v scrot >/dev/null 2>&1; then
    echo "[ERROR] scrot is not installed."
    exit 1
fi

SHOT_REL="${1:-}"
if [ -z "${SHOT_REL}" ]; then
    echo "Usage: $0 <relative_path_under_screenshots.png>"
    exit 1
fi

OUT="${PROJECT_ROOT}/screenshots/${SHOT_REL}"
mkdir -p "$(dirname "${OUT}")"
scrot -z "${OUT}"
ls -lh "${OUT}"
