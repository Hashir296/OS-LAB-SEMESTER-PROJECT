#!/usr/bin/env bash
# HashirOS (G=242729) - Download, verify, and extract official Linux 6.6.164 LTS source
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

mkdir -p "${KERNEL_SRC_BASE}"
cd "${KERNEL_SRC_BASE}"

echo "[1/4] Downloading sha256sums.asc and ${KERNEL_TARBALL} from kernel.org..."
wget -c "https://cdn.kernel.org/pub/linux/kernel/${KERNEL_MAJOR_DIR}/sha256sums.asc" -O sha256sums.asc
wget -c "${KERNEL_URL}" -O "${KERNEL_TARBALL}"

echo "[2/4] Verifying SHA256 checksum..."
grep " ${KERNEL_TARBALL}$" sha256sums.asc | sha256sum -c -

echo "[3/4] Extracting pristine copy to ${PRISTINE_KERNEL_DIR}..."
if [ ! -d "${PRISTINE_KERNEL_DIR}" ]; then
    tar -xf "${KERNEL_TARBALL}"
    mv "linux-${KERNEL_VERSION}" "${PRISTINE_KERNEL_DIR}"
fi

echo "[4/4] Extracting working copy to ${WORK_KERNEL_DIR}..."
if [ ! -d "${WORK_KERNEL_DIR}" ]; then
    tar -xf "${KERNEL_TARBALL}"
fi

echo "[OK] Pristine and working kernel source trees are ready."
