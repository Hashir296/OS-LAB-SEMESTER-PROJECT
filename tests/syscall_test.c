/*
 * tests/syscall_test.c
 *
 * Area 1 Test Suite: HashirOS (G=242729) Custom System Calls Verification
 * Tests:
 *   - Syscall 454: sys_get_proc_info
 *   - Syscall 455: sys_get_group_info (group identity, config, live HZ, live uptime, live module registry)
 *   - Syscall 456: sys_get_target_proc_info (self, PID 1, exited/invalid PID, error codes)
 *   - Pointer validation: NULL (-> EINVAL) and invalid address (-> EFAULT)
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../config/group_config.h"

static int passed = 0;
static int failed = 0;

static void check(int cond, const char *name)
{
	if (cond) {
		printf("[PASS] %s\n", name);
		passed++;
	} else {
		printf("[FAIL] %s\n", name);
		failed++;
	}
}

static void burn_brief_cpu(void)
{
	volatile unsigned long acc = 0;
	for (unsigned long i = 0; i < 5000000UL; i++)
		acc += i;
	(void)acc;
}

int main(void)
{
	struct hashiros_proc_info pinfo;
	struct hashiros_group_info ginfo;
	struct hashiros_target_proc_info tinfo;
	long ret;

	printf("========================================================================\n");
	printf("HashirOS System Call Test Suite | Project: %s | G=%u\n",
	       HASHIROS_PROJECT_ID, HASHIROS_GROUP_NUM);
	printf("========================================================================\n\n");

	burn_brief_cpu();

	/* --- TEST 1: sys_get_proc_info --- */
	printf("--- [1] Testing sys_get_proc_info (NR=%d) ---\n", __NR_get_proc_info);
	memset(&pinfo, 0, sizeof(pinfo));
	errno = 0;
	ret = syscall(__NR_get_proc_info, &pinfo);
	if (ret == 0) {
		printf("  PID        : %d (expected %d)\n", pinfo.pid, (int)getpid());
		printf("  TGID       : %d\n", pinfo.tgid);
		printf("  PPID       : %d (expected %d)\n", pinfo.ppid, (int)getppid());
		printf("  Comm       : %s\n", pinfo.comm);
		printf("  Nice       : %d\n", pinfo.nice);
		printf("  State      : %lld\n", (long long)pinfo.state);
		printf("  User Time  : %llu ns\n", (unsigned long long)pinfo.utime_ns);
		printf("  Sys Time   : %llu ns\n", (unsigned long long)pinfo.stime_ns);
		printf("  Vol CSW    : %llu\n", (unsigned long long)pinfo.nvcsw);
		printf("  Invol CSW  : %llu\n", (unsigned long long)pinfo.nivcsw);
	} else {
		printf("  Error: ret=%ld errno=%d (%s)\n", ret, errno, strerror(errno));
	}
	check(ret == 0 && pinfo.pid == (int32_t)getpid() && pinfo.ppid == (int32_t)getppid(),
	      "sys_get_proc_info returns valid calling process metadata");

	/* --- TEST 2: sys_get_group_info --- */
	printf("\n--- [2] Testing sys_get_group_info (NR=%d) ---\n", __NR_get_group_info);
	memset(&ginfo, 0, sizeof(ginfo));
	errno = 0;
	ret = syscall(__NR_get_group_info, &ginfo);
	if (ret == 0) {
		printf("  OS Name              : %s\n", ginfo.os_name);
		printf("  Student Name         : %s\n", ginfo.student_name);
		printf("  Group Number (G)     : %u\n", ginfo.group_number);
		printf("  Roll Number          : %u\n", ginfo.roll_number);
		printf("  SCHED_RR Time Slice  : %u ms\n", ginfo.sched_rr_timeslice_ms);
		printf("  Memory Threshold     : %u MB\n", ginfo.mem_threshold_mb);
		printf("  Device Buffer Size   : %u bytes\n", ginfo.dev_buffer_bytes);
		printf("  Live Kernel HZ       : %u\n", ginfo.kernel_hz);
		printf("  Live System Uptime   : %llu seconds\n", (unsigned long long)ginfo.uptime_sec);
		printf("  Scheduler Module     : %s\n", ginfo.sched_module_loaded ? "LOADED" : "NOT LOADED");
		printf("  Memory Module        : %s\n", ginfo.mem_module_loaded ? "LOADED" : "NOT LOADED");
		printf("  Device Driver Module : %s\n", ginfo.dev_module_loaded ? "LOADED" : "NOT LOADED");
		printf("  Module Status Mask   : 0x%x\n", ginfo.module_status_mask);
	} else {
		printf("  Error: ret=%ld errno=%d (%s)\n", ret, errno, strerror(errno));
	}
	check(ret == 0 &&
	      ginfo.group_number == HASHIROS_GROUP_NUM &&
	      ginfo.roll_number == HASHIROS_ROLL_NO &&
	      ginfo.sched_rr_timeslice_ms == HASHIROS_SCHED_RR_MS &&
	      ginfo.mem_threshold_mb == HASHIROS_MEM_THRESH_MB &&
	      ginfo.dev_buffer_bytes == HASHIROS_DEV_BUF_SIZE &&
	      ginfo.kernel_hz > 0 &&
	      ginfo.uptime_sec > 0,
	      "sys_get_group_info returns accurate group config, live HZ, and live uptime");

	/* --- TEST 3: sys_get_target_proc_info (self & PID 1) --- */
	printf("\n--- [3] Testing sys_get_target_proc_info (NR=%d) ---\n", __NR_get_target_proc_info);
	memset(&tinfo, 0, sizeof(tinfo));
	errno = 0;
	ret = syscall(__NR_get_target_proc_info, getpid(), &tinfo);
	if (ret == 0) {
		printf("  Target PID (self) : %d (%s)\n", tinfo.pid, tinfo.comm);
		printf("  TGID / PPID       : %d / %d\n", tinfo.tgid, tinfo.ppid);
		printf("  Nice / State      : %d / %lld\n", tinfo.nice, (long long)tinfo.state);
		printf("  VSZ               : %llu bytes (%llu KB)\n",
		       (unsigned long long)tinfo.vsize_bytes,
		       (unsigned long long)(tinfo.vsize_bytes >> 10));
		printf("  RSS Pages         : %llu pages\n", (unsigned long long)tinfo.rss_pages);
		printf("  Minor / Maj Flts  : %llu / %llu\n",
		       (unsigned long long)tinfo.min_flt, (unsigned long long)tinfo.maj_flt);
		printf("  User / Sys Time   : %llu ns / %llu ns\n",
		       (unsigned long long)tinfo.utime_ns, (unsigned long long)tinfo.stime_ns);
	} else {
		printf("  Error: ret=%ld errno=%d (%s)\n", ret, errno, strerror(errno));
	}
	check(ret == 0 && tinfo.pid == (int32_t)getpid() && tinfo.vsize_bytes > 0 && tinfo.rss_pages > 0,
	      "sys_get_target_proc_info succeeds for calling PID with live VSZ/RSS");

	memset(&tinfo, 0, sizeof(tinfo));
	errno = 0;
	ret = syscall(__NR_get_target_proc_info, (pid_t)1, &tinfo);
	if (ret == 0) {
		printf("  Target PID 1      : %d (%s), VSZ=%llu KB, RSS=%llu pages\n",
		       tinfo.pid, tinfo.comm,
		       (unsigned long long)(tinfo.vsize_bytes >> 10),
		       (unsigned long long)tinfo.rss_pages);
	}
	check(ret == 0 && tinfo.pid == 1, "sys_get_target_proc_info succeeds for PID 1 (init/systemd)");

	/* --- TEST 4: Error Handling (EINVAL, ESRCH, EFAULT) --- */
	printf("\n--- [4] Testing Error Handling & Pointer Validation ---\n");

	errno = 0;
	ret = syscall(__NR_get_proc_info, NULL);
	printf("  get_proc_info(NULL)         -> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == EINVAL, "get_proc_info(NULL) returns -EINVAL");

	errno = 0;
	ret = syscall(__NR_get_proc_info, (void *)0x1);
	printf("  get_proc_info(0x1)          -> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == EFAULT, "get_proc_info(bad ptr) returns -EFAULT");

	errno = 0;
	ret = syscall(__NR_get_group_info, NULL);
	printf("  get_group_info(NULL)        -> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == EINVAL, "get_group_info(NULL) returns -EINVAL");

	errno = 0;
	ret = syscall(__NR_get_group_info, (void *)0x1);
	printf("  get_group_info(0x1)         -> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == EFAULT, "get_group_info(bad ptr) returns -EFAULT");

	errno = 0;
	ret = syscall(__NR_get_target_proc_info, (pid_t)-5, &tinfo);
	printf("  get_target_proc_info(-5)    -> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == EINVAL, "get_target_proc_info(negative PID) returns -EINVAL");

	errno = 0;
	ret = syscall(__NR_get_target_proc_info, (pid_t)9999999, &tinfo);
	printf("  get_target_proc_info(9999999)-> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == ESRCH, "get_target_proc_info(nonexistent PID) returns -ESRCH");

	errno = 0;
	ret = syscall(__NR_get_target_proc_info, getpid(), (void *)0x1);
	printf("  get_target_proc_info(0x1)   -> ret=%ld, errno=%d (%s)\n", ret, errno, strerror(errno));
	check(ret == -1 && errno == EFAULT, "get_target_proc_info(bad ptr) returns -EFAULT");

	printf("\n========================================================================\n");
	printf("Syscall Test Summary: %d PASSED, %d FAILED\n", passed, failed);
	printf("========================================================================\n");
	return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
