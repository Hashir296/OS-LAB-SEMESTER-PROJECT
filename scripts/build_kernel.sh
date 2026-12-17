#!/usr/bin/env bash
# HashirOS (G=242729) - Compile customized Linux 6.6.164-G242729-HashirOS kernel
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

cd "${WORK_KERNEL_DIR}"
echo "Building kernel release: $(make -s kernelrelease)"
make -j"$(nproc)" 2>&1 | tee "${PROJECT_ROOT}/docs/kernel_build_raw.log"
ls -lh arch/x86/boot/bzImage System.map Module.symvers
echo "[OK] Kernel build complete."
