/*
 * tests/mem_guard_test.c
 *
 * Area 3 Advanced Verification:
 *   A. /proc/memmap_g242729 (rwxp virtual memory address map + UID access check)
 *   B. Runtime per-process memory limit validation (reject invalid values, record LIMIT_CHANGE)
 *   C. Controlled memory-breach responses on dedicated registered test processes:
 *        - Mode 0: ALERT_ONLY
 *        - Mode 1: PAUSE (SIGSTOP verified via WUNTRACED, then resumed & cleaned up)
 *        - Mode 2: TERMINATE (SIGKILL verified via WIFSIGNALED)
 *   D. /proc/kernel_alerts verification
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define GUARD_PROC  "/proc/hashiros_guard"
#define MEMMAP_PROC "/proc/memmap_g242729"
#define ALERTS_PROC "/proc/kernel_alerts"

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

static int write_proc(const char *path, const char *data)
{
	int fd = open(path, O_WRONLY);
	if (fd < 0)
		return -errno;
	ssize_t n = write(fd, data, strlen(data));
	int err = (n < 0) ? -errno : 0;
	close(fd);
	return err;
}

static pid_t spawn_mem_burner(int alloc_mb, int start_fd)
{
	pid_t pid = fork();
	if (pid == 0) {
		char go;
		ssize_t r = read(start_fd, &go, 1);
		(void)r;
		close(start_fd);

		size_t bytes = (size_t)alloc_mb * 1024UL * 1024UL;
		unsigned char *buf = malloc(bytes);
		if (!buf) _exit(2);
		memset(buf, 0xA5, bytes);
		/* Prevent -O2 dead-store / malloc-free elimination */
		volatile unsigned long checksum = 0;
		for (size_t off = 0; off < bytes; off += 4096)
			checksum += buf[off];
		/* Stay alive briefly so 200ms kernel monitor detects RSS breach cleanly */
		usleep(1200000);
		if (checksum == 0) _exit(3);
		free(buf);
		_exit(0);
	}
	return pid;
}

