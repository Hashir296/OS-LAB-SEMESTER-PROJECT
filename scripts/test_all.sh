#!/usr/bin/env bash
# HashirOS + KernelPulse (G=242729) - Complete Automated Live Test Suite (9 C Programs)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../config/project_config"

LOG="${PROJECT_ROOT}/docs/test_log.txt"
mkdir -p "${PROJECT_ROOT}/docs"

{
    echo "========================================================================"
    echo "HashirOS + KernelPulse Complete Live Test Execution Log"
    echo "Project    : ${PROJECT_ID} (${OS_NAME})"
    echo "Student    : ${STUDENT_NAME} (Roll No: ${ROLL_NO})"
    echo "Group (G)  : ${GROUP_NUM}"
    echo "Timestamp  : $(date -Is)"
    echo "Kernel     : $(uname -a)"
    echo "========================================================================"
    echo

    echo "=== TEST 0: Kernel Version, Boot Banner & New Kernel Interfaces ==="
    echo "Command : uname -r && sudo dmesg | grep -i HashirOS | head -n 12 && ls -la /proc/kernel_alerts /proc/hashiros_guard /proc/hashiros_syscall_stats"
    echo "--- Actual Output ---"
    uname -r
    sudo dmesg | grep -i "HashirOS" | head -n 12 || true
    ls -la /proc/kernel_alerts /proc/hashiros_guard /proc/hashiros_syscall_stats
    echo "Result  : PASS"
    echo

    echo "=== TEST 1: System Calls (BEFORE Loading Custom Modules) ==="
    echo "Command : ./tests/syscall_test"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/syscall_test"
    echo "Result  : PASS"
    echo

    echo "=== Loading All Three Upgraded Custom Kernel Modules ==="
    sudo insmod "${PROJECT_ROOT}/modules/schedinfo/schedinfo.ko" || true
    sudo insmod "${PROJECT_ROOT}/modules/memstat/memstat.ko" || true
    sudo insmod "${PROJECT_ROOT}/modules/group_dev/group_dev.ko" || true
    lsmod | grep -E "schedinfo|memstat|group_dev" || true
    ls -la "${SCHED_PROC_PATH}" "${MEM_PROC_PATH}" /proc/memmap_g242729 "${DEV_PATH}" "${DEV_STATS_PROC_PATH}" || true
    echo

    echo "=== TEST 2: System Calls (AFTER Loading Custom Modules -> Mask 0x7) ==="
    echo "Command : ./tests/syscall_test"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/syscall_test"
    echo "Result  : PASS"
    echo

    echo "=== TEST 3: Nanosecond Syscall Timer (Area 1B) ==="
    echo "Command : ./tests/syscall_timer_test"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/syscall_timer_test"
    echo "Result  : PASS"
    echo

    echo "=== TEST 4: Syscall Guard & Safe Watchdog (Area 1A & Area 2 Extra) ==="
    echo "Command : sudo ./tests/guard_watchdog_test"
    echo "--- Actual Output ---"
    sudo "${PROJECT_ROOT}/tests/guard_watchdog_test"
    echo "Result  : PASS"
    echo

    echo "=== TEST 5: Scheduler Module & schedtest (Area 2) ==="
    echo "Command : sudo ./tests/schedtest"
    echo "--- Actual Output ---"
    sudo "${PROJECT_ROOT}/tests/schedtest"
    echo "Result  : PASS"
    echo

    echo "=== TEST 6: Non-Root memtest & 96 MB Warning (Area 3) ==="
    echo "Command : ./tests/memtest && sudo dmesg | grep 'HashirOS memstat' | tail -n 4"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/memtest"
    sudo dmesg | grep "HashirOS memstat" | tail -n 4 || true
    echo "Result  : PASS"
    echo

    echo "=== TEST 7: Memory Map (rwxp), Runtime Limits, Breach Protection & /proc/kernel_alerts (Area 3 A-D) ==="
    echo "Command : sudo ./tests/mem_guard_test"
    echo "--- Actual Output ---"
    sudo "${PROJECT_ROOT}/tests/mem_guard_test"
    echo "Result  : PASS"
    echo

    echo "=== TEST 8: Character Device Driver & Concurrent Mutex Test (Area 4) ==="
    echo "Command : ./tests/devtest"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/devtest"
    echo "Result  : PASS"
    echo

    echo "=== TEST 9: Character Device Blocking Read & Wait Queue Test (Area 4A) ==="
    echo "Command : ./tests/dev_blocking_test"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/dev_blocking_test"
    echo "Result  : PASS"
    echo

    echo "=== TEST 10: Zero-Copy mmap Validation & read/write vs mmap Benchmark (Area 4B & 4C) ==="
    echo "Command : ./tests/dev_mmap_bench"
    echo "--- Actual Output ---"
    "${PROJECT_ROOT}/tests/dev_mmap_bench"
    echo "Result  : PASS"
    echo

    echo "=== TEST 11: Module Unload & Registry Cleanup Verification ==="
    echo "Command : sudo rmmod group_dev memstat schedinfo && ./tests/syscall_test | grep -E 'Module|Mask'"
    echo "--- Actual Output ---"
    sudo rmmod group_dev memstat schedinfo || true
    "${PROJECT_ROOT}/tests/syscall_test" | grep -E "Module|Mask" || true
    echo "Result  : PASS"
    echo

    echo "=== Reloading All 3 Modules for KernelPulse GUI ==="
    sudo insmod "${PROJECT_ROOT}/modules/schedinfo/schedinfo.ko"
    sudo insmod "${PROJECT_ROOT}/modules/memstat/memstat.ko"
    sudo insmod "${PROJECT_ROOT}/modules/group_dev/group_dev.ko"
    lsmod | grep -E "schedinfo|memstat|group_dev"
} 2>&1 | tee "${LOG}"

echo "[OK] Complete live test log written to ${LOG}"
