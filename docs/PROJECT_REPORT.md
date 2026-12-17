# HashirOS — Operating Systems Final Project Technical Report

**Project Title:** Design, Customization and Recompilation of the Linux Kernel, an Open-Source Operating System  
**University:** Air University Islamabad  
**Instructor:** Mustabshera Fatima  
**Student Name:** M Hashir Hameed  
**Roll Number:** 242729  
**Group Number (G):** 242729 (Individual Implementation)  
**Custom OS Name:** HashirOS (`6.6.164-G242729-HashirOS`)  
**GitHub Repository:** https://github.com/Hashir296/OS-LAB-SEMESTER-PROJECT  

---

## 1. Abstract
This report documents the end-to-end design, customization, compilation, deployment, and live verification of **HashirOS**, a customized Linux **6.6.164 LTS** (`x86_64`) kernel built on Ubuntu 22.04.5 LTS for Group `G = 242729`. All four mandatory assignment areas were implemented in C and verified live on the booted kernel: (1) custom release identity (`-G242729-HashirOS`), early boot banner, atomic live module status registry, and three custom system calls (`454`, `455`, `456`); (2) group-specific `SCHED_RR` time slice (`100 ms`), `/proc/schedinfo_g242729` scheduler module, and separate CFS vs `SCHED_RR` benchmarking; (3) `/proc/memstat_g242729` (mode `0666`) memory monitoring module with Maple Tree VMA inspection and `96 MB` `KERN_WARNING` alerting; and (4) `/dev/group242729` synchronized character device driver with a `2048`-byte buffer, mutex protection, IOCTL commands (`GROUP_IOC_CLEAR`, `GROUP_IOC_GET_COUNT`), optional wait-queue blocking reads, and `/proc/group242729_stats`.

## 2. Introduction & Problem Statement
Modern general-purpose operating systems hide low-level scheduling, virtual memory, system call dispatch, and character I/O behind userspace abstractions. This project bridges OS theory and real kernel engineering by modifying the official upstream Linux 6.6.164 LTS source tree directly, preserving a pristine reference copy for patch verification, building loadable kernel modules against the customized kernel ABI, and validating every subsystem through automated C test harnesses.

## 3. Objectives
- Customize kernel release version (`EXTRAVERSION`) and early `printk` boot banner.
- Implement three safe x86_64 system calls backed by a concurrency-safe atomic module registry.
- Customize the real-time round-robin time slice (`RR_TIMESLICE`) and expose live process scheduler metrics via `/proc`.
- Implement non-root-accessible memory telemetry and threshold alerting without killing processes.
- Implement a mutex-synchronized character device driver supporting `open`, `release`, `read`, `write`, `llseek`, and `unlocked_ioctl`.
- Produce reproducible automation scripts, clean unified patch (`group242729.patch`), genuine test logs, genuine screenshots, viva guide, PDF report, and verified submission ZIP.

