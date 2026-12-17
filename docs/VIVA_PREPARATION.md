# HashirOS — Operating Systems Viva Preparation Guide

**Project Title:** Design, Customization and Recompilation of the Linux Kernel, an Open-Source Operating System  
**Custom OS Name:** HashirOS  
**Project Identifier:** Hashir-242729  
**Student Name:** M Hashir Hameed  
**Roll Number / Group Number (G):** 242729  
**Instructor:** Mustabshera Fatima  
**University:** Air University Islamabad  
**Target Kernel:** Linux `6.6.164-G242729-HashirOS` (x86_64) on Ubuntu 22.04.5 LTS

---

## Part 1: Quick Reference — Group Formulas (`G = 242729`)

| Parameter | Formula | Calculation for `G = 242729` | Result |
|---|---|---|---|
| Kernel Release Suffix | `-G<G>-HashirOS` | `-G242729-HashirOS` | `6.6.164-G242729-HashirOS` |
| Boot Banner | `HashirOS \| G=<G> \| Roll No=<Roll>` | Printed via `printk(KERN_INFO ...)` in `init/main.c` | Visible in `dmesg` |
| `SCHED_RR` Time Slice | `((G % 4) + 1) * 50 ms` | `((242729 % 4) + 1) * 50 = (1 + 1) * 50` | **100 ms** (25 jiffies @ HZ=250) |
| Memory Threshold | `64 + 8 * (G % 5) MB` | `64 + 8 * (242729 % 5) = 64 + 8 * 4` | **96 MB** |
| Character Device Node | `/dev/group<G>` | `/dev/group242729` | `/dev/group242729` |
| Character Device Buffer | `((G % 4) + 1) * 1024 bytes` | `(1 + 1) * 1024` | **2048 bytes (2 KB)** |
| Scheduler `/proc` Entry | `/proc/schedinfo_g<G>` | `/proc/schedinfo_g242729` | Mode `0444` |
| Memory `/proc` Entry | `/proc/memstat_g<G>` | `/proc/memstat_g242729` | Mode `0666` (non-root PID select) |
| Custom Syscall Numbers | Next unused in `syscall_64.tbl` | After `453` (`map_shadow_stack`) | **454, 455, 456** |

---

## Part 2: Four Project Areas — Structured Viva Breakdown

### Area 1: Kernel Build, Custom Identity, Live Module Registry & System Calls
1. **Purpose:** Customize Linux 6.6.164 LTS identity (`EXTRAVERSION`), print a custom boot banner, track live loaded custom modules safely, and expose three real x86_64 system calls (`sys_get_proc_info`, `sys_get_group_info`, `sys_get_target_proc_info`).
2. **Source Files:** `Makefile`, `init/main.c`, `arch/x86/entry/syscalls/syscall_64.tbl`, `include/linux/syscalls.h`, `include/linux/hashiros_status.h`, `kernel/Makefile`, `kernel/hashir_syscalls.c`, `tests/syscall_test.c`.
3. **Important Functions:** `SYSCALL_DEFINE1(get_proc_info, ...)`, `SYSCALL_DEFINE1(get_group_info, ...)`, `SYSCALL_DEFINE2(get_target_proc_info, ...)`, `hashiros_register_module()`, `hashiros_unregister_module()`, `hashiros_get_module_status_mask()`, `copy_to_user()`, `access_ok()`, `ktime_get_boottime_ts64()`, `find_vpid()`, `pid_task()`, `get_task_mm()`, `mmap_read_lock()`.
4. **Working Procedure:** A userspace program calls `syscall(454/455/456, ...)`. The CPU switches to Ring 0 via the `syscall` instruction, looks up the handler in `sys_call_table`, validates pointers (`EINVAL`/`EFAULT`) and PID (`ESRCH`), collects kernel data safely under RCU/mmap locks, copies the struct back using `copy_to_user()`, and returns `0` or a negative error code.
5. **Compilation:** Built directly into `vmlinux`/`bzImage` via `obj-y += hashir_syscalls.o` in `kernel/Makefile` using `make -j$(nproc)`.
6. **Testing:** Run `./tests/syscall_test` before and after `insmod` to verify calling process data, live HZ (`250`), live uptime, live module bitmask transitions (`0x0` -> `0x7` -> `0x0`), target PID metrics, and error codes (`EINVAL`, `EFAULT`, `ESRCH`).
7. **Common Errors:** Certificate build error from Ubuntu's `SYSTEM_TRUSTED_KEYS` (fixed with `scripts/config`), using `task->state` instead of `task->__state` in Linux 6.6, or appending suffix in both `EXTRAVERSION` and `CONFIG_LOCALVERSION`.
8. **How to Explain in Viva:** "I modified Linux 6.6.164 directly, added my OS suffix in the root Makefile, printed a boot banner in `start_kernel()`, added an atomic module status registry in the kernel, and registered three x86_64 system calls (454, 455, 456) that safely pass live process, memory, uptime, HZ, and module-status data to userspace using `copy_to_user()`."

