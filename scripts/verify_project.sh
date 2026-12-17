#!/usr/bin/env bash
# HashirOS (G=242729) - Comprehensive Project Deliverable Verification
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

OK=0
MISS=0

check_file() {
    local label="$1"
    local path="$2"
    if [ -s "${path}" ]; then
        echo "[OK]      ${label}: ${path} ($(du -h "${path}" | awk '{print $1}'))"
        OK=$((OK + 1))
    else
        echo "[MISSING] ${label}: ${path}"
        MISS=$((MISS + 1))
    fi
}

echo "========================================================================"
echo "HashirOS Project Verification (G=${GROUP_NUM}, ${KERNEL_RELEASE})"
echo "========================================================================"
check_file "Central project_config"   "${PROJECT_ROOT}/config/project_config"
check_file "Central group_config.h"   "${PROJECT_ROOT}/config/group_config.h"
check_file "Kernel bzImage"           "${WORK_KERNEL_DIR}/arch/x86/boot/bzImage"
check_file "Kernel .config"           "${WORK_KERNEL_DIR}/.config"
check_file "schedinfo.ko"             "${PROJECT_ROOT}/modules/schedinfo/schedinfo.ko"
check_file "memstat.ko"               "${PROJECT_ROOT}/modules/memstat/memstat.ko"
check_file "group_dev.ko"             "${PROJECT_ROOT}/modules/group_dev/group_dev.ko"
check_file "syscall_test binary"      "${PROJECT_ROOT}/tests/syscall_test"
check_file "schedtest binary"         "${PROJECT_ROOT}/tests/schedtest"
check_file "memtest binary"           "${PROJECT_ROOT}/tests/memtest"
check_file "devtest binary"           "${PROJECT_ROOT}/tests/devtest"
check_file "Kernel Patch"             "${PROJECT_ROOT}/kernel_patches/${PATCH_FILE}"
check_file "BUILDLOG.md"              "${PROJECT_ROOT}/docs/BUILDLOG.md"
check_file "test_log.txt"             "${PROJECT_ROOT}/docs/test_log.txt"
check_file "VIVA_PREPARATION.md"      "${PROJECT_ROOT}/docs/VIVA_PREPARATION.md"
check_file "README.md"                "${PROJECT_ROOT}/README.md"
check_file "PDF Report"               "${PROJECT_ROOT}/${REPORT_PDF}"
check_file "Final Submission ZIP"     "${PROJECT_ROOT}/final_submission/${ZIP_FILE}"
echo "------------------------------------------------------------------------"
echo "Summary: ${OK} OK, ${MISS} MISSING"
echo "========================================================================"
