#!/usr/bin/env bash
# HashirOS + KernelPulse (G=242729)
# Generates verified group242729.patch (against pristine 6.6.164) and G242729_Linux_Project_FINAL.zip
# Preserves original G242729_Linux_Project.zip intact.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

FINAL_ZIP_NAME="G${GROUP_NUM}_Linux_Project_FINAL.zip"
PATCH_OUT="${PROJECT_ROOT}/kernel_patches/${PATCH_FILE}"
MOD_DIR="${PROJECT_ROOT}/kernel_patches/modified_files"
SUB_DIR="${PROJECT_ROOT}/final_submission"
STAGE_DIR="${SUB_DIR}/G${GROUP_NUM}_final_staging"
ZIP_OUT="${SUB_DIR}/${FINAL_ZIP_NAME}"

echo "=== [1/4] Exporting all 10 modified/added kernel source files ==="
rm -rf "${MOD_DIR}"
mkdir -p "${MOD_DIR}/init" "${MOD_DIR}/arch/x86/entry/syscalls" "${MOD_DIR}/include/linux/sched" "${MOD_DIR}/kernel"
for rel in Makefile init/main.c arch/x86/entry/syscalls/syscall_64.tbl \
           include/linux/syscalls.h include/linux/sched/rt.h \
           include/linux/hashiros_status.h kernel/Makefile kernel/fork.c \
           kernel/hashir_syscalls.c kernel/hashir_guard.c; do
    cp "${WORK_KERNEL_DIR}/${rel}" "${MOD_DIR}/${rel}"
done

echo "=== [2/4] Generating ${PATCH_OUT} against pristine Linux ${KERNEL_VERSION} ==="
TMP_CLEAN="/tmp/hashiros_patch_diff_tree"
rm -rf "${TMP_CLEAN}"
mkdir -p "${TMP_CLEAN}/a" "${TMP_CLEAN}/b"
for rel in Makefile init/main.c arch/x86/entry/syscalls/syscall_64.tbl \
           include/linux/syscalls.h include/linux/sched/rt.h \
           kernel/Makefile kernel/fork.c; do
    mkdir -p "${TMP_CLEAN}/a/$(dirname "${rel}")" "${TMP_CLEAN}/b/$(dirname "${rel}")"
    cp "${PRISTINE_KERNEL_DIR}/${rel}" "${TMP_CLEAN}/a/${rel}"
    cp "${WORK_KERNEL_DIR}/${rel}"     "${TMP_CLEAN}/b/${rel}"
done
for rel in include/linux/hashiros_status.h kernel/hashir_syscalls.c kernel/hashir_guard.c; do
    mkdir -p "${TMP_CLEAN}/b/$(dirname "${rel}")"
    cp "${WORK_KERNEL_DIR}/${rel}" "${TMP_CLEAN}/b/${rel}"
done

(cd "${TMP_CLEAN}" && diff -ruN a b > "${PATCH_OUT}" || [ $? -eq 1 ])
ls -lh "${PATCH_OUT}"

echo "=== [3/4] Dry-run verifying patch applies cleanly to pristine Linux ${KERNEL_VERSION} ==="
patch --dry-run -p1 -d "${PRISTINE_KERNEL_DIR}" < "${PATCH_OUT}"
rm -rf "${TMP_CLEAN}"
echo "[OK] Patch verified cleanly on all 10 files against pristine Linux ${KERNEL_VERSION}!"

# Sync updated patch & modified_files back to Windows shared folder
cp -v "${PATCH_OUT}" "${SHARED_PROJECT_DIR}/kernel_patches/${PATCH_FILE}"
rsync -av --delete "${MOD_DIR}/" "${SHARED_PROJECT_DIR}/kernel_patches/modified_files/"

echo "=== [4/4] Assembling final submission ZIP: ${ZIP_OUT} ==="
rm -rf "${STAGE_DIR}" "${ZIP_OUT}" "${ZIP_OUT}.sha256"
mkdir -p "${STAGE_DIR}/kernel_build" "${STAGE_DIR}/modules" "${STAGE_DIR}/tests" \
         "${STAGE_DIR}/config" "${STAGE_DIR}/scripts" "${STAGE_DIR}/docs" \
         "${STAGE_DIR}/kernel_patches" "${STAGE_DIR}/screenshots" "${STAGE_DIR}/gui"