### Area 2: Process Scheduler (`RR_TIMESLICE`, `schedinfo.ko`, `schedtest.c`)
1. **Purpose:** Customize the kernel `SCHED_RR` round-robin time slice to `100 ms` using the group formula, expose live per-process scheduler statistics through `/proc/schedinfo_g242729`, and experimentally compare CFS (`SCHED_NORMAL` nice values) versus real-time (`SCHED_RR` priorities).
2. **Source Files:** `include/linux/sched/rt.h`, `modules/schedinfo/schedinfo.c`, `modules/schedinfo/Makefile`, `tests/schedtest.c`.
3. **Important Functions:** `RR_TIMESLICE` macro, `schedinfo_show()`, `for_each_process()`, `rcu_read_lock()`, `task_nice()`, `proc_create()`, `single_open()`, `hashiros_register_module()`, `sched_setscheduler()`, `setpriority()`, `sched_setaffinity()`, `getrusage()`.
4. **Working Procedure:** `schedinfo.ko` registers `/proc/schedinfo_g242729` and marks bit 0 in the HashirOS module registry. When read, it safely iterates over all tasks under RCU and formats PID, name, nice value, policy (`NORMAL`/`FIFO`/`RR`/`BATCH`), and context switches via `seq_file`, supporting optional runtime filtering by policy and nice range.
5. **Compilation:** Out-of-tree Kbuild compilation (`make -C ~/kernel-src/linux-6.6.164 M=$(pwd) modules`) and `gcc -Wall -Wextra -O2 -pthread -lm`.
6. **Testing:** Load `schedinfo.ko`, inspect `/proc/schedinfo_g242729` and `/proc/sys/kernel/sched_rr_timeslice_ms`, and run `sudo ./tests/schedtest` to see CFS nice share differences vs `SCHED_RR` equal-priority sharing and strict RT preemption.
7. **Common Errors:** Trying to set `SCHED_RR` without `CAP_SYS_NICE` (`EPERM`), or running workers across multiple CPUs so they never contend on a single CPU (solved by pinning workers to CPU 0 with `sched_setaffinity`).
8. **How to Explain in Viva:** "Nice values only adjust CFS weight for normal tasks, while `SCHED_RR` belongs to the real-time class where higher RT priority always preempts lower priority and equal-priority tasks rotate every 100 ms (`RR_TIMESLICE`). I proved both behaviors separately in `schedtest.c` and exposed live task stats via `/proc/schedinfo_g242729`."

