#!/usr/bin/env bash
# HashirOS (G=242729) - Safe kernel installation script (NEVER auto-reboots)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

cd "${WORK_KERNEL_DIR}"
REL="$(make -s kernelrelease)"

echo "=================================================================="
echo "HashirOS Safe Kernel Installation"
echo "  Kernel Release : ${REL}"
echo "  Kernel Image   : ${WORK_KERNEL_DIR}/arch/x86/boot/bzImage"
echo "  Current Kernel : $(uname -r) (kept intact as GRUB recovery)"
echo "=================================================================="

if [ ! -f arch/x86/boot/bzImage ]; then
    echo "[ERROR] bzImage not found. Run 'make kernel' first."
    exit 1
fi

if [ "${1:-}" != "--confirmed" ]; then
    read -r -p "Confirm installing ${REL} (no automatic reboot)? [y/N]: " ans
    if [[ ! "${ans}" =~ ^[Yy]$ ]]; then
        echo "Installation cancelled."
        exit 0
    fi
fi

sudo make modules_install
sudo make install
sudo update-grub

echo "[OK] ${REL} installed to /boot and GRUB updated."
echo "[NOTE] Original Ubuntu kernel remains available in GRUB Advanced Options."
echo "[NOTE] System will NOT reboot automatically. Reboot manually when ready."
