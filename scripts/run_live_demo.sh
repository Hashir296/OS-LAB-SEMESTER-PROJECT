#!/usr/bin/env bash
cd ~/os-kernel-project || exit 1

clear
echo "=================================================================="
echo "   HashirOS + KernelPulse — Live Kernel Customization Demo"
echo "   Student: M Hashir Hameed | Roll No / Group: 242729"
echo "=================================================================="
echo ""
echo "[1] Custom Kernel Release (uname -a):"
uname -a
echo ""
echo "[2] Kernel Boot Banner (dmesg):"
sudo dmesg | grep -E "HashirOS|G242729" | head -n 5
echo ""
echo "[3] Loaded Custom Kernel Modules (lsmod):"
lsmod | grep -E "^(schedinfo|memstat|group_dev) "
echo ""
echo "[4] Custom System Calls (454, 455, 456) — ./tests/syscall_test:"
./tests/syscall_test
echo ""
echo "[5] Nanosecond Syscall Timer — ./tests/syscall_timer_test:"
./tests/syscall_timer_test
echo ""
echo "[6] Character Device Driver (/dev/group242729) — ./tests/devtest:"
./tests/devtest
echo ""
echo "[7] Zero-Copy mmap vs read/write Benchmark — ./tests/dev_mmap_bench:"
./tests/dev_mmap_bench
echo ""
echo "[8] Memory Management (/proc/memstat_g242729) — ./tests/memtest:"
./tests/memtest
echo ""
echo "=================================================================="
echo "  ALL LIVE DEMOS EXECUTED ON 6.6.164-G242729-HashirOS!"
echo "  You can run any other test right here:"
echo "    ./tests/schedtest          (Scheduler nice + SCHED_RR 100ms)"
echo "    sudo ./tests/guard_watchdog_test  (Syscall Guard + Watchdog)"
echo "    sudo ./tests/mem_guard_test       (rwxp Map + Runtime Limit)"
echo "    ./tests/dev_blocking_test         (Blocking Read Wait Queue)"
echo "    make run-tests                    (Full 12-test suite)"
echo "=================================================================="
exec bash