### Area 3: Memory Management (`memstat.ko`, `memtest.c`)
1. **Purpose:** Monitor system RAM and per-process virtual/physical memory usage via `/proc/memstat_g242729` (mode `0666`), and emit a `KERN_WARNING` in `dmesg` whenever the selected process exceeds the 96 MB group threshold.
2. **Source Files:** `modules/memstat/memstat.c`, `modules/memstat/Makefile`, `tests/memtest.c`.
3. **Important Functions:** `si_meminfo()`, `memstat_write()`, `kstrtoint()`, `find_vpid()`, `pid_task()`, `get_task_struct()`, `get_task_mm()`, `mmap_read_lock()`, `get_mm_rss()`, `VMA_ITERATOR` / `for_each_vma()`, `printk(KERN_WARNING ...)`.
4. **Working Procedure:** A normal (non-root) user writes a PID to `/proc/memstat_g242729`. The module validates the integer and verifies the task exists. Reading the `/proc` file displays total/free RAM, VSZ, RSS, VMA count, VMA preview ranges, minor/major page faults, and logs a kernel warning if RSS >= 96 MB without terminating the process.
5. **Compilation:** Built against the customized 6.6.164 kernel tree (`KDIR=~/kernel-src/linux-6.6.164`).
6. **Testing:** Run `./tests/memtest` as a **non-root user**; observe VSZ, RSS, and minor page faults growing as each 32 MB chunk is allocated and touched with `memset()`, and confirm the `KERN_WARNING` in `dmesg` once RSS exceeds 96 MB.
7. **Common Errors:** Using old `mm->mmap` linked list (removed in Linux 6.1+ and replaced with Maple Tree `for_each_vma`), forgetting `0666` permissions on `/proc/memstat_g242729`, or forgetting `memset()` so demand-paged allocations grow VSZ but not RSS.
8. **How to Explain in Viva:** "`malloc()` only reserves virtual address space (VSZ). Physical frames (RSS) and minor page faults appear when pages are actually touched by `memset()`. My module locks `mm` with `mmap_read_lock()`, safely reads `total_vm`, `get_mm_rss()`, and Maple Tree VMAs, and logs a warning once RSS crosses 96 MB."

### Area 4: Character Device Driver and I/O (`group_dev.ko`, `devtest.c`)
1. **Purpose:** Implement a real Linux character device driver `/dev/group242729` with a 2048-byte (`2 KB`) kernel buffer, mutex synchronization, IOCTL control commands (`GROUP_IOC_CLEAR`, `GROUP_IOC_GET_COUNT`), optional wait-queue blocking read, and `/proc/group242729_stats`.
2. **Source Files:** `modules/group_dev/group_dev.c`, `modules/group_dev/group_dev_ioctl.h`, `modules/group_dev/Makefile`, `tests/devtest.c`.
3. **Important Functions:** `alloc_chrdev_region()`, `cdev_init()`, `cdev_add()`, `class_create()`, `device_create()`, `kzalloc()`, `mutex_lock_interruptible()`, `copy_from_user()`, `copy_to_user()`, `group_ioctl()`, `wait_event_interruptible()`, `wake_up_interruptible()`.
4. **Working Procedure:** On load, the driver allocates a 2 KB buffer, dynamically registers a major/minor number, creates `/dev/group242729` (mode `0666`), creates `/proc/group242729_stats`, and registers bit 2 in the HashirOS module registry. All reads, writes, seeks, and IOCTLs acquire `dev_mutex` so concurrent writers cannot corrupt the buffer.
5. **Compilation:** Built via Kbuild against Linux 6.6.164 (`group_dev.ko`).
6. **Testing:** Run `./tests/devtest` to verify open/write/read, `GROUP_IOC_GET_COUNT`, `GROUP_IOC_CLEAR`, 2048-byte capacity capping and `-ENOSPC`, and two forked concurrent processes writing 40×16-byte tagged records each with 0 corrupted records.
7. **Common Errors:** Calling `class_create(THIS_MODULE, name)` (changed to 1-argument `class_create(name)` in Linux 6.4+), missing `const` on `devnode(const struct device *, umode_t *)`, or concurrent writes overwriting each other without `O_APPEND` handling under mutex.
8. **How to Explain in Viva:** "I built a real character device driver using `cdev` and dynamic major allocation. Its 2 KB kernel buffer is protected by a mutex, supports `GROUP_IOC_CLEAR` and `GROUP_IOC_GET_COUNT` via `unlocked_ioctl`, enforces strict 2048-byte limits (`-ENOSPC`), and survives concurrent multi-process writes with zero corruption."

---

## Part 3: 38 Viva Questions & Answers (Simple BSCS English)

**Q1. What is the Linux kernel?**  
It is the core program of the operating system running in privileged mode (Ring 0). It manages CPU scheduling, virtual/physical memory, hardware devices, filesystems, and system calls on behalf of user applications.

