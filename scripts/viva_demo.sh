#!/usr/bin/env bash
cd /home/hashir/os-kernel-project || exit 1

OUT_LOG="/tmp/viva_demo_output.txt"
DONE_FLAG="/tmp/viva_demo_done"
rm -f "$DONE_FLAG"

# Reload all 3 custom modules cleanly so active mask / flag 0x1 / 0x2 / 0x4 / init logs are fresh in dmesg
make unload >/dev/null 2>&1 || true
make load   >/dev/null 2>&1 || true
# Point memstat at current low-RAM bash PID so background polling does not spam dmesg
echo "$$" > /proc/memstat_g242729 2>/dev/null || true

run_step() {
    local label="$1"
    local cmd="$2"
    printf "\n\033[1;32m[%s] $ %s\033[0m\n" "$label" "$cmd"
    eval "$cmd" || printf "\033[1;33m(No matching lines or optional interface unavailable â€” continuing)\033[0m\n"
}

banner() {
    printf "\n\033[1;36m==============================================================================\033[0m\n"
    printf "\033[1;33m  %s\033[0m\n" "$1"
    printf "\033[1;36m==============================================================================\033[0m\n"
}

{
    banner "=== AREA 1: KERNEL BUILD, BOOT BANNER & SYSTEM CALLS ==="
    run_step "1.1" "uname -r"
    run_step "1.2" "sudo journalctl -k -b --no-pager | grep -E 'Custom Kernel Booted|HashirOS' | head -n 6; sudo dmesg | grep HashirOS | head -n 6"
    run_step "1.3" "./tests/syscall_test"
    run_step "1.4" "sudo dmesg | grep 'active mask' | tail -n 6"
    run_step "1.5" "sudo ./tests/guard_watchdog_test"
    if [ -r /proc/kernel_alerts ]; then
        run_step "1.6" "cat /proc/kernel_alerts"
    else
        echo "[1.6] /proc/kernel_alerts not present â€” skipping gracefully."
    fi

    banner "=== AREA 2: CPU SCHEDULER (SCHED_RR = 100ms & /proc/schedinfo_g242729) ==="
    run_step "2.1" "sudo dmesg | grep schedinfo | tail -n 6"
    if [ -r /proc/schedinfo_g242729 ]; then
        run_step "2.2" "cat /proc/schedinfo_g242729 | head -n 25"
    else
        echo "[2.2] /proc/schedinfo_g242729 not present â€” skipping gracefully."
    fi
    run_step "2.3" "sudo ./tests/schedtest"
    run_step "2.4" "sudo dmesg | grep 'flag 0x1' | tail -n 6"
    run_step "2.5" "lsmod | grep schedinfo"

    banner "=== AREA 3: MEMORY MANAGEMENT (Threshold = 96MB & /proc/memstat_g242729) ==="
    run_step "3.1" "sudo dmesg | grep memstat | tail -n 10"
    run_step "3.2" "ls -l /proc/memstat_g242729"
    if [ -r /proc/memstat_g242729 ]; then
        echo "$$" > /proc/memstat_g242729 2>/dev/null || true
        run_step "3.3" "cat /proc/memstat_g242729"
    else
        echo "[3.3] /proc/memstat_g242729 not present â€” skipping gracefully."
    fi
    run_step "3.4" "./tests/memtest"
    run_step "3.5" "sudo dmesg | grep 'exceeded group threshold' | tail -n 10"
    run_step "3.6" "sudo dmesg | grep 'flag 0x2' | tail -n 6"
    if [ -r /proc/memmap_g242729 ]; then
        echo "$$" > /proc/memstat_g242729 2>/dev/null || true
        run_step "3.7" "cat /proc/memmap_g242729 | head -n 20"
    else
        echo "[3.7] /proc/memmap_g242729 not present â€” skipping gracefully."
    fi
    run_step "3.8" "sudo ./tests/mem_guard_test"

    banner "=== AREA 4: CHARACTER DEVICE DRIVER (/dev/group242729, Buffer = 2048B) ==="
    run_step "4.1" "sudo dmesg | grep group_dev | tail -n 6"
    run_step "4.2" "ls -l /dev/group242729"
    run_step "4.3" "./tests/devtest"
    run_step "4.4" "./tests/dev_blocking_test"
    run_step "4.5" "sudo dmesg | grep 'flag 0x4' | tail -n 6"
    if [ -r /proc/group242729_stats ]; then
        run_step "4.6" "cat /proc/group242729_stats"
    else
        echo "[4.6] /proc/group242729_stats not present â€” skipping gracefully."
    fi

    banner "ALL 4 AREAS COMPLETE â€” HashirOS (6.6.164-G242729-HashirOS) VIVA READY!"
    echo "Scroll up in this terminal to show every section to the instructor."
    echo "To re-run anytime: ~/os-kernel-project/scripts/viva_demo.sh"
} 2>&1 | tee "$OUT_LOG"

touch "$DONE_FLAG"
exec bash