int main(void)
{
	char cmd[128];

	printf("==================================================================================\n");
	printf("HashirOS Memory Map, Runtime Limit & Breach Protection Test Suite | G=242729\n");
	printf("==================================================================================\n\n");

	if (geteuid() != 0) {
		fprintf(stderr, "Run with 'sudo ./tests/mem_guard_test' to test admin runtime limits.\n");
		return EXIT_FAILURE;
	}

	/* --- A. Memory Address Map (/proc/memmap_g242729) --- */
	printf("--- [A] Testing /proc/memmap_g242729 (rwxp format + mapping types) ---\n");
	snprintf(cmd, sizeof(cmd), "%d\n", (int)getpid());
	check(write_proc(MEMMAP_PROC, cmd) == 0, "Selected own PID in /proc/memmap_g242729");

	FILE *fp = fopen(MEMMAP_PROC, "r");
	int has_rwxp = 0, has_type = 0, line_cnt = 0;
	if (fp) {
		char line[512];
		while (fgets(line, sizeof(line), fp)) {
			if (line_cnt < 18) fputs(line, stdout);
			if (strstr(line, "r-xp") || strstr(line, "rw-p") || strstr(line, "r--p"))
				has_rwxp = 1;
			if (strstr(line, "[stack]") || strstr(line, "[heap]") || strstr(line, "[vdso]") || strstr(line, "/"))
				has_type = 1;
			line_cnt++;
		}
		fclose(fp);
	}
	check(has_rwxp && has_type, "/proc/memmap_g242729 reports start/end addresses, rwxp perms, and mapping types");

	/* Access restriction check: non-root (UID 1000) reading PID 1's memmap must be denied (-EACCES) */
	pid_t acc_c = fork();
	if (acc_c == 0) {
		if (setgid(1000) == 0 && setuid(1000) == 0) {
			write_proc(MEMMAP_PROC, "1\n");
			int fd = open(MEMMAP_PROC, O_RDONLY);
			if (fd < 0) _exit(1);
			char tmp[64];
			ssize_t nr = read(fd, tmp, sizeof(tmp));
			int e = errno;
			close(fd);
			_exit((nr < 0 && e == EACCES) ? 0 : 2);
		}
		_exit(3);
	}
	int st = 0;
	waitpid(acc_c, &st, 0);
	check(WIFEXITED(st) && WEXITSTATUS(st) == 0,
	      "Access restriction: non-root reading PID 1 memory map denied (-EACCES)");

	/* --- B. Runtime Memory Limit Validation --- */
	printf("\n--- [B] Testing Runtime Memory Limit Validation ---\n");
	check(write_proc(GUARD_PROC, "set_mem 1 64 0\n") == -EINVAL,
	      "Invalid PID (1) rejected for set_mem (-EINVAL)");
	check(write_proc(GUARD_PROC, "set_mem 999999 -10 0\n") == -EINVAL,
	      "Negative memory limit rejected (-EINVAL)");
	check(write_proc(GUARD_PROC, "set_mem 999999 99999 0\n") == -EINVAL,
	      "Out-of-range memory limit (>4096 MB) rejected (-EINVAL)");

	/* --- C1. Breach Mode 0: ALERT_ONLY --- */
	printf("\n--- [C1] Controlled Memory Breach: Mode 0 (ALERT_ONLY, limit=24 MB, alloc=40 MB) ---\n");
	int pfd[2];
	if (pipe(pfd) != 0) return EXIT_FAILURE;
	pid_t c_alert = spawn_mem_burner(40, pfd[0]);
	close(pfd[0]);
	snprintf(cmd, sizeof(cmd), "register %d 64 0 0 0\n", (int)c_alert);
	write_proc(GUARD_PROC, cmd);
	/* Test runtime limit change from 64 MB -> 24 MB (logs LIMIT_CHANGE) */
	snprintf(cmd, sizeof(cmd), "set_mem %d 24 0\n", (int)c_alert);
	check(write_proc(GUARD_PROC, cmd) == 0, "Runtime limit changed 64 MB -> 24 MB (ALERT_ONLY)");
	ssize_t wr = write(pfd[1], "G", 1); (void)wr; close(pfd[1]);
	waitpid(c_alert, &st, 0);
	check(WIFEXITED(st) && WEXITSTATUS(st) == 0,
	      "Mode 0 (ALERT_ONLY): process completed cleanly while MEM_BREACH warning logged");

	/* --- C2. Breach Mode 1: PAUSE (SIGSTOP) --- */
	printf("\n--- [C2] Controlled Memory Breach: Mode 1 (PAUSE / SIGSTOP, limit=24 MB, alloc=40 MB) ---\n");
	if (pipe(pfd) != 0) return EXIT_FAILURE;
	pid_t c_pause = spawn_mem_burner(40, pfd[0]);
	close(pfd[0]);
	snprintf(cmd, sizeof(cmd), "register %d 24 0 0 1\n", (int)c_pause);
	write_proc(GUARD_PROC, cmd);
	wr = write(pfd[1], "G", 1); (void)wr; close(pfd[1]);
	waitpid(c_pause, &st, WUNTRACED);
	int was_stopped = (WIFSTOPPED(st) && WSTOPSIG(st) == SIGSTOP);
	printf("  Child PID %d status: stopped=%d sig=%d\n",
	       (int)c_pause, WIFSTOPPED(st), WIFSTOPPED(st) ? WSTOPSIG(st) : 0);
	check(was_stopped, "Mode 1 (PAUSE): registered test process paused cleanly via SIGSTOP");
	/* Cleanly resume and stop the test child */
	snprintf(cmd, sizeof(cmd), "unregister %d\n", (int)c_pause);
	write_proc(GUARD_PROC, cmd);
	kill(c_pause, SIGKILL);
	waitpid(c_pause, NULL, 0);

	/* --- C3. Breach Mode 2: TERMINATE (SIGKILL) --- */
	printf("\n--- [C3] Controlled Memory Breach: Mode 2 (TERMINATE / SIGKILL, limit=24 MB, alloc=40 MB) ---\n");
	if (pipe(pfd) != 0) return EXIT_FAILURE;
	pid_t c_kill = spawn_mem_burner(40, pfd[0]);
	close(pfd[0]);
	snprintf(cmd, sizeof(cmd), "register %d 24 0 0 2\n", (int)c_kill);
	write_proc(GUARD_PROC, cmd);
	wr = write(pfd[1], "G", 1); (void)wr; close(pfd[1]);
	waitpid(c_kill, &st, 0);
	printf("  Child PID %d status: signaled=%d sig=%d\n",
	       (int)c_kill, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : 0);
	check(WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL,
	      "Mode 2 (TERMINATE): registered test process cleanly terminated via SIGKILL");

	/* --- D. Verify /proc/kernel_alerts --- */
	printf("\n--- [D] Recent Events in /proc/kernel_alerts ---\n");
	fp = fopen(ALERTS_PROC, "r");
	int saw_limit = 0, saw_breach = 0;
	if (fp) {
		char line[256];
		while (fgets(line, sizeof(line), fp)) {
			if (strstr(line, "LIMIT_CHANGE")) saw_limit = 1;
			if (strstr(line, "MEM_BREACH")) saw_breach = 1;
			fputs(line, stdout);
		}
		fclose(fp);
	}
	check(saw_limit && saw_breach, "/proc/kernel_alerts captured LIMIT_CHANGE and MEM_BREACH events");

	printf("\n==================================================================================\n");
	printf("Memory Map & Breach Protection Summary: %d PASSED, %d FAILED\n", passed, failed);
	printf("==================================================================================\n");
	return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
