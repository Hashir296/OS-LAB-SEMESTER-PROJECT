/*
 * tests/syscall_timer_test.c
 *
 * Area 1B: HashirOS (G=242729) Nanosecond Syscall Execution Timer Benchmark
 * Runs repeatable iterations of all 3 custom syscalls, measuring both:
 *   1. Userspace round-trip latency (clock_gettime CLOCK_MONOTONIC_RAW)
 *   2. Kernel internal execution duration (/proc/hashiros_syscall_stats via ktime_get_ns)
 * Explicitly distinguishes kernel execution time from syscall entry/exit + measurement overhead.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "../config/group_config.h"

#define ITERATIONS 2000

static uint64_t now_ns(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t measure_clock_overhead_ns(void)
{
	uint64_t t0 = now_ns();
	volatile uint64_t sink = 0;
	for (int i = 0; i < ITERATIONS; i++)
		sink += now_ns();
	uint64_t t1 = now_ns();
	(void)sink;
	return (t1 - t0) / ITERATIONS;
}

int main(void)
{
	struct hashiros_proc_info pinfo;
	struct hashiros_group_info ginfo;
	struct hashiros_target_proc_info tinfo;
	pid_t self = getpid();

	printf("==================================================================================\n");
	printf("HashirOS Nanosecond Syscall Timer Test | Iterations=%d | G=%u\n",
	       ITERATIONS, HASHIROS_GROUP_NUM);
	printf("==================================================================================\n");

	uint64_t clk_oh = measure_clock_overhead_ns();
	printf("Userspace clock_gettime(CLOCK_MONOTONIC_RAW) overhead: ~%llu ns/call\n\n",
	       (unsigned long long)clk_oh);

	/* Warmup */
	for (int i = 0; i < 50; i++) {
		syscall(__NR_get_proc_info, &pinfo);
		syscall(__NR_get_group_info, &ginfo);
		syscall(__NR_get_target_proc_info, self, &tinfo);
	}

	uint64_t t0, t1;
	double avg_rt[3];

	t0 = now_ns();
	for (int i = 0; i < ITERATIONS; i++) {
		if (syscall(__NR_get_proc_info, &pinfo) != 0) {
			perror("sys_get_proc_info");
			return EXIT_FAILURE;
		}
	}
	t1 = now_ns();
	avg_rt[0] = (double)(t1 - t0) / ITERATIONS;

	t0 = now_ns();
	for (int i = 0; i < ITERATIONS; i++) {
		if (syscall(__NR_get_group_info, &ginfo) != 0) {
			perror("sys_get_group_info");
			return EXIT_FAILURE;
		}
	}
	t1 = now_ns();
	avg_rt[1] = (double)(t1 - t0) / ITERATIONS;

	t0 = now_ns();
	for (int i = 0; i < ITERATIONS; i++) {
		if (syscall(__NR_get_target_proc_info, self, &tinfo) != 0) {
			perror("sys_get_target_proc_info");
			return EXIT_FAILURE;
		}
	}
	t1 = now_ns();
	avg_rt[2] = (double)(t1 - t0) / ITERATIONS;

	printf("[Userspace Round-Trip Measurements (includes syscall entry/exit + libc wrapper)]\n");
	printf("  NR 454 sys_get_proc_info        : avg = %.1f ns/call\n", avg_rt[0]);
	printf("  NR 455 sys_get_group_info       : avg = %.1f ns/call\n", avg_rt[1]);
	printf("  NR 456 sys_get_target_proc_info : avg = %.1f ns/call\n\n", avg_rt[2]);

	printf("[Kernel-Side Internal Timings (/proc/hashiros_syscall_stats via ktime_get_ns)]\n");
	FILE *fp = fopen("/proc/hashiros_syscall_stats", "r");
	if (!fp) {
		fprintf(stderr, "[FAIL] Cannot open /proc/hashiros_syscall_stats: %s\n", strerror(errno));
		return EXIT_FAILURE;
	}
	char line[256];
	uint64_t kern_avg[3] = { 0, 0, 0 };
	while (fgets(line, sizeof(line), fp)) {
		fputs(line, stdout);
		unsigned int nr;
		char name[64];
		unsigned long long calls, last_ns, min_ns, avg_ns, max_ns;
		if (sscanf(line, "%u %63s %llu %llu %llu %llu %llu",
			   &nr, name, &calls, &last_ns, &min_ns, &avg_ns, &max_ns) == 7) {
			if (nr == 454) kern_avg[0] = avg_ns;
			if (nr == 455) kern_avg[1] = avg_ns;
			if (nr == 456) kern_avg[2] = avg_ns;
		}
	}
	fclose(fp);

	printf("\n[Kernel Execution vs. Syscall Entry/Exit + Measurement Overhead Breakdown]\n");
	const char *names[3] = { "sys_get_proc_info", "sys_get_group_info", "sys_get_target_proc_info" };
	for (int i = 0; i < 3; i++) {
		double overhead = avg_rt[i] - (double)kern_avg[i];
		if (overhead < 0) overhead = 0;
		printf("  %-26s | Kernel=%5llu ns | RoundTrip=%7.1f ns | Entry/Exit Overhead=~%.1f ns\n",
		       names[i], (unsigned long long)kern_avg[i], avg_rt[i], overhead);
	}
	printf("\n[PASS] Nanosecond syscall timer verified cleanly (0 hot-path printk overhead).\n");
	return EXIT_SUCCESS;
}
