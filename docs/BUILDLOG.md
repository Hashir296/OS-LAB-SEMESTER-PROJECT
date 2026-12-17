# HashirOS Build & Execution Log (`BUILDLOG.md`)

**Project:** Design, Customization and Recompilation of the Linux Kernel (`Hashir-242729`)  
**Custom OS:** `HashirOS` · **Group Number (`G`):** `242729`  
**Student:** M Hashir Hameed (Roll No: `242729`) · **University:** Air University Islamabad  
**Target Kernel:** Official Linux `6.6.164` LTS (`6.6.164-G242729-HashirOS`, x86_64)

---

## Phase 1 — Ubuntu 22.04.5 LTS Environment & Baseline Snapshot
- Installed official `ubuntu-22.04.5-live-server-amd64.iso` (SHA256 verified: `9bc6028870aef3f74f4e16b900008179e78b130e6b0b9a140635434a46aa98b0`) in VMware Workstation 17 on `D:\HashirOS-VM\HashirOS-Ubuntu2204\`.
- Configured 4 vCPUs, 4096 MB RAM, 3.8 GiB swap, 36 GB thin-provisioned VMDK, XFCE4 + LightDM GUI, `open-vm-tools-desktop`, and shared folder `/mnt/hgfs/OS_LAB_PROJECT`.
- Installed required toolchain: `gcc 11.4.0`, `GNU Make 4.3`, `bison 3.8.2`, `flex 2.6.4`, `dwarves (pahole v1.25)`, `libncurses-dev`, `libssl-dev`, `libelf-dev`, `bc`, `git 2.34.1`, `python3 3.10.12`, `python3-reportlab 3.6.8`, `scrot 1.7`.
- Created clean powered-off VMware snapshot **`Clean-Ubuntu-22.04-Baseline`** prior to any kernel downloads or modifications.

## Phase 2 — Official Linux 6.6.164 LTS Source Verification & Configuration
```bash
mkdir -p ~/kernel-src && cd ~/kernel-src
wget -c https://cdn.kernel.org/pub/linux/kernel/v6.x/sha256sums.asc -O sha256sums.asc
wget -c https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.6.164.tar.xz -O linux-6.6.164.tar.xz
grep " linux-6.6.164.tar.xz$" sha256sums.asc | sha256sum -c -
# Result: linux-6.6.164.tar.xz: OK
# SHA256: ec336ffa3bea57563b6ef880f7b2c4fa34b1ecb3e99a0fa5c70e2f5091111aa9
```
- Extracted pristine untouched tree to `~/kernel-src/linux-6.6.164-pristine` (1.5 GB) and working tree to `~/kernel-src/linux-6.6.164` (1.5 GB).
- Copied base Ubuntu config `/boot/config-5.15.0-208-generic` -> `.config` and ran `yes "" | make localmodconfig`.
- Applied mandatory certificate key fixes and clean localversion settings:
  ```bash
  ./scripts/config --set-str SYSTEM_TRUSTED_KEYS ""
  ./scripts/config --disable SYSTEM_REVOCATION_KEYS
  ./scripts/config --set-str LOCALVERSION ""
  ./scripts/config --disable LOCALVERSION_AUTO
  ```
- **Issue #1 Encountered & Fixed:** After initial `make olddefconfig`, Ubuntu's inherited `CONFIG_DEBUG_INFO_DWARF5=y` overrode `DEBUG_INFO_NONE` (`.config:5881:warning: override: DEBUG_INFO_DWARF5 changes choice state`), which would bloat the build to 15+ GB.
  - **Fix:** Explicitly disabled `DEBUG_INFO_DWARF5`, `DEBUG_INFO_DWARF4`, `DEBUG_INFO_DWARF_TOOLCHAIN_DEFAULT`, `DEBUG_INFO_BTF`, `DEBUG_INFO_BTF_MODULES`, `GDB_SCRIPTS`, and enabled `DEBUG_INFO_NONE`, then re-ran `make olddefconfig`. Verified `CONFIG_DEBUG_INFO_NONE=y`, `CONFIG_HZ=250`, `CONFIG_LOCALVERSION=""`, `CONFIG_SYSTEM_TRUSTED_KEYS=""`, `CONFIG_SYSTEM_REVOCATION_KEYS=""`.

## Phase 3 — Core Kernel Customization (Area 1 & Area 2A)
Modified/added 8 files in `~/kernel-src/linux-6.6.164/`:
1. `Makefile` — set `EXTRAVERSION = -G242729-HashirOS`
2. `init/main.c` — added `printk(KERN_INFO "=== HashirOS Custom Kernel Booted | G=242729 | Student: M Hashir Hameed | Roll No=242729 ===\n");` right after `pr_notice("%s", linux_banner);`
3. `include/linux/sched/rt.h` — configured group-specific `RR_TIMESLICE` (`((242729 % 4) + 1) * 50 ms = 100 ms`, `25` jiffies at `HZ=250`, nonzero guard)
4. `arch/x86/entry/syscalls/syscall_64.tbl` — allocated next unused x86_64 syscalls after `453`: `454` (`sys_get_proc_info`), `455` (`sys_get_group_info`), `456` (`sys_get_target_proc_info`)
5. `include/linux/syscalls.h` — declared all 3 syscall prototypes
6. `include/linux/hashiros_status.h` — defined shared UAPI structures and exported atomic module status registry API
7. `kernel/hashir_syscalls.c` — implemented atomic module status registry (`EXPORT_SYMBOL_GPL`) and all 3 `SYSCALL_DEFINE*` system calls
8. `kernel/Makefile` — added `obj-y += hashir_syscalls.o`

- **Issue #2 Encountered & Fixed:** Initial test-compile of `kernel/hashir_syscalls.o` produced a macro redefinition warning (`HASHIROS_GROUP_NUM` defined as `242729` in `include/linux/sched/rt.h` and `242729U` in `include/linux/hashiros_status.h`).
  - **Fix:** Guarded `HASHIROS_GROUP_NUM` with `#ifndef HASHIROS_GROUP_NUM` and unified it to `242729U` in `include/linux/sched/rt.h`. Re-compiled `kernel/hashir_syscalls.o` with **0 warnings**.
