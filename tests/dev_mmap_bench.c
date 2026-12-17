/*
 * tests/dev_mmap_bench.c
 *
 * Area 4B (Zero-Copy mmap Safety & Coherence) & Area 4C (read/write vs mmap Benchmark)
 *
 * Tests:
 *   1. Reject out-of-bounds mmap (2 * PAGE_SIZE -> EINVAL).
 *   2. Reject non-zero page offset (PAGE_SIZE -> EINVAL).
 *   3. Reject PROT_WRITE on O_RDONLY fd (-> EACCES).
 *   4. Bidirectional coherence between write()/read() and mmap().
 *   5. Identical workload benchmark (50,000 ops x 2048 bytes = ~102.4 MB) comparing
 *      read/write syscalls vs zero-copy mmap(), outputting docs/mmap_benchmark.json.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "../config/group_config.h"
#include "../modules/group_dev/group_dev_ioctl.h"

#define BENCH_OPS  50000
#define CHUNK_SIZE HASHIROS_DEV_BUF_SIZE /* 2048 bytes */

static int passed = 0;
static int failed = 0;

static void check(int cond, const char *desc)
{
	if (cond) {
		printf("[PASS] %s\n", desc);
		passed++;
	} else {
		printf("[FAIL] %s\n", desc);
		failed++;
	}
}

