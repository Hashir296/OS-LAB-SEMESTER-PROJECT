/* SPDX-License-Identifier: GPL-2.0 */
/*
 * include/linux/hashiros_status.h
 *
 * HashirOS (G=242729) kernel module status registry, shared system call ABI
 * structures, bounded kernel alert ring buffer API, and Syscall Guard /
 * Safe Watchdog interfaces.
 *
 * Project: Hashir-242729 (HashirOS + KernelPulse)
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#ifndef _LINUX_HASHIROS_STATUS_H
#define _LINUX_HASHIROS_STATUS_H

#include <linux/types.h>

/* Identity & Group Configuration Constants (G = 242729) */
#ifndef HASHIROS_GROUP_NUM
#define HASHIROS_GROUP_NUM        242729U
#endif
#define HASHIROS_ROLL_NO          242729U
#define HASHIROS_OS_NAME          "HashirOS"
#define HASHIROS_STUDENT_NAME     "M Hashir Hameed"
#define HASHIROS_SCHED_RR_MS      (((HASHIROS_GROUP_NUM % 4U) + 1U) * 50U)     /* 100 ms */
#define HASHIROS_MEM_THRESH_MB    (64U + 8U * (HASHIROS_GROUP_NUM % 5U))       /* 96 MB */
#define HASHIROS_DEV_BUF_SIZE     (((HASHIROS_GROUP_NUM % 4U) + 1U) * 1024U)   /* 2048 bytes */

/* Module Status Registry Bitmask Flags */
#define HASHIROS_MOD_SCHEDINFO    (1U << 0)
#define HASHIROS_MOD_MEMSTAT      (1U << 1)
#define HASHIROS_MOD_GROUP_DEV    (1U << 2)
#define HASHIROS_MOD_VALID_MASK   (HASHIROS_MOD_SCHEDINFO | \
				   HASHIROS_MOD_MEMSTAT   | \
				   HASHIROS_MOD_GROUP_DEV)

/* Syscall Guard & Memory Breach Action Modes */
#define HASHIROS_ACT_ALERT_ONLY   0U
#define HASHIROS_ACT_PAUSE        1U
#define HASHIROS_ACT_TERMINATE    2U

/* Shared Structure for System Call 1: sys_get_proc_info */
struct hashiros_proc_info {
	s32 pid;
	s32 tgid;
	s32 ppid;
	s32 nice;
	s64 state;
	char comm[16];
	u64 utime_ns;
	u64 stime_ns;
	u64 nvcsw;
	u64 nivcsw;
};

/* Shared Structure for System Call 2: sys_get_group_info */
struct hashiros_group_info {
	u32 group_number;
	u32 roll_number;
	char os_name[32];
	char student_name[64];

	u32 sched_rr_timeslice_ms;
	u32 mem_threshold_mb;
	u32 dev_buffer_bytes;

	u32 kernel_hz;
	u64 uptime_sec;
	u32 sched_module_loaded;
	u32 mem_module_loaded;
	u32 dev_module_loaded;
	u32 module_status_mask;
};

/* Shared Structure for System Call 3: sys_get_target_proc_info */
struct hashiros_target_proc_info {
	s32 pid;
	s32 tgid;
	s32 ppid;
	s32 nice;
	s64 state;
	char comm[16];
	u64 vsize_bytes;
	u64 rss_pages;
	u64 min_flt;
	u64 maj_flt;
	u64 utime_ns;
	u64 stime_ns;
};

/* Exported concurrency-safe module registry API */
int hashiros_register_module(unsigned int flag);
int hashiros_unregister_module(unsigned int flag);
unsigned int hashiros_get_module_status_mask(void);

/* Exported bounded kernel alert ring buffer API (/proc/kernel_alerts) */
void hashiros_log_alert(pid_t pid, const char *category,
			const char *observed, const char *threshold,
			const char *action);

/* Exported Syscall Guard & Safe Watchdog APIs */
int hashiros_guard_check_fork(void);
int hashiros_guard_get_mem_policy(pid_t pid, u32 *limit_mb_out, u8 *action_out);

#endif /* _LINUX_HASHIROS_STATUS_H */