**Q2. Why do we compile the kernel from source instead of only writing user programs?**  
Some features—such as adding new system calls, changing the built-in `SCHED_RR` time slice macro, printing an early boot banner, and exporting a kernel-side module registry—cannot be done from userspace; they require modifying and recompiling the kernel itself.

**Q3. What is a system call?**  
A system call is the controlled gateway through which a userspace program (Ring 3) requests a privileged service from the kernel (Ring 0), using the x86_64 `syscall` instruction and a unique syscall number in register `rax`.

**Q4. Why did we use `SYSCALL_DEFINE1` and `SYSCALL_DEFINE2` macros?**  
Modern x86_64 Linux passes syscall arguments inside `struct pt_regs` rather than directly as C function arguments (to mitigate CVE-2009-0029 and simplify syscall wrapping). `SYSCALL_DEFINE*` automatically generates the proper `__x64_sys_*` wrapper and argument unpacking.

**Q5. How did you choose syscall numbers 454, 455, and 456?**  
I inspected `arch/x86/entry/syscalls/syscall_64.tbl` in Linux 6.6.164. The highest existing 64-bit/common syscall was `453` (`map_shadow_stack`), so `454`, `455`, and `456` were the exact next unused numbers.

**Q6. Why must the kernel use `copy_to_user()` and `copy_from_user()` instead of `memcpy()`?**  
Userspace pointers may be invalid, unmapped, swapped out, or even point into kernel memory. `copy_to_user()` / `copy_from_user()` safely handle page faults, enforce SMAP/access boundaries, and return the number of uncopied bytes instead of crashing the kernel with a kernel oops.

**Q7. When do your system calls return `EINVAL`, `EFAULT`, and `ESRCH`?**  
- `-EINVAL`: Invalid argument (e.g., `NULL` pointer or `pid <= 0`).  
- `-EFAULT`: Non-NULL userspace pointer that is invalid or unmapped (e.g., `0x1`), caught by `access_ok()` or `copy_to_user()`.  
- `-ESRCH`: No process exists for the requested target PID (or it is already `EXIT_DEAD`).

**Q8. What is `printk()` and how is it different from `printf()`?**  
`printf()` is a C standard library function in userspace that writes to `stdout`. `printk()` is a kernel-space logging function that writes messages with a severity level (like `KERN_INFO` or `KERN_WARNING`) into the kernel ring buffer, viewable with `dmesg`.

**Q9. What is the difference between `EXTRAVERSION` and `CONFIG_LOCALVERSION`?**  
`EXTRAVERSION` is defined directly in the root kernel `Makefile`, while `CONFIG_LOCALVERSION` is a `.config` option. Both append strings to `uname -r`. We set `EXTRAVERSION = -G242729-HashirOS` in the root `Makefile` and kept `CONFIG_LOCALVERSION=""` so the suffix appears cleanly once (`6.6.164-G242729-HashirOS`).

**Q10. Why did we run `./scripts/config --set-str SYSTEM_TRUSTED_KEYS ""` during configuration?**  
Ubuntu's stock kernel `.config` references Canonical's private signing certificate (`debian/canonical-certs.pem`), which does not exist in vanilla `kernel.org` source. Clearing `SYSTEM_TRUSTED_KEYS` and disabling `SYSTEM_REVOCATION_KEYS` prevents the kernel build from failing on missing Ubuntu certificate files.

**Q11. Why did we use `make localmodconfig` and `DEBUG_INFO_NONE`?**  
`localmodconfig` keeps only the drivers/modules actually needed by our VMware Ubuntu VM (storage, network, display, FUSE), while `DEBUG_INFO_NONE` avoids generating 15+ GB of DWARF debug symbols. This cuts build time from ~1.5 hours to ~10 minutes and keeps disk usage well within our 36 GB VM disk.

**Q12. What is kernel `HZ` and what value does HashirOS use?**  
`HZ` is the timer tick frequency (number of timer interrupts per second, i.e., jiffies per second). In our kernel configuration, `CONFIG_HZ=250`, meaning 1 jiffy equals `4 ms`. `sys_get_group_info` returns the live compiled `HZ` directly.

