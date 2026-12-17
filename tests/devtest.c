/*
 * tests/devtest.c
 *
 * Area 4 Test Suite: HashirOS (G=242729) Character Device Driver Verification
 * Tests /dev/group242729 (buffer capacity = 2048 bytes):
 *   1. Device open/release
 *   2. Basic write & read verification
 *   3. IOCTL GROUP_IOC_GET_COUNT
 *   4. IOCTL GROUP_IOC_CLEAR
 *   5. Exact 2048-byte capacity & -ENOSPC overflow protection
 *   6. Concurrent writes from two forked processes (O_APPEND + kernel mutex)
 *   7. Reading bonus statistics from /proc/group242729_stats
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../config/group_config.h"
#include "../modules/group_dev/group_dev_ioctl.h"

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

static void show_stats_proc(void)
{
	FILE *fp = fopen(HASHIROS_DEV_STATS_PATH, "r");
	if (!fp)
		return;
	printf("\n--- Bonus Driver Statistics (%s) ---\n", HASHIROS_DEV_STATS_PATH);
	char line[256];
	while (fgets(line, sizeof(line), fp))
		fputs(line, stdout);
	fclose(fp);
}

int main(void)
{
	int fd;
	int count = -1;
	char rbuf[HASHIROS_DEV_BUF_SIZE + 64];
	char wbuf[HASHIROS_DEV_BUF_SIZE + 256];

	printf("========================================================================\n");
	printf("HashirOS Character Device Driver Test Suite | %s | Buf=%u B\n",
	       HASHIROS_DEV_PATH, HASHIROS_DEV_BUF_SIZE);
	printf("========================================================================\n\n");

	/* --- 1. Open device --- */
	fd = open(HASHIROS_DEV_PATH, O_RDWR);
	if (fd < 0) {
		fprintf(stderr, "[ERROR] Cannot open %s: %s\n", HASHIROS_DEV_PATH, strerror(errno));
		return EXIT_FAILURE;
	}
	check(fd >= 0, "Opened /dev/group242729 successfully");

	/* --- 2. Clear via IOCTL and verify count == 0 --- */
	int rc = ioctl(fd, GROUP_IOC_CLEAR);
	check(rc == 0, "IOCTL GROUP_IOC_CLEAR succeeded");

	rc = ioctl(fd, GROUP_IOC_GET_COUNT, &count);
	printf("  Byte count after CLEAR: %d\n", count);
	check(rc == 0 && count == 0, "IOCTL GROUP_IOC_GET_COUNT returned 0 after clear");

	/* --- 3. Write & Read round-trip --- */
	const char *msg = "Hello HashirOS G=242729 from M Hashir Hameed!";
	size_t msg_len = strlen(msg);
	ssize_t nw = write(fd, msg, msg_len);
	check(nw == (ssize_t)msg_len, "Wrote test string to /dev/group242729");

	rc = ioctl(fd, GROUP_IOC_GET_COUNT, &count);
	printf("  Byte count after write: %d (expected %zu)\n", count, msg_len);
	check(rc == 0 && count == (int)msg_len, "IOCTL GROUP_IOC_GET_COUNT matches written byte count");

	lseek(fd, 0, SEEK_SET);
	memset(rbuf, 0, sizeof(rbuf));
	ssize_t nr = read(fd, rbuf, sizeof(rbuf) - 1);
	printf("  Read back (%zd bytes): \"%s\"\n", nr, rbuf);
	check(nr == (ssize_t)msg_len && strcmp(rbuf, msg) == 0,
	      "Read back exact written payload cleanly");

	/* --- 4. Buffer capacity (2048 bytes) & overflow boundary --- */
	ioctl(fd, GROUP_IOC_CLEAR);
	lseek(fd, 0, SEEK_SET);
	memset(wbuf, 'H', sizeof(wbuf));
	nw = write(fd, wbuf, HASHIROS_DEV_BUF_SIZE + 128);
	printf("  Write of %u bytes capped at: %zd bytes (capacity=%u)\n",
	       HASHIROS_DEV_BUF_SIZE + 128, nw, HASHIROS_DEV_BUF_SIZE);
	check(nw == (ssize_t)HASHIROS_DEV_BUF_SIZE,
	      "Buffer write strictly capped at 2048 bytes (2 KB)");

	/* Next write at offset 2048 must return -ENOSPC */
	errno = 0;
	ssize_t nw_full = write(fd, "X", 1);
	printf("  Write when full -> ret=%zd, errno=%d (%s)\n",
	       nw_full, errno, strerror(errno));
	check(nw_full == -1 && errno == ENOSPC,
	      "Writing past 2048-byte capacity returns -ENOSPC");

	/* --- 5. Concurrent writes from 2 processes (Mutex synchronization test) --- */
	printf("\n--- Concurrent Multi-Process Write Test (Mutex Synchronization) ---\n");
	ioctl(fd, GROUP_IOC_CLEAR);
	close(fd);

	const int recs_per_proc = 40; /* 2 * 40 * 16 bytes = 1280 bytes (< 2048) */
	const char *rec1 = "AAAABBBBCCCC1111"; /* 16 bytes */
	const char *rec2 = "XXXXYYYYZZZZ2222"; /* 16 bytes */

	pid_t c1 = fork();
	if (c1 == 0) {
		int cfd = open(HASHIROS_DEV_PATH, O_WRONLY | O_APPEND);
		if (cfd < 0)
			_exit(1);
		for (int i = 0; i < recs_per_proc; i++) {
			if (write(cfd, rec1, 16) != 16)
				_exit(2);
		}
		close(cfd);
		_exit(0);
	}

	pid_t c2 = fork();
	if (c2 == 0) {
		int cfd = open(HASHIROS_DEV_PATH, O_WRONLY | O_APPEND);
		if (cfd < 0)
			_exit(1);
		for (int i = 0; i < recs_per_proc; i++) {
			if (write(cfd, rec2, 16) != 16)
				_exit(2);
		}
		close(cfd);
		_exit(0);
	}

	int st1 = 0, st2 = 0;
	waitpid(c1, &st1, 0);
	waitpid(c2, &st2, 0);

	fd = open(HASHIROS_DEV_PATH, O_RDWR);
	ioctl(fd, GROUP_IOC_GET_COUNT, &count);
	int expected_bytes = 2 * recs_per_proc * 16;
	memset(rbuf, 0, sizeof(rbuf));
	nr = read(fd, rbuf, HASHIROS_DEV_BUF_SIZE);

	int cnt1 = 0, cnt2 = 0, corrupted = 0;
	for (int off = 0; off + 16 <= (int)nr; off += 16) {
		if (memcmp(rbuf + off, rec1, 16) == 0)
			cnt1++;
		else if (memcmp(rbuf + off, rec2, 16) == 0)
			cnt2++;
		else
			corrupted++;
	}

	printf("  Expected bytes=%d | Actual count=%d | Read=%zd\n", expected_bytes, count, nr);
	printf("  Process 1 records=%d | Process 2 records=%d | Corrupted records=%d\n",
	       cnt1, cnt2, corrupted);

	check(WIFEXITED(st1) && WEXITSTATUS(st1) == 0 &&
	      WIFEXITED(st2) && WEXITSTATUS(st2) == 0 &&
	      count == expected_bytes && nr == expected_bytes &&
	      cnt1 == recs_per_proc && cnt2 == recs_per_proc && corrupted == 0,
	      "Two concurrent writers produced 0 corrupted records (mutex verified)");

	close(fd);
	show_stats_proc();

	printf("\n========================================================================\n");
	printf("Device Driver Test Summary: %d PASSED, %d FAILED\n", passed, failed);
	printf("========================================================================\n");
	return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
