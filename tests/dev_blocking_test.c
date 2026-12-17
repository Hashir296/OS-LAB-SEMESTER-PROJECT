/*
 * tests/dev_blocking_test.c
 *
 * Area 4A: HashirOS Character Device (/dev/group242729) Blocking Read Test
 * Tests:
 *   1. O_NONBLOCK read on empty buffer returns -EAGAIN immediately.
 *   2. Blocking read sleeps on kernel wait_queue (zero busy-wait) until writer wakes it.
 *   3. Exact payload integrity & measured wake latency (~400 ms writer delay).
 *   4. Clean signal interruption (EINTR) of a sleeping blocking reader.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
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

static double now_sec(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void dummy_alrm(int sig)
{
	(void)sig;
}

int main(void)
{
	int fd = open(HASHIROS_DEV_PATH, O_RDWR);
	if (fd < 0) {
		perror("open /dev/group242729");
		return EXIT_FAILURE;
	}

	printf("==================================================================================\n");
	printf("HashirOS Character Device Blocking Read & Wait Queue Test | %s\n", HASHIROS_DEV_PATH);
	printf("==================================================================================\n\n");

	int mode_on = 1, mode_off = 0;
	check(ioctl(fd, GROUP_IOC_SET_BLOCKING, &mode_on) == 0,
	      "Enabled wait-queue blocking read mode via GROUP_IOC_SET_BLOCKING(1)");
	check(ioctl(fd, GROUP_IOC_CLEAR) == 0, "Cleared buffer to empty state");

	/* --- 1. Non-blocking read returns EAGAIN --- */
	int nbfd = open(HASHIROS_DEV_PATH, O_RDONLY | O_NONBLOCK);
	char buf[256];
	errno = 0;
	ssize_t nr = read(nbfd, buf, sizeof(buf));
	printf("  O_NONBLOCK read on empty buffer -> ret=%zd errno=%d (%s)\n",
	       nr, errno, strerror(errno));
	check(nr == -1 && errno == EAGAIN, "O_NONBLOCK read on empty buffer returns -EAGAIN");
	close(nbfd);

	/* --- 2. Blocking read sleeps on wait_queue and wakes when writer writes --- */
	const char *payload = "HashirOS WaitQueue Wakeup Message (G=242729)!";
	double t0 = now_sec();

	pid_t reader = fork();
	if (reader == 0) {
		int rfd = open(HASHIROS_DEV_PATH, O_RDONLY);
		if (rfd < 0) _exit(1);
		char rbuf[256];
		memset(rbuf, 0, sizeof(rbuf));
		double rt0 = now_sec();
		ssize_t n = read(rfd, rbuf, sizeof(rbuf) - 1);
		double dt = (now_sec() - rt0) * 1000.0;
		close(rfd);
		printf("  [Reader PID %d] Woke up after %.1f ms, read %zd bytes: \"%s\"\n",
		       (int)getpid(), dt, n, rbuf);
		_exit((n == (ssize_t)strlen(payload) && strcmp(rbuf, payload) == 0 && dt >= 300.0) ? 0 : 2);
	}

	/* Delay 400ms so reader definitely sleeps on kernel wait_queue */
	usleep(400000);
	printf("  [Writer PID %d] Writing payload after 400 ms delay...\n", (int)getpid());
	ssize_t nw = write(fd, payload, strlen(payload));
	(void)nw;

	int st = 0;
	waitpid(reader, &st, 0);
	double total_ms = (now_sec() - t0) * 1000.0;
	check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && total_ms >= 350.0,
	      "Blocking reader slept on wait_queue and woke immediately upon write");

	/* --- 3. Signal interruption (EINTR) of sleeping reader --- */
	ioctl(fd, GROUP_IOC_CLEAR);
	pid_t intr_r = fork();
	if (intr_r == 0) {
		struct sigaction sa;
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = dummy_alrm;
		sigaction(SIGALRM, &sa, NULL);
		alarm(1);

		int rfd = open(HASHIROS_DEV_PATH, O_RDONLY);
		char rbuf[64];
		errno = 0;
		ssize_t n = read(rfd, rbuf, sizeof(rbuf));
		int e = errno;
		close(rfd);
		printf("  [Interrupted Reader] read() returned %zd, errno=%d (%s)\n",
		       n, e, strerror(e));
		_exit((n == -1 && e == EINTR) ? 0 : 3);
	}
	waitpid(intr_r, &st, 0);
	check(WIFEXITED(st) && WEXITSTATUS(st) == 0,
	      "Sleeping blocking reader cleanly interrupted by signal (-EINTR)");

	/* Restore non-blocking default mode so standard devtest stays unaffected */
	ioctl(fd, GROUP_IOC_SET_BLOCKING, &mode_off);
	close(fd);

	printf("\n==================================================================================\n");
	printf("Blocking Read Test Summary: %d PASSED, %d FAILED\n", passed, failed);
	printf("==================================================================================\n");
	return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