**Q13. How does `sys_get_group_info` obtain live kernel uptime?**  
It calls `ktime_get_boottime_ts64(&uptime)`, a real Linux timekeeping API that returns monotonic time since system boot (including suspend time), and exports `uptime.tv_sec` in seconds.

**Q14. What is a Loadable Kernel Module (LKM)?**  
An LKM (`.ko` file) is kernel code that can be dynamically inserted into (`insmod`) and removed from (`rmmod`) a running kernel without recompiling or rebooting the entire kernel.

**Q15. Explain your HashirOS live module status registry.**  
In `kernel/hashir_syscalls.c`, I implemented a concurrency-safe `atomic_t hashiros_mod_status_mask` with exported functions (`EXPORT_SYMBOL_GPL`) `hashiros_register_module()`, `hashiros_unregister_module()`, and `hashiros_get_module_status_mask()`. Each custom module sets its bit (bit 0 = `schedinfo`, bit 1 = `memstat`, bit 2 = `group_dev`) only after successful initialization and clears it in `module_exit`. `sys_get_group_info` reads this live atomic bitmask.

**Q16. Why use `atomic_t` (`atomic_or` / `atomic_andnot`) for the module status registry?**  
Because multiple modules could theoretically be loaded or unloaded simultaneously on different CPU cores, or `sys_get_group_info` could be called concurrently with `insmod`/`rmmod`. Atomic bit operations prevent race conditions without needing heavy locks.

**Q17. What is `SCHED_RR` and how does your group formula affect it?**  
`SCHED_RR` (Round-Robin) is a real-time POSIX scheduling policy where tasks of the same RT priority share the CPU in fixed time quanta (`RR_TIMESLICE`). For `G = 242729`, `((242729 % 4) + 1) * 50 ms = 100 ms`. At `HZ = 250`, `RR_TIMESLICE = (100 * 250) / 1000 = 25` jiffies.

**Q18. What is the difference between nice values and real-time priorities?**  
Nice values (`-20` to `+19`) apply ONLY to normal CFS tasks (`SCHED_NORMAL` / `SCHED_BATCH`) and control proportional CPU share weights. Real-time priorities (`1` to `99`) apply ONLY to `SCHED_FIFO` / `SCHED_RR` and enforce strict priority preemption—any runnable RT task preempts all normal CFS tasks and lower-priority RT tasks.

**Q19. Why did `schedtest.c` run two separate experiments instead of mixing nice and RT priority?**  
Because CFS nice values have no effect on `SCHED_RR` tasks, and RT priorities do not apply to `SCHED_NORMAL` tasks. Running separate experiments cleanly demonstrates proportional CPU sharing under CFS versus round-robin/preemptive behavior under `SCHED_RR`.

**Q20. What is context switching, and what is the difference between voluntary and involuntary context switches?**  
A context switch saves one task's CPU registers/state and loads another's. A **voluntary** switch (`nvcsw`) occurs when a task blocks voluntarily (waiting for I/O, sleep, mutex). An **involuntary** switch (`nivcsw`) occurs when the scheduler preempts a still-runnable task (e.g., time slice expired or higher-priority task woke up).

**Q21. Why does `schedinfo.c` use `rcu_read_lock()` around `for_each_process()`?**  
The kernel task list can change concurrently as processes fork or exit on other CPUs. Holding `rcu_read_lock()` ensures safe, lock-free traversal of the process list without risking use-after-free crashes.

**Q22. Why do `/proc` modules use `seq_file` instead of raw `proc_read`?**  
`/proc/schedinfo_g242729` can output more than a single 4 KB memory page when hundreds of processes are running. `seq_file` automatically handles multi-page buffering, partial reads, and file offsets cleanly without buffer overflows.

**Q23. What is virtual memory, and what is the difference between VSZ and RSS?**  
Virtual memory gives every process its own isolated virtual address space mapped to physical RAM via page tables. **VSZ** (Virtual Set Size, `mm->total_vm`) is the total virtual address space reserved by the process. **RSS** (Resident Set Size, `get_mm_rss(mm)`) is the portion actually resident in physical RAM frames right now.

