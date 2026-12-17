/* SPDX-License-Identifier: GPL-2.0 */
/*
 * group_config.h - Central C configuration & shared ABI definitions for HashirOS
 *
 * Project: Hashir-242729 (HashirOS)
 * Student: M Hashir Hameed (Roll No: 242729)
 * Group Number (G): 242729
 * Target Kernel: Linux 6.6.164 LTS (x86_64)
 */

#ifndef _HASHIROS_GROUP_CONFIG_H
#define _HASHIROS_GROUP_CONFIG_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
#endif

/* Identity Constants */
#define HASHIROS_PROJECT_ID       "Hashir-242729"
#define HASHIROS_OS_NAME          "HashirOS"
#define HASHIROS_STUDENT_NAME     "M Hashir Hameed"
#define HASHIROS_ROLL_NO          242729U
#define HASHIROS_ROLL_NO_STR      "242729"
#define HASHIROS_GROUP_NUM        242729U
#define HASHIROS_KERNEL_VER       "6.6.164"
#define HASHIROS_EXTRAVERSION     "-G242729-HashirOS"
#define HASHIROS_KERNEL_RELEASE   "6.6.164-G242729-HashirOS"

/* Group-Specific Formulas (G = 242729) */
#define HASHIROS_SCHED_RR_MS      (((HASHIROS_GROUP_NUM % 4U) + 1U) * 50U)     /* 100 ms */
#define HASHIROS_MEM_THRESH_MB    (64U + 8U * (HASHIROS_GROUP_NUM % 5U))       /* 96 MB */
#define HASHIROS_DEV_BUF_SIZE     (((HASHIROS_GROUP_NUM % 4U) + 1U) * 1024U)   /* 2048 bytes (2 KB) */

/* Device and /proc Interface Names */
#define HASHIROS_DEV_NAME         "group242729"
#define HASHIROS_DEV_PATH         "/dev/group242729"
#define HASHIROS_SCHED_PROC_NAME  "schedinfo_g242729"
#define HASHIROS_SCHED_PROC_PATH  "/proc/schedinfo_g242729"
#define HASHIROS_MEM_PROC_NAME    "memstat_g242729"
#define HASHIROS_MEM_PROC_PATH    "/proc/memstat_g242729"
#define HASHIROS_DEV_STATS_NAME   "group242729_stats"
#define HASHIROS_DEV_STATS_PATH   "/proc/group242729_stats"

/* Module Status Registry Bitmask Flags */
#define HASHIROS_MOD_SCHEDINFO    (1U << 0)
#define HASHIROS_MOD_MEMSTAT      (1U << 1)
#define HASHIROS_MOD_GROUP_DEV    (1U << 2)

/*
 * System call numbers are assigned ONLY after inspecting
 * arch/x86/entry/syscalls/syscall_64.tbl in Linux 6.6.164.
 * (Populated in Phase 3 once verified against kernel source.)
 */
#ifndef __NR_get_proc_info
#define __NR_get_proc_info        454
#endif
#ifndef __NR_get_group_info
#define __NR_get_group_info       455
#endif
#ifndef __NR_get_target_proc_info
#define __NR_get_target_proc_info 456
#endif

/* Shared UAPI Structure for System Call 1: sys_get_proc_info */
struct hashiros_proc_info {
	int32_t  pid;
	int32_t  tgid;
	int32_t  ppid;
	int32_t  nice;
	int64_t  state;
	char     comm[16];
	uint64_t utime_ns;
	uint64_t stime_ns;
	uint64_t nvcsw;
	uint64_t nivcsw;
};

/* Shared UAPI Structure for System Call 2: sys_get_group_info */
struct hashiros_group_info {
	/* Group Identity */
	uint32_t group_number;
	uint32_t roll_number;
	char     os_name[32];
	char     student_name[64];

	/* Group-Specific Configuration */
	uint32_t sched_rr_timeslice_ms;
	uint32_t mem_threshold_mb;
	uint32_t dev_buffer_bytes;

	/* Live Kernel Information */
	uint32_t kernel_hz;
	uint64_t uptime_sec;
	uint32_t sched_module_loaded;
	uint32_t mem_module_loaded;
	uint32_t dev_module_loaded;
	uint32_t module_status_mask;
};

/* Shared UAPI Structure for System Call 3: sys_get_target_proc_info */
struct hashiros_target_proc_info {
	int32_t  pid;
	int32_t  tgid;
	int32_t  ppid;
	int32_t  nice;
	int64_t  state;
	char     comm[16];
	uint64_t vsize_bytes;
	uint64_t rss_pages;
	uint64_t min_flt;
	uint64_t maj_flt;
	uint64_t utime_ns;
	uint64_t stime_ns;
};

#endif /* _HASHIROS_GROUP_CONFIG_H */
