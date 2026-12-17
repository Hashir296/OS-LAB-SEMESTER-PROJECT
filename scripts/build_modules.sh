#!/usr/bin/env bash
# HashirOS (G=242729) - Compile all three custom kernel modules against customized kernel tree
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

for mod in schedinfo memstat group_dev; do
    echo "=== Building module: ${mod} ==="
    make -C "${PROJECT_ROOT}/modules/${mod}" KDIR="${WORK_KERNEL_DIR}" clean all
    modinfo "${PROJECT_ROOT}/modules/${mod}/${mod}.ko" | grep -E "^(filename|vermagic|description|license):"
done
echo "[OK] All 3 custom kernel modules compiled cleanly."