**Q24. What is a VMA (`struct vm_area_struct`)?**  
A VMA represents a contiguous region of a process's virtual address space with uniform permissions (`r/w/x/p/s`), such as code (`.text`), heap, stack, or an anonymous `malloc()`/`mmap()` allocation. In Linux 6.6, VMAs are stored in a Maple Tree and iterated with `VMA_ITERATOR` and `for_each_vma()`.

**Q25. What is `struct mm_struct`, and why do we use `get_task_mm()` + `mmap_read_lock()`?**  
`mm_struct` describes a process's entire virtual address space. `get_task_mm()` safely increments its reference count (preventing it from being freed while we inspect it, and returning `NULL` for kernel threads). `mmap_read_lock(mm)` prevents concurrent `mmap`/`munmap` operations from corrupting VMA structures while we read them.

**Q26. What is the difference between a minor page fault and a major page fault?**  
A **minor page fault** (`min_flt`) happens when a virtual page is valid (e.g., freshly `malloc`'d and touched via `memset()`), so the kernel maps a zero-filled RAM frame without disk I/O. A **major page fault** (`maj_flt`) requires reading the page from secondary storage (disk/swap).

**Q27. Why does `/proc/memstat_g242729` use permission `0666`, and how did you keep it safe?**  
`0666` allows the non-root `memtest` program to write its own PID into `/proc/memstat_g242729`. To keep it safe, `memstat_write()` strictly limits input length (< 32 bytes), parses only a positive base-10 integer via `kstrtoint()`, verifies the PID exists, rejects malformed input (`-EINVAL`/`-ESRCH`), and performs no privileged actions or process kills.

**Q28. Why did `memtest.c` call `memset()` after `malloc()`?**  
Linux uses lazy allocation (demand paging): `malloc()` increases VSZ immediately, but physical RAM pages (RSS) are not allocated until the process actually writes to those pages. Calling `memset()` touches every page, triggering minor page faults and pushing RSS past the 96 MB threshold.

**Q29. What happens when a process exceeds the 96 MB memory threshold in `memstat.ko`?**  
The module logs a `KERN_WARNING` message with the process PID, name, RSS, VSZ, and VMA count (visible in `dmesg`) and reports `EXCEEDED - WARNING LOGGED` in `/proc/memstat_g242729`. It intentionally does NOT kill the process.

**Q30. What is a character device driver?**  
A character device driver provides sequential byte-stream access to a hardware or virtual device through a file node under `/dev` (like `/dev/group242729`), implementing standard `file_operations` (`open`, `release`, `read`, `write`, `llseek`, `unlocked_ioctl`).

**Q31. What are major and minor device numbers?**  
The **major number** identifies which driver handles the device; the **minor number** distinguishes specific device instances managed by that driver. We allocate them dynamically via `alloc_chrdev_region()` to avoid hardcoded conflicts.

**Q32. Why did we use a `mutex` instead of a `spinlock` in `group_dev.c`?**  
Because `copy_to_user()` and `copy_from_user()` can sleep if a userspace page needs to be faulted in. Sleeping while holding a spinlock causes a kernel deadlock/bug, whereas a `struct mutex` is sleep-safe and ideal for character device I/O.

**Q33. What is `ioctl()`, and what do `GROUP_IOC_CLEAR` and `GROUP_IOC_GET_COUNT` do?**  
`ioctl()` provides out-of-band device control commands beyond normal `read`/`write`. `GROUP_IOC_CLEAR` (`_IO`) zeroes the 2048-byte buffer and resets `data_len` to 0. `GROUP_IOC_GET_COUNT` (`_IOR`) safely copies the current number of valid bytes stored in the buffer back to userspace.

**Q34. How does `group_dev.c` prevent buffer overflow and race conditions during concurrent writes?**  
It checks `*ppos >= 2048` (returning `-ENOSPC`) and caps every write to `2048 - *ppos`. Inside `mutex_lock_interruptible(&dev_mutex)`, if the file was opened with `O_APPEND`, it atomically sets `*ppos = data_len` before writing, guaranteeing two forked processes write non-overlapping, uncorrupted records.

**Q35. What is a wait queue, and how did you use it in `group_dev.c`?**  
A wait queue (`wait_queue_head_t`) lets a reader process sleep efficiently when no data is available (`wait_event_interruptible`) instead of busy-waiting, and wakes up immediately when a writer calls `wake_up_interruptible(&read_wq)`. We provide this as an optional toggleable bonus mode (`blocking_read=1`).

**Q36. Why did we preserve a pristine copy of Linux 6.6.164 outside the project folder?**  
Comparing our modified tree against the untouched pristine tree produces a clean, minimal unified diff (`group242729.patch`) containing ONLY our actual kernel changes, and lets us dry-run verify `patch --dry-run -p1` against fresh source.

**Q37. Why do we keep the original Ubuntu kernel installed alongside `6.6.164-G242729-HashirOS`?**  
Keeping the stock Ubuntu `5.15.0-208-generic` kernel in GRUB guarantees a safe recovery boot option if a custom kernel configuration ever fails to boot.

**Q38. How does `/proc` differ from a normal disk filesystem like `ext4`?**  
`/proc` is a virtual in-memory pseudo-filesystem (`procfs`) generated dynamically by the kernel on each read. Files in `/proc` occupy zero disk blocks and reflect live kernel data structures at the moment they are read.

**Q39. How does Syscall Guard avoid harming normal Ubuntu system processes?**  
It maintains a bounded 32-entry table of explicitly registered non-system PIDs (rejecting PID <= 1, kernel threads, and non-root writes without `CAP_SYS_ADMIN`). Its hook in `kernel/fork.c` checks a single atomic counter (`hashiros_guard_active_count`), adding ~0 overhead when idle and never affecting unregistered processes.

**Q40. How does the Nanosecond Syscall Timer measure execution time without hurting performance?**  
It captures `ktime_get_ns()` at entry and exit of each custom syscall and updates in-memory counters under a brief spinlock without calling `printk()` in the hot path, exposing totals via `/proc/hashiros_syscall_stats`. Userspace `syscall_timer_test.c` separates kernel-only time (~600–1050 ns) from Ring 3/0 entry/exit overhead.

**Q41. How did you test the Safe Watchdog without running a real fork bomb?**  
I wrote a strictly bounded test (`tests/guard_watchdog_test.c`) that spawns at most 6 immediate-exit children under a registered child PID. With threshold 3 forks/5s, children 1–3 succeed and 4–6 are blocked with `-EPERM`; with `action=TERMINATE`, the watchdog cleanly sends `SIGKILL` strictly to that registered test child and logs to `/proc/kernel_alerts`.

**Q42. How does `/proc/memmap_g242729` stay safe against ASLR information leaks?**  
It walks Linux 6.6's Maple Tree VMAs (`VMA_ITERATOR`/`for_each_vma`) under `mmap_read_lock()` to show `rwxp` permissions and mapping types (`[heap]`, `[stack]`, file paths via `d_path`, `[anon]`), and enforces `can_inspect_memmap()` so non-root users can only view processes owned by their own UID (`-EACCES` for PID 1 or other users).

**Q43. Explain the difference between `read()/write()` and zero-copy `mmap()` on `/dev/group242729`.**  
`read()/write()` crosses the Ring 3 → Ring 0 boundary on every transfer, acquires `dev_mutex`, and copies data via `copy_to_user()`/`copy_from_user()`. `mmap()` uses `vm_insert_page()` once to map our single page-aligned kernel page directly into userspace virtual memory, giving 30×–61× higher throughput at the trade-off of requiring explicit userspace synchronization.

**Q44. How does `group_mmap()` prevent exposing arbitrary kernel memory?**  
It rejects non-zero `vm_pgoff`, rejects mapping lengths > `PAGE_SIZE` (`-EINVAL`), enforces file descriptor read/write permissions (`-EACCES`), sets `VM_DONTEXPAND | VM_DONTDUMP`, and inserts only the single dedicated `dev_page` with automatic kernel page refcounting.

**Q45. How does the KernelPulse GUI stay responsive without freezing?**  
It is a PyQt5 + Matplotlib desktop app (`gui/kernelpulse.py`) driven by a 1500 ms `QTimer` reading live `/proc` interfaces, `ctypes` syscall 455, and `psutil` asynchronously with Start/Stop and Refresh controls and honest status banners if any module is unloaded.
