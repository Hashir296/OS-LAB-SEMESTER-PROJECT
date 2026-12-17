# HashirOS + KernelPulse — Linux 6.6.164 LTS Kernel Customization Project

![Linux Kernel](https://img.shields.io/badge/Linux%20Kernel-6.6.164--G242729--HashirOS-blue?logo=linux)
![Platform](https://img.shields.io/badge/Platform-Ubuntu%2022.04.5%20LTS%20(x86__64)-E95420?logo=ubuntu)
![Language](https://img.shields.io/badge/Language-C%20%7C%20Python%20(PyQt5)-00599C)
![Tests](https://img.shields.io/badge/Live%20Tests-12%2F12%20PASS-brightgreen)

**Project Title:** Design, Customization and Recompilation of the Linux Kernel, an Open-Source Operating System  
**Project Identifier:** `Hashir-242729`  
**Custom OS Name:** `HashirOS`  
**Student:** M Hashir Hameed (Roll No: `242729` — Individual Implementation)  
**Instructor:** Mustabshera Fatima  
**University:** Air University Islamabad  
**Target Kernel:** Official Linux `6.6.164` LTS (`6.6.164-G242729-HashirOS`, x86_64)  
**Development Platform:** Ubuntu 22.04.5 LTS (VMware Workstation 17)

---

## Visual Showcase (Genuine Live Captures from HashirOS)

### KernelPulse — Real-Time PyQt5 Kernel Monitor
![KernelPulse Overview](screenshots/kernelpulse/kp_01_overview.png)

### Zero-Copy `mmap` vs `read/write` Performance Dashboard
![KernelPulse mmap Performance](screenshots/kernelpulse/kp_06_mmap_performance.png)

### Custom Kernel Boot Banner (`dmesg`) & Live Syscalls (`454`, `455`, `456`)
| Custom Boot Banner (`6.6.164-G242729-HashirOS`) | Custom Syscalls Output |
|---|---|
| ![Boot Banner](screenshots/boot/05_boot_banner_dmesg.png) | ![Syscalls Output](screenshots/system_calls/06_syscalls_output.png) |

---

## Group-Specific Customization (`G = 242729`)

All calculations are derived from one central configuration (`config/project_config` and `config/group_config.h`):

| Parameter | Formula | Configured Value (`G = 242729`) |
|---|---|---|
| Kernel Release Suffix | `-G<G>-HashirOS` | `6.6.164-G242729-HashirOS` |
| Boot Banner | `init/main.c` (`printk`) | `=== HashirOS Custom Kernel Booted \| G=242729 \| Student: M Hashir Hameed \| Roll No=242729 ===` |
| `SCHED_RR` Time Slice | `((G % 4) + 1) * 50 ms` | **100 ms** (`25` jiffies at `HZ=250`) |
| Memory Threshold | `64 + 8 * (G % 5) MB` | **96 MB** |
| Character Device | `/dev/group<G>` | `/dev/group242729` |
| Device Buffer Size | `((G % 4) + 1) * 1024 bytes` | **2048 bytes (2 KB)** |
| Scheduler `/proc` | `/proc/schedinfo_g<G>` | `/proc/schedinfo_g242729` (mode `0444`) |
| Memory `/proc` | `/proc/memstat_g<G>` | `/proc/memstat_g242729` (mode `0666`) |
| Device Stats `/proc` | `/proc/group<G>_stats` | `/proc/group242729_stats` (bonus) |
| Custom Syscalls (x86_64) | Next unused in `syscall_64.tbl` | `454` (`sys_get_proc_info`), `455` (`sys_get_group_info`), `456` (`sys_get_target_proc_info`) |

---

## Implemented Areas (Core + HashirOS + KernelPulse Upgrades)

1. **Area 1 — Kernel Build, System Calls, Syscall Guard & Nanosecond Timer:** Root `Makefile` `EXTRAVERSION` (`-G242729-HashirOS`), `init/main.c` boot banner, atomic live module status registry (`include/linux/hashiros_status.h`, `kernel/hashir_syscalls.c`), three mandatory x86_64 syscalls (`454`, `455`, `456`), high-resolution `ktime_get_ns()` syscall timer (`/proc/hashiros_syscall_stats`), and per-process **Syscall Guard** (`kernel/hashir_guard.c` + surgical fast-path hook in `kernel/fork.c`, `/proc/hashiros_guard`).
2. **Area 2 — Process Scheduler & Safe Watchdog:** Group-specific `RR_TIMESLICE` (`100 ms`), `/proc/schedinfo_g242729` with optional runtime policy/nice filters, separate CFS vs `SCHED_RR` experiments (`tests/schedtest.c`), and a **Safe Watchdog** tracking bounded child-creation rates for explicitly registered test workloads (`tests/guard_watchdog_test.c`).
3. **Area 3 — Memory Management, rwxp Map, Breach Protection & `/proc/kernel_alerts`:** `/proc/memstat_g242729` (`0666`, 96 MB `KERN_WARNING`), full Maple Tree `rwxp` Memory Address Map (`/proc/memmap_g242729`, UID/CAP_SYS_PTRACE protected), runtime per-process memory limits & controlled breach actions (`ALERT_ONLY` / `PAUSE` / `TERMINATE`), and bounded 128-entry `/proc/kernel_alerts` (`tests/mem_guard_test.c`).
4. **Area 4 — Character Device Driver, Blocking Read & Zero-Copy `mmap`:** `/dev/group242729` (`2048 B` buffer backed by a page-aligned kernel page, mutex, `GROUP_IOC_CLEAR`, `GROUP_IOC_GET_COUNT`, `GROUP_IOC_SET_BLOCKING`, `GROUP_IOC_SET_COUNT`), wait-queue blocking read + `O_NONBLOCK` (`-EAGAIN`) + signal handling (`-EINTR`), safe zero-copy `mmap()` via `vm_insert_page()`, `/proc/group242729_stats`, and `read/write` vs `mmap` benchmark (`tests/dev_blocking_test.c`, `tests/dev_mmap_bench.c`).
5. **Area 5 — KernelPulse Live Cockpit GUI (`gui/kernelpulse.py`):** Real-time PyQt5 + Matplotlib dark-mode telemetry dashboard with 7 interactive tabs (Overview, Live RAM Monitor, Scheduler, Security Alerts, Device Driver, mmap Performance, System Calls), 1.5s auto-refresh, Start/Stop/Refresh controls, and Ubuntu XFCE desktop launcher.

### Launching KernelPulse Live GUI

```bash
# From Ubuntu XFCE desktop terminal (or double-click Desktop/KernelPulse.desktop):
cd ~/os-kernel-project
python3 kernelpulse.py
# Or directly:
python3 ~/os-kernel-project/gui/kernelpulse.py
```

---

## Directory Structure

```text
os-kernel-project/
├── config/
│   ├── project_config
│   └── group_config.h
├── kernel_patches/
│   ├── modified_files/          (10 customized Linux 6.6.164 source/header files)
│   └── group242729.patch        (verified unified diff against pristine 6.6.164)
├── modules/
│   ├── schedinfo/               (schedinfo.c, Makefile)
│   ├── memstat/                 (memstat.c, Makefile)
│   └── group_dev/               (group_dev.c, group_dev_ioctl.h, Makefile)
├── tests/
│   ├── syscall_test.c           (Area 1: syscalls 454, 455, 456 + error checks)
│   ├── syscall_timer_test.c     (Area 1+: nanosecond ktime latency measurement)
│   ├── schedtest.c              (Area 2: CFS nice vs SCHED_RR 100 ms experiments)
│   ├── guard_watchdog_test.c    (Area 1+/2+: Syscall Guard + Safe Watchdog)
│   ├── memtest.c                (Area 3: VSZ/RSS/faults + 96 MB warning)
│   ├── mem_guard_test.c         (Area 3+: rwxp map + runtime limit + /proc/kernel_alerts)
│   ├── devtest.c                (Area 4: /dev/group242729 + IOCTL + mutex concurrency)
│   ├── dev_blocking_test.c      (Area 4+: wait-queue blocking read + O_NONBLOCK)
│   └── dev_mmap_bench.c         (Area 4+: zero-copy mmap vs read/write benchmark)
├── gui/
│   └── kernelpulse.py           (Area 5: PyQt5 + Matplotlib live telemetry cockpit)
├── scripts/
│   ├── setup_kernel.sh
│   ├── build_kernel.sh
│   ├── build_modules.sh
│   ├── install_kernel.sh
│   ├── test_all.sh
│   ├── run_live_demo.sh
│   ├── verify_project.sh
│   ├── package_project.sh
│   ├── capture_screenshots.sh
│   └── generate_report.py
├── docs/
│   ├── BUILDLOG.md
│   ├── ENVIRONMENT_SETUP.md
│   ├── PROJECT_REPORT.md
│   ├── VIVA_PREPARATION.md
│   ├── mmap_benchmark.json
│   └── test_log.txt
├── screenshots/                 (22 genuine captures across all 5 areas + KernelPulse)
├── HashirOS_Project_Report.pdf  (16-page ReportLab university submission report)
├── Makefile
└── README.md
```

---

## Build, Install & Test Procedure

```bash
# 1. Inspect available targets
make help

# 2. Download, verify & extract official Linux 6.6.164 LTS source (outside project dir)
make setup

# 3. Configure kernel (.config + certificate key fixes)
make kernel-config

# 4. Build customized kernel (6.6.164-G242729-HashirOS)
make kernel

# 5. Build all 3 custom kernel modules and all 9 C test/benchmark binaries
make modules
make tests

# 6. Install customized kernel (prompts for confirmation; never auto-reboots)
bash scripts/install_kernel.sh

# 7. After manually rebooting into 6.6.164-G242729-HashirOS:
make load
make run-tests

# 8. Launch KernelPulse Live Cockpit GUI (inside Ubuntu XFCE desktop):
python3 gui/kernelpulse.py

# 9. Verify deliverables & package final submission ZIP
make verify
make package
```

---

## Final Deliverables

- `kernel_patches/group242729.patch` (verified dry-run clean against pristine Linux `6.6.164`)
- `kernel_patches/modified_files/` (all 10 modified Linux kernel source and header files)
- `modules/` — `schedinfo`, `memstat`, and `group_dev` loadable kernel modules
- `tests/` — all 9 C test and benchmark programs (compiled with `-Wall -Wextra -O2 -pthread`, 0 warnings)
- `gui/kernelpulse.py` — live 7-tab PyQt5 + Matplotlib kernel telemetry dashboard
- `docs/` — [BUILDLOG.md](docs/BUILDLOG.md), [ENVIRONMENT_SETUP.md](docs/ENVIRONMENT_SETUP.md), [PROJECT_REPORT.md](docs/PROJECT_REPORT.md), [VIVA_PREPARATION.md](docs/VIVA_PREPARATION.md), and [test_log.txt](docs/test_log.txt) (`12/12 PASS`)
- `screenshots/` — 22 genuine live captures (terminal + all 7 KernelPulse GUI tabs)
- [HashirOS_Project_Report.pdf](HashirOS_Project_Report.pdf) — 16-page ReportLab PDF report with embedded live screenshots and clickable repository links
- [demo/HashirOS_G242729_Demo.mp4](demo/HashirOS_G242729_Demo.mp4) — 2 min 04 sec `1280×720` HD demo recording with synchronized bottom captions & English voiceover covering Boot Verification, Areas 1–4, and all 7 KernelPulse GUI tabs
- `scripts/viva_demo.sh` — one-command sequential Area 1–4 viva demonstration runner
- `final_submission/G242729_Linux_Project_FINAL.zip.sha256` (SHA256 verification checksum for the local submission archive)