cp "${PATCH_OUT}"                                      "${STAGE_DIR}/${PATCH_FILE}"
cp "${PATCH_OUT}"                                      "${STAGE_DIR}/kernel_patches/${PATCH_FILE}"
cp -r "${MOD_DIR}"                                     "${STAGE_DIR}/kernel_patches/modified_files"
cp "${WORK_KERNEL_DIR}/.config"                        "${STAGE_DIR}/kernel_build/.config"
cp "${WORK_KERNEL_DIR}/arch/x86/boot/bzImage"          "${STAGE_DIR}/kernel_build/bzImage-${KERNEL_RELEASE}"

for mod in schedinfo memstat group_dev; do
    mkdir -p "${STAGE_DIR}/modules/${mod}"
    cp "${PROJECT_ROOT}/modules/${mod}"/*.c "${STAGE_DIR}/modules/${mod}/"
    cp "${PROJECT_ROOT}/modules/${mod}/Makefile" "${STAGE_DIR}/modules/${mod}/"
    cp "${PROJECT_ROOT}/modules/${mod}/${mod}.ko" "${STAGE_DIR}/modules/${mod}/"
    [ -f "${PROJECT_ROOT}/modules/${mod}/group_dev_ioctl.h" ] && \
        cp "${PROJECT_ROOT}/modules/${mod}/group_dev_ioctl.h" "${STAGE_DIR}/modules/${mod}/"
done

cp "${PROJECT_ROOT}/tests"/*.c "${STAGE_DIR}/tests/"
for bin in syscall_test schedtest memtest devtest \
           syscall_timer_test guard_watchdog_test mem_guard_test \
           dev_blocking_test dev_mmap_bench; do
    [ -x "${PROJECT_ROOT}/tests/${bin}" ] && cp "${PROJECT_ROOT}/tests/${bin}" "${STAGE_DIR}/tests/"
done

cp "${PROJECT_ROOT}/gui/kernelpulse.py"                "${STAGE_DIR}/gui/kernelpulse.py"
cp "${PROJECT_ROOT}/gui/kernelpulse.py"                "${STAGE_DIR}/kernelpulse.py"
[ -f "${HOME}/Desktop/KernelPulse.desktop" ] && cp "${HOME}/Desktop/KernelPulse.desktop" "${STAGE_DIR}/gui/KernelPulse.desktop"

cp "${PROJECT_ROOT}/config"/*                          "${STAGE_DIR}/config/"
cp "${PROJECT_ROOT}/scripts"/*.sh                      "${STAGE_DIR}/scripts/"
cp "${PROJECT_ROOT}/scripts/generate_report.py"        "${STAGE_DIR}/scripts/"
cp "${PROJECT_ROOT}/Makefile"                          "${STAGE_DIR}/Makefile"
cp "${PROJECT_ROOT}/README.md"                         "${STAGE_DIR}/README.md"
cp "${PROJECT_ROOT}/${REPORT_PDF}"                     "${STAGE_DIR}/${REPORT_PDF}"

for f in BUILDLOG.md test_log.txt PROJECT_REPORT.md VIVA_PREPARATION.md ENVIRONMENT_SETUP.md mmap_benchmark.json; do
    [ -f "${PROJECT_ROOT}/docs/${f}" ] && cp "${PROJECT_ROOT}/docs/${f}" "${STAGE_DIR}/docs/"
done
rsync -a --exclude='.capture_done' "${PROJECT_ROOT}/screenshots/" "${STAGE_DIR}/screenshots/"

(cd "${STAGE_DIR}" && zip -r -9 "${ZIP_OUT}" .) >/dev/null
rm -rf "${STAGE_DIR}"

sha256sum "${ZIP_OUT}" | tee "${ZIP_OUT}.sha256"
unzip -t "${ZIP_OUT}" | tail -n 5

# Verify full kernel source tree is NOT inside ZIP
if unzip -l "${ZIP_OUT}" | grep -qE "linux-6\.6\.164/|drivers/|arch/arm"; then
    echo "[ERROR] Full Linux kernel source tree leaked into ZIP!"
    exit 1
fi
echo "[PASS] Confirmed: Full Linux source tree is NOT in ${FINAL_ZIP_NAME}."

cp -v "${ZIP_OUT}" "${HOME}/${FINAL_ZIP_NAME}"
cp -v "${ZIP_OUT}.sha256" "${HOME}/${FINAL_ZIP_NAME}.sha256"
mkdir -p "${SHARED_PROJECT_DIR}/final_submission"
cp -v "${ZIP_OUT}" "${SHARED_PROJECT_DIR}/final_submission/${FINAL_ZIP_NAME}"
cp -v "${ZIP_OUT}.sha256" "${SHARED_PROJECT_DIR}/final_submission/${FINAL_ZIP_NAME}.sha256"
ls -lh "${ZIP_OUT}"