- Verified `make -s kernelrelease` -> **`6.6.164-G242729-HashirOS`**.

## Phases 4, 5, 6 & 7 — Full Kernel Build, Custom Modules & Userspace Tests
- **Userspace Test Programs (`make tests` with `gcc -Wall -Wextra -O2 -pthread`):**
  - `tests/syscall_test`, `tests/schedtest`, `tests/memtest`, `tests/devtest` — all 4 compiled with **0 warnings, 0 errors**.
- **Full Kernel Build (`make -j$(nproc)`):**
  - Start: `2026-12-11T01:07:05Z` -> Finished cleanly (`exit code 0`, ~20 minutes).
  - Outputs: `arch/x86/boot/bzImage` (12 MB), `vmlinux` (61 MB), `System.map` (7.4 MB), `Module.symvers` (760 KB).
  - Exported HashirOS symbols verified in `Module.symvers`:
    - `0xfa1b0294 hashiros_register_module vmlinux EXPORT_SYMBOL_GPL`
    - `0x77f5159c hashiros_unregister_module vmlinux EXPORT_SYMBOL_GPL`
    - `0xeea67439 hashiros_get_module_status_mask vmlinux EXPORT_SYMBOL_GPL`
- **Custom Kernel Modules (compiled against `~/kernel-src/linux-6.6.164`):**
  - `modules/schedinfo/schedinfo.ko` (16 KB, `vermagic: 6.6.164-G242729-HashirOS SMP preempt mod_unload modversions`) — **0 warnings**
  - `modules/memstat/memstat.ko` (22 KB, `vermagic: 6.6.164-G242729-HashirOS SMP preempt mod_unload modversions`) — **0 warnings**
  - `modules/group_dev/group_dev.ko` (26 KB, `vermagic: 6.6.164-G242729-HashirOS SMP preempt mod_unload modversions`) — **0 warnings**
- **Patch Verification (`group242729.patch`, 413 lines):**
  - `patch --dry-run -p1 -d ~/kernel-src/linux-6.6.164-pristine < kernel_patches/group242729.patch` passed cleanly on all 8 files.