## 4. Development Environment & Linux Kernel Architecture
- **Host / Hypervisor:** Windows 10 Pro running VMware Workstation 17 (all VM disks, ISOs, and builds kept strictly on `D:\`).
- **Guest OS:** Ubuntu 22.04.5 LTS (`jammy`), 4 vCPUs, 4096 MB RAM, 3.8 GiB swap, 36 GB thin-provisioned VMDK, XFCE4 + LightDM desktop.
- **Toolchain:** GCC 11.4.0, GNU Make 4.3, Bison 3.8.2, Flex 2.6.4, `dwarves` (`pahole v1.25`), Python 3.10.12, ReportLab 3.6.8.
- **Linux Architecture Touched:** Early boot (`init/main.c`), x86_64 syscall dispatch (`arch/x86/entry/syscalls/syscall_64.tbl`, `kernel/hashir_syscalls.c`), RT scheduler (`include/linux/sched/rt.h`), `procfs` + `seq_file`, Virtual Memory (`mm_struct`, `mmap_read_lock`, Maple Tree `VMA_ITERATOR`), and Character Device (`cdev`, `class_create`, `mutex`, `wait_queue_head_t`).

## 5. Group-Specific Customizations (`G = 242729`)
- Kernel release suffix: `-G242729-HashirOS` → `6.6.164-G242729-HashirOS`
- Boot banner: `=== HashirOS Custom Kernel Booted | G=242729 | Student: M Hashir Hameed | Roll No=242729 ===`
- `SCHED_RR` time slice: `((242729 % 4) + 1) * 50 ms` = **100 ms** (`25` jiffies @ `HZ = 250`)
- Memory threshold: `64 + 8 * (242729 % 5) MB` = **96 MB**
- Character device: `/dev/group242729`, buffer `((242729 % 4) + 1) * 1024` = **2048 bytes (2 KB)**
- `/proc` entries: `/proc/schedinfo_g242729` (`0444`), `/proc/memstat_g242729` (`0666`), `/proc/group242729_stats` (`0444`)

## 6. Design of Areas 1–4
- **Area 1 (Syscalls 454, 455, 456 & Live Module Registry):** Implemented in `include/linux/hashiros_status.h` and `kernel/hashir_syscalls.c` using `SYSCALL_DEFINE1`/`SYSCALL_DEFINE2`, `access_ok()`, `copy_to_user()`, `ktime_get_boottime_ts64()`, `find_vpid()`, `get_task_mm()`, `mmap_read_lock()`, and `atomic_t` (`atomic_or` / `atomic_andnot`).
- **Area 2 (Process Scheduler):** `RR_TIMESLICE` customized in `include/linux/sched/rt.h`; `modules/schedinfo/schedinfo.c` exposes `/proc/schedinfo_g242729` with RCU-safe task iteration and optional runtime policy/nice filters; `tests/schedtest.c` runs separate CFS nice and `SCHED_RR` priority experiments pinned to CPU 0.
- **Area 3 (Memory Management):** `modules/memstat/memstat.c` exposes `/proc/memstat_g242729` with `0666` permissions specifically for non-root PID selection (strictly validated with `kstrtoint()` and task lookup), reports system RAM and target process VSZ/RSS/VMAs/page faults, and emits `KERN_WARNING` above `96 MB` without killing processes.
- **Area 4 (Character Device Driver):** `modules/group_dev/group_dev.c` registers `/dev/group242729` (`0666`), allocates a 2048-byte buffer via `kzalloc`, synchronizes all I/O with `dev_mutex` (supporting atomic `O_APPEND` concurrent writes), implements `GROUP_IOC_CLEAR` & `GROUP_IOC_GET_COUNT`, optional wait-queue blocking reads, and `/proc/group242729_stats`.

## 7. Build, Verification & Live Test Results
All components compiled with 0 errors and 0 warnings (`6.6.164-G242729-HashirOS` built in ~20 min; `bzImage` = 12 MB; 3 `.ko` modules with 0 unresolved symbols; 4 C tests with `-Wall -Wextra -O2 -pthread`). Live test execution on booted `6.6.164-G242729-HashirOS` recorded in `docs/test_log.txt`:
- **Boot & Banner:** `PASS` (`uname -r` = `6.6.164-G242729-HashirOS`, banner visible at timestamp `0.000000` in `dmesg`).
- **Syscalls & Live Registry:** `PASS` (`11/11` tests before and after `insmod`; registry transitioned cleanly `0x0` → `0x7` → `0x0`; live `HZ=250`, live uptime verified; `EINVAL`, `EFAULT`, `ESRCH` verified).
- **Scheduler (`schedinfo` + `schedtest`):** `PASS` (CFS nice 0/5/15 = `73.32% / 23.99% / 2.70%`; `SCHED_RR` equal prio 20 = `31.11% / 34.38% / 34.51%`; `SCHED_RR` distinct prio 10/30/50 = `0.01% / 0.01% / 99.98%`).
- **Memory (`memstat` + non-root `memtest`):** `PASS` (`UID=1000` wrote PID to `/proc/memstat_g242729`; RSS grew to `129 MB` with `32,853` minor faults and `24` VMAs; `KERN_WARNING` confirmed in `dmesg`).
- **Device Driver (`group_dev` + `devtest`):** `PASS` (`9/9` checks; 2048 B cap & `-ENOSPC`, IOCTL clear/count, 2 concurrent forked writers with `0` corrupted records across `80` 16-byte records).

## 8. Problems Faced & Real Fixes
1. **Ubuntu DWARF5 Debug Bloat:** Stock `.config` kept `CONFIG_DEBUG_INFO_DWARF5=y`, overriding `DEBUG_INFO_NONE`. Disabled all DWARF/BTF options explicitly and enabled `CONFIG_DEBUG_INFO_NONE=y`, keeping the compiled tree to 2.4 GB.
2. **Macro Redefinition Warning:** `HASHIROS_GROUP_NUM` triggered a redefinition warning between `include/linux/sched/rt.h` and `include/linux/hashiros_status.h`. Guarded with `#ifndef` and unified to `242729U` for 0 warnings.
3. **RT Contention Timing in `schedtest.c`:** Child-local deadlines caused distinct-priority `SCHED_RR` workers to run sequentially. Replaced with a parent-computed synchronized `shared_start`/`shared_end` window, producing exact `99.98%` RT preemption.
4. **Hidden GRUB Recovery Menu:** Ubuntu Server defaulted to `GRUB_TIMEOUT_STYLE=hidden` and `GRUB_TIMEOUT=0`. Set `menu` + `5s` timeout so stock Ubuntu `5.15.0-208-generic` remains readily bootable.

## 9. Limitations & AI-Use Declaration
- **Limitations:** Tested inside a 4-vCPU VMware virtual machine rather than bare-metal hardware; `SCHED_RR` tests require `CAP_SYS_NICE` (`sudo`), though non-root execution is handled gracefully.
- **AI-Use Declaration:** An AI coding assistant (Antigravity) was used transparently to assist with kernel code structuring, Linux 6.6 API verification, automation scripts, debugging, and ReportLab formatting. Every line of kernel code, module, test program, build step, kernel boot, and test output was genuinely compiled, executed, and verified in the student's Ubuntu 22.04.5 LTS VM environment; no logs, binaries, or screenshots were fabricated.

## 10. HashirOS + KernelPulse Upgrades & Conclusion
All extra advanced features were implemented, compiled with zero warnings, booted on upgraded `6.6.164-G242729-HashirOS #2`, and verified live with 100% passing test suites (`TEST 0`–`TEST 11`):
- **Area 1 Upgrades:** Syscall Guard (`kernel/hashir_guard.c` + surgical hook in `kernel/fork.c`, `/proc/hashiros_guard`) and Nanosecond Syscall Timer (`/proc/hashiros_syscall_stats`, `tests/syscall_timer_test.c`).
- **Area 2 Upgrade:** Safe Watchdog bounded child-rate protection (`tests/guard_watchdog_test.c`: `9/9 PASS`).
- **Area 3 Upgrades:** Full Maple Tree `rwxp` Memory Address Map (`/proc/memmap_g242729`, UID/CAP_SYS_PTRACE protected), Runtime Memory Limits & Breach Protection (`ALERT_ONLY`, `PAUSE`, `TERMINATE`), and bounded `/proc/kernel_alerts` (`tests/mem_guard_test.c`: `11/11 PASS`).
- **Area 4 Upgrades:** Wait-Queue Blocking Read + `O_NONBLOCK` + `-EINTR` (`tests/dev_blocking_test.c`: `5/5 PASS`), Zero-Copy `mmap()` via `vm_insert_page()` with strict bounds/permission checks, and real `read/write` vs `mmap` benchmark (`tests/dev_mmap_bench.c`: `7/7 PASS`, `30x–61.8x` speedup).
- **Area 5 — KernelPulse Live Cockpit GUI:** Standalone PyQt5 + Matplotlib desktop monitor (`gui/kernelpulse.py`, `python3 kernelpulse.py`, `~/Desktop/KernelPulse.desktop`) featuring 7 live tabs, real-time RAM & mmap charts, and 22 genuine screenshots embedded in `HashirOS_Project_Report.pdf`.

HashirOS + KernelPulse (`6.6.164-G242729-HashirOS`) fulfills every mandatory and upgraded requirement with verified live execution, clean patching against pristine Linux 6.6.164, a verified `G242729_Linux_Project_FINAL.zip` archive, and the complete source repository hosted at https://github.com/Hashir296/OS-LAB-SEMESTER-PROJECT.