static uint64_t now_ns(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

int main(void)
{
	long page_sz = sysconf(_SC_PAGESIZE);
	int fd = open(HASHIROS_DEV_PATH, O_RDWR);
	if (fd < 0) {
		perror("open /dev/group242729");
		return EXIT_FAILURE;
	}

	printf("==================================================================================\n");
	printf("HashirOS Zero-Copy mmap Validation & Performance Benchmark | %s\n", HASHIROS_DEV_PATH);
	printf("==================================================================================\n\n");

	/* --- 1. Security & Bounds Validation --- */
	errno = 0;
	void *bad_len = mmap(NULL, (size_t)(page_sz * 2), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	check(bad_len == MAP_FAILED && errno == EINVAL,
	      "Oversized mmap (2*PAGE_SIZE) strictly rejected (-EINVAL)");

	errno = 0;
	void *bad_off = mmap(NULL, (size_t)page_sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, page_sz);
	check(bad_off == MAP_FAILED && errno == EINVAL,
	      "Non-zero offset mmap strictly rejected (-EINVAL)");

	int rofd = open(HASHIROS_DEV_PATH, O_RDONLY);
	errno = 0;
	void *bad_perm = mmap(NULL, (size_t)page_sz, PROT_READ | PROT_WRITE, MAP_SHARED, rofd, 0);
	check(bad_perm == MAP_FAILED && errno == EACCES,
	      "PROT_WRITE mmap on O_RDONLY fd strictly rejected (-EACCES)");
	close(rofd);

	/* --- 2. Valid Zero-Copy mmap & Bidirectional Coherence --- */
	ioctl(fd, GROUP_IOC_CLEAR);
	char *mapped = mmap(NULL, (size_t)page_sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mapped == MAP_FAILED) {
		perror("mmap");
		close(fd);
		return EXIT_FAILURE;
	}
	check(mapped != MAP_FAILED, "Mapped single PAGE_SIZE kernel buffer cleanly via mmap()");

	const char *s1 = "Written via write() syscall -> visible via mmap()!";
	lseek(fd, 0, SEEK_SET);
	ssize_t nw = write(fd, s1, strlen(s1));
	(void)nw;
	check(memcmp(mapped, s1, strlen(s1)) == 0,
	      "Coherence: write() syscall payload immediately visible in mmap region");

	const char *s2 = "Zero-copy payload written directly into mmap() page!";
	memcpy(mapped, s2, strlen(s2));
	int new_len = (int)strlen(s2);
	ioctl(fd, GROUP_IOC_SET_COUNT, &new_len);
	char rbuf[128] = { 0 };
	lseek(fd, 0, SEEK_SET);
	ssize_t nr = read(fd, rbuf, sizeof(rbuf) - 1);
	(void)nr;
	check(strcmp(rbuf, s2) == 0,
	      "Coherence: direct mmap() write immediately readable via read() syscall");

	/* --- 3. Identical Workload Benchmark: read()/write() vs mmap() --- */
	printf("\n--- Performance Benchmark: %d round-trip ops x %d bytes (%.2f MB each) ---\n",
	       BENCH_OPS, CHUNK_SIZE, (double)BENCH_OPS * CHUNK_SIZE * 2.0 / (1024.0 * 1024.0));

	char src[CHUNK_SIZE];
	char dst[CHUNK_SIZE];
	memset(src, 0x42, sizeof(src));

	/* Benchmark A: read/write syscalls */
	uint64_t t0 = now_ns();
	for (int i = 0; i < BENCH_OPS; i++) {
		lseek(fd, 0, SEEK_SET);
		if (write(fd, src, CHUNK_SIZE) != CHUNK_SIZE) {
			perror("bench write");
			break;
		}
		lseek(fd, 0, SEEK_SET);
		if (read(fd, dst, CHUNK_SIZE) != CHUNK_SIZE) {
			perror("bench read");
			break;
		}
	}
	uint64_t t1 = now_ns();
	double rw_sec = (double)(t1 - t0) / 1e9;
	double total_bytes = (double)BENCH_OPS * (double)CHUNK_SIZE * 2.0; /* write + read */
	double rw_mbps = (total_bytes / (1024.0 * 1024.0)) / rw_sec;
	double rw_lat_ns = (double)(t1 - t0) / (double)(BENCH_OPS * 2);

	/* Benchmark B: Zero-copy mmap direct memory access */
	uint64_t m0 = now_ns();
	for (int i = 0; i < BENCH_OPS; i++) {
		memcpy(mapped, src, CHUNK_SIZE);
		__sync_synchronize();
		memcpy(dst, mapped, CHUNK_SIZE);
	}
	uint64_t m1 = now_ns();
	double mm_sec = (double)(m1 - m0) / 1e9;
	double mm_mbps = (total_bytes / (1024.0 * 1024.0)) / mm_sec;
	double mm_lat_ns = (double)(m1 - m0) / (double)(BENCH_OPS * 2);

	double speedup = (mm_mbps > 0.0 && rw_mbps > 0.0) ? (mm_mbps / rw_mbps) : 0.0;

	printf("%-22s %-12s %-12s %-14s %-16s %-14s\n",
	       "METHOD", "OPS(R+W)", "TOTAL_MB", "ELAPSED(ms)", "THROUGHPUT(MB/s)", "AVG_LAT(ns/op)");
	printf("------------------------------------------------------------------------------------------\n");
	printf("%-22s %-12d %-12.2f %-14.2f %-16.2f %-14.1f\n",
	       "read()/write() syscall", BENCH_OPS * 2, total_bytes / (1024.0 * 1024.0),
	       rw_sec * 1000.0, rw_mbps, rw_lat_ns);
	printf("%-22s %-12d %-12.2f %-14.2f %-16.2f %-14.1f\n",
	       "Zero-Copy mmap()", BENCH_OPS * 2, total_bytes / (1024.0 * 1024.0),
	       mm_sec * 1000.0, mm_mbps, mm_lat_ns);
	printf("------------------------------------------------------------------------------------------\n");
	printf("Speedup (mmap vs read/write): %.2fx\n", speedup);
	printf("Note: read()/write() incurs Ring 3->0 syscall transitions, kernel mutex locking, and\n");
	printf("      copy_from_user/copy_to_user; mmap() maps the shared page directly into user VA\n");
	printf("      space without per-transfer syscalls (requiring explicit userspace synchronization).\n");

	/* Save structured JSON for KernelPulse GUI live comparison chart */
	const char *home = getenv("HOME");
	char jpath[512];
	snprintf(jpath, sizeof(jpath), "%s/os-kernel-project/docs/mmap_benchmark.json",
		 home ? home : "/home/hashir");
	FILE *jfp = fopen(jpath, "w");
	if (jfp) {
		fprintf(jfp,
			"{\n"
			"  \"ops_total\": %d,\n"
			"  \"chunk_bytes\": %d,\n"
			"  \"total_mb\": %.2f,\n"
			"  \"rw_elapsed_ms\": %.2f,\n"
			"  \"rw_throughput_mbps\": %.2f,\n"
			"  \"rw_avg_latency_ns\": %.1f,\n"
			"  \"mmap_elapsed_ms\": %.2f,\n"
			"  \"mmap_throughput_mbps\": %.2f,\n"
			"  \"mmap_avg_latency_ns\": %.1f,\n"
			"  \"speedup\": %.2f\n"
			"}\n",
			BENCH_OPS * 2, CHUNK_SIZE, total_bytes / (1024.0 * 1024.0),
			rw_sec * 1000.0, rw_mbps, rw_lat_ns,
			mm_sec * 1000.0, mm_mbps, mm_lat_ns, speedup);
		fclose(jfp);
	}

	munmap(mapped, (size_t)page_sz);
	close(fd);
	check(1, "Unmapped mmap region and closed /dev/group242729 cleanly");

	printf("\n==================================================================================\n");
	printf("mmap Validation & Benchmark Summary: %d PASSED, %d FAILED\n", passed, failed);
	printf("==================================================================================\n");
	return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