- **Disk Usage After Full Build:**
  - Ubuntu VM `/`: 12 GB used / **22 GB free** (35% used; `linux-6.6.164` tree is 2.4 GB total).
  - Windows `D:\`: **30.95 GB free**.

## Pre-Installation Audit (7-Point Verification)
- **Audit Catch #1 Fixed (`tests/schedtest.c`):** During pre-boot testing, Experiment B2 (`SCHED_RR` with distinct priorities 10, 30, 50) initially computed each child's 3-second deadline locally inside the child after `usleep()`, causing the 3 RT workers to run sequentially (8.6 s total CPU) instead of contending during the same 3-second window.
  - **Fix:** Synchronized all workers onto a single parent-computed `shared_start` / `shared_end` monotonic deadline and rebuilt with `gcc -Wall -Wextra -O2 -pthread -lm` (0 warnings). Re-test confirmed exact RT preemption (`prio 50 = 99.99%`, `prio 30 = 0.01%`, `prio 10 = 0.01%`) and exact CFS weights (`nice 0 = 73.34%`, `nice 5 = 24.01%`, `nice 15 = 2.66%`).
- **Audit Catch #2 Fixed (`/etc/default/grub`):** Ubuntu Server defaulted to `GRUB_TIMEOUT_STYLE=hidden` and `GRUB_TIMEOUT=0`. Updated to `GRUB_TIMEOUT_STYLE=menu` and `GRUB_TIMEOUT=5` and ran `sudo update-grub` (stock `5.15.0-208-generic` only) so the original Ubuntu kernel is visibly selectable at boot for recovery.
- Verified `System.map` contains `__x64_sys_get_proc_info`, `__x64_sys_get_group_info`, `__x64_sys_get_target_proc_info`, and all three `hashiros_*` exported symbols; verified **0 unresolved symbols** across `schedinfo.ko`, `memstat.ko`, and `group_dev.ko`; verified boot banner string inside `vmlinux`.

## Phase 8 — Kernel Installation & Live Boot (`6.6.164-G242729-HashirOS`)
```bash
cd ~/kernel-src/linux-6.6.164
sudo make modules_install
sudo make install
sudo update-grub
sudo reboot
```
- Installed `/boot/vmlinuz-6.6.164-G242729-HashirOS` (12 MB) and `/boot/initrd.img-6.6.164-G242729-HashirOS` (34 MB) while preserving stock recovery kernel `/boot/vmlinuz-5.15.0-208-generic` in GRUB.
- Rebooted cleanly into `6.6.164-G242729-HashirOS` on the first try:
  - `uname -r`: **`6.6.164-G242729-HashirOS`**
  - `dmesg | grep HashirOS`: **`[    0.000000] === HashirOS Custom Kernel Booted | G=242729 | Student: M Hashir Hameed | Roll No=242729 ===`**
  - `/proc/sys/kernel/sched_rr_timeslice_ms`: **`100`**
  - VMware Shared Folder `/mnt/hgfs/OS_LAB_PROJECT` mounted automatically (`CONFIG_FUSE_FS=y`).

## Phase 9 — Live Module Loading & Automated Test Execution (`docs/test_log.txt`)
- Executed `bash scripts/test_all.sh` on live `6.6.164-G242729-HashirOS`:
  - **TEST 0 (Version & Boot Banner):** `PASS` (`6.6.164-G242729-HashirOS` + `dmesg` banner verified).
  - **TEST 1 (Syscalls BEFORE `insmod`):** `PASS` (`11/11` checks; `sys_get_group_info` returned live `HZ=250`, live uptime `87s`, module registry mask `0x0`).
  - **Module Load (`insmod`):** Loaded `schedinfo.ko`, `memstat.ko`, `group_dev.ko`; created `/proc/schedinfo_g242729` (`0444`), `/proc/memstat_g242729` (`0666`), `/dev/group242729` (`0666`, major 239 minor 0), `/proc/group242729_stats` (`0444`).
  - **TEST 2 (Syscalls AFTER `insmod`):** `PASS` (`11/11` checks; live module registry transitioned to `0x7` — all 3 modules `LOADED`).
  - **TEST 3 (Area 2 Scheduler & `schedtest`):** `PASS` (CFS nice 0/5/15 = `73.32% / 23.99% / 2.70%`; `SCHED_RR` equal prio 20 = `31.11% / 34.38% / 34.51%`; `SCHED_RR` distinct prio 10/30/50 = `0.01% / 0.01% / 99.98%`; `/proc/schedinfo_g242729` verified).
  - **TEST 4 (Area 3 Memory & Non-Root `memtest`):** `PASS` (executed as `UID=1000` non-root user; VSZ grew to `130 MB`, RSS to `129 MB` / `33,120` pages, minor page faults `32,853`, VMAs `24`; `dmesg` logged `KERN_WARNING` when RSS crossed `96 MB`).
  - **TEST 5 (Area 4 Char Device & `devtest`):** `PASS` (`9/9` checks; open/write/read, `GROUP_IOC_CLEAR`, `GROUP_IOC_GET_COUNT`, `2048 B` cap & `-ENOSPC`, 2 concurrent forked writers producing `40+40 = 80` records / `1280` bytes with `0` corrupted records, `/proc/group242729_stats` verified).
  - **TEST 6 (Unload & Registry Cleanup):** `PASS` (`rmmod` cleanly returned registry mask to `0x0`, then reloaded all 3 modules for screenshot inspection).

## Phase 10 — Genuine GUI Screenshots (After User Checkpoint Confirmation)
- Logged into live XFCE desktop (`DISPLAY=:0`) running `6.6.164-G242729-HashirOS`.
- Captured all 12 genuine `1280x800` PNG screenshots via `scrot` from live `xfce4-terminal` sessions under `screenshots/` (`environment/`, `kernel_build/`, `boot/`, `system_calls/`, `scheduler/`, `memory/`, `device_driver/`).
- **Issue Caught & Fixed During Screenshot QA:** Screenshot #10 (`10_concurrent_device_test.png`) initially expanded `$p` in `sed`, causing a `sed` syntax error. Replaced with `awk '/Concurrent/,0'` and recaptured cleanly; verified all 12 PNGs visually and via `file`.

## Phase 11 — ReportLab PDF Report Generation
- Executed `python3 ~/os-kernel-project/scripts/generate_report.py` (ReportLab 3.6.8 Platypus) embedding all 31 required sections, tables, real test outputs, and all 12 genuine screenshots into `HashirOS_Project_Report.pdf`.

## Phase 13 — HashirOS + KernelPulse Upgrade (Areas 1–5)
- Backed up v1 working state (`bzImage.v1`, `.config.v1`, `group242729.patch.v1`, `G242729_Linux_Project.zip.v1`) to `~/hashiros-v1-backup/` and branched `upgrade/kernelpulse` in `~/HashirOS-Linux-Kernel-Project`.
- Installed `python3-pyqt5`, `python3-matplotlib`, and `python3-psutil` inside Ubuntu 22.04.5 LTS.
- Upgraded core Linux 6.6.164 kernel:
  - Added `kernel/hashir_guard.c` (Syscall Guard, Safe Watchdog, 200 ms registered-PID memory-breach monitor, bounded 128-entry `/proc/kernel_alerts`, root-only `/proc/hashiros_guard`).
  - Added surgical 4-line fast-path fork check in `kernel/fork.c` (`kernel_clone()`).
  - Instrumented `kernel/hashir_syscalls.c` with `ktime_get_ns()` nanosecond timing exported at `/proc/hashiros_syscall_stats` (zero hot-path `printk`).
  - **Issue Fixed:** `get_task_comm()` `BUILD_BUG_ON` on decayed array parameter in `hashir_guard.c` fixed via local `char tmp[TASK_COMM_LEN]` -> incremental kernel build `#2` succeeded in `70s` with `0` warnings and all 6 `hashiros_*` symbols exported in `Module.symvers`.
- Upgraded `memstat.ko` to v2.0 (added `/proc/memmap_g242729` `rwxp` address map with UID/CAP_SYS_PTRACE access check, runtime guard limit display, `/proc/kernel_alerts` logging) and `group_dev.ko` to v2.0 (page-aligned `alloc_page()`, wait-queue blocking read + `O_NONBLOCK` + `GROUP_IOC_SET_BLOCKING`, safe zero-copy `vm_insert_page()` `mmap()`, `GROUP_IOC_SET_COUNT`).
- Wrote & compiled 5 new C test/benchmark programs (`syscall_timer_test`, `guard_watchdog_test`, `mem_guard_test`, `dev_blocking_test`, `dev_mmap_bench` — 0 warnings).
- Preserved v1 kernel backup in `/boot/hashiros-v1-backup/` and `.old`, kept stock `5.15.0-208-generic` in GRUB, installed & booted upgraded `6.6.164-G242729-HashirOS #2`.
- **Issue Fixed During Live Testing:** GCC `-O2` eliminated dead `malloc()+memset()+free()` in `tests/mem_guard_test.c`. Added `volatile` page-stride checksum -> all **12 test suites** (`TEST 0` through `TEST 11`) passed **100%** (0 failures; `mmap` vs `read/write` benchmark measured `30x–61.8x` speedup across runs).
- Built & launched **KernelPulse** PyQt5 + Matplotlib live cockpit (`gui/kernelpulse.py`, `kernelpulse.py`, `~/Desktop/KernelPulse.desktop`).
- **Issue Fixed During GUI Screenshot QA:** XFCE screensaver blanked `DISPLAY=:0` after 10 min idle; disabled `xfce4-screensaver` & DPMS, polished tab bar styling & auto-PID selection, captured **10 additional genuine 1280×800 PNGs** (7 live KernelPulse GUI tabs + 3 advanced test suites = **22 genuine screenshots total**), regenerated `HashirOS_Project_Report.pdf`, verified updated 10-file `group242729.patch` against pristine Linux `6.6.164`, and packaged **`G242729_Linux_Project_FINAL.zip`**.
