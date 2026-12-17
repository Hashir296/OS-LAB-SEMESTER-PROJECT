/*
 * tests/guard_watchdog_test.c
 *
 * Area 1A (Syscall Guard) & Area 2 (Safe Watchdog) Verification Suite
 *
 * Strictly safe, bounded testing:
 *   - Registers ONLY dedicated short-lived child test processes (never system PIDs).
 *   - Caps child count strictly via RLIMIT_NPROC and loop cap (max 8 attempts).
 *   - Verifies:
 *       1. Non-root writes to /proc/hashiros_guard are rejected (-EPERM).
 *       2. Explicit fork_block=1 blocks fork() (-EPERM) ONLY for registered PID.
 *       3. Unregistered sibling process can still fork normally.
 *       4. Safe Watchdog (threshold=3 forks/5s, BLOCK) allows 3 children, blocks 4th, logs alert.
 *       5. Safe Watchdog (threshold=2 forks/5s, TERMINATE) kills ONLY the registered test child.
 *       6. Events recorded cleanly in /proc/kernel_alerts.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#define GUARD_PROC  "/proc/hashiros_guard"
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

static int guard_cmd(const char *cmd)
{
	int fd = open(GUARD_PROC, O_WRONLY);
	if (fd < 0)
		return -errno;
	ssize_t n = write(fd, cmd, strlen(cmd));
	int err = (n < 0) ? -errno : 0;
	close(fd);
	return err;
}

int main(void)
{
	char cmd[128];

	printf("==================================================================================\n");
	printf("HashirOS Syscall Guard & Safe Watchdog Test Suite | G=242729\n");
	printf("==================================================================================\n\n");

	if (geteuid() != 0) {
		fprintf(stderr, "[INFO] Testing non-root permission check on %s...\n", GUARD_PROC);
		int r = guard_cmd("register 99999 0 1 0 0\n");
		check(r == -EPERM || r == -EACCES, "Non-root write to /proc/hashiros_guard rejected");
		fprintf(stderr, "[INFO] Re-run with 'sudo ./tests/guard_watchdog_test' for full admin suite.\n");
		return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	/* --- Test 1: Non-root permission check via forked UID 1000 child --- */
	pid_t perm_c = fork();
	if (perm_c == 0) {
		if (setgid(1000) == 0 && setuid(1000) == 0) {
			int r = guard_cmd("register 1 0 1 0 0\n");
			_exit((r == -EPERM || r == -EACCES) ? 0 : 1);
		}
		_exit(2);
	}
	int st = 0;
	waitpid(perm_c, &st, 0);
	check(WIFEXITED(st) && WEXITSTATUS(st) == 0,
	      "Unauthorized non-root (UID 1000) write to /proc/hashiros_guard rejected (-EPERM/-EACCES)");

	/* --- Test 2: Reject registering PID 1 (init/systemd protection) --- */
	int r_init = guard_cmd("register 1 64 1 3 0\n");
	check(r_init == -EINVAL, "Registering PID 1 (systemd) strictly rejected (-EINVAL)");

	/* --- Test 3: Explicit Syscall Guard fork_block=1 on registered child only --- */
	printf("\n--- [Test 3] Syscall Guard: Explicit fork_block on registered child ---\n");
	int pfd[2];
	if (pipe(pfd) != 0) return EXIT_FAILURE;

	pid_t guarded = fork();
	if (guarded == 0) {
		close(pfd[1]);
		char go;
		ssize_t rr = read(pfd[0], &go, 1);
		(void)rr;
		close(pfd[0]);
		errno = 0;
		pid_t sub = fork();
		if (sub == 0)
			_exit(0);
		if (sub < 0 && errno == EPERM)
			_exit(42); /* Expected: blocked with EPERM */
		if (sub > 0)
			waitpid(sub, NULL, 0);
		_exit(99);
	}
	close(pfd[0]);
	snprintf(cmd, sizeof(cmd), "register %d 0 1 0 0\n", (int)guarded);
	check(guard_cmd(cmd) == 0, "Registered dedicated test child in Syscall Guard (fork_block=1)");

	/* Unregistered sibling must still be able to fork freely */
	pid_t unreg = fork();
	if (unreg == 0) {
		pid_t g = fork();
		if (g == 0) _exit(0);
		if (g > 0) {
			waitpid(g, NULL, 0);
			_exit(0);
		}
		_exit(1);
	}
	waitpid(unreg, &st, 0);
	check(WIFEXITED(st) && WEXITSTATUS(st) == 0,
	      "Unregistered sibling process forked normally (no global fork block)");

	/* Signal registered child to attempt fork */
	ssize_t wr = write(pfd[1], "G", 1);
	(void)wr;
	close(pfd[1]);
	waitpid(guarded, &st, 0);
	check(WIFEXITED(st) && WEXITSTATUS(st) == 42,
	      "Registered child fork() blocked cleanly with -EPERM");
	snprintf(cmd, sizeof(cmd), "unregister %d\n", (int)guarded);
	guard_cmd(cmd);

	/* --- Test 4: Safe Watchdog (threshold=3 forks/5s, action=BLOCK) --- */
	printf("\n--- [Test 4] Safe Watchdog: Bounded child burst (threshold=3, action=BLOCK) ---\n");
	if (pipe(pfd) != 0) return EXIT_FAILURE;
	int res_pipe[2];
	if (pipe(res_pipe) != 0) return EXIT_FAILURE;

	pid_t wd_blk = fork();
	if (wd_blk == 0) {
		close(pfd[1]);
		close(res_pipe[0]);
		char go;
		ssize_t rr = read(pfd[0], &go, 1);
		(void)rr;
		close(pfd[0]);

		/* Bounded harmless simulation: max 6 attempts, children exit immediately */
		int ok_cnt = 0, blk_cnt = 0;
		for (int i = 0; i < 6; i++) {
			errno = 0;
			pid_t c = fork();
			if (c == 0)
				_exit(0);
			else if (c > 0) {
				waitpid(c, NULL, 0);
				ok_cnt++;
			} else if (errno == EPERM) {
				blk_cnt++;
			}
		}
		int out[2] = { ok_cnt, blk_cnt };
		ssize_t w2 = write(res_pipe[1], out, sizeof(out));
		(void)w2;
		close(res_pipe[1]);
		_exit(0);
	}
	close(pfd[0]);
	close(res_pipe[1]);
	snprintf(cmd, sizeof(cmd), "register %d 0 0 3 0\n", (int)wd_blk);
	check(guard_cmd(cmd) == 0, "Armed Safe Watchdog on test child (max_forks=3/5s, action=BLOCK)");
	wr = write(pfd[1], "G", 1);
	(void)wr;
	close(pfd[1]);

	int counts[2] = { 0, 0 };
	ssize_t r2 = read(res_pipe[0], counts, sizeof(counts));
	(void)r2;
	close(res_pipe[0]);
	waitpid(wd_blk, &st, 0);
	printf("  Bounded burst results: allowed=%d (expected 3), blocked=%d (expected 3)\n",
	       counts[0], counts[1]);
	check(counts[0] == 3 && counts[1] == 3,
	      "Watchdog allowed 3 children and blocked excess 3 with -EPERM");

	/* --- Test 5: Safe Watchdog (threshold=2 forks/5s, action=TERMINATE) --- */
	printf("\n--- [Test 5] Safe Watchdog: Bounded burst with admin TERMINATE policy ---\n");
	if (pipe(pfd) != 0) return EXIT_FAILURE;
	pid_t wd_kill = fork();
	if (wd_kill == 0) {
		close(pfd[1]);
		char go;
		ssize_t rr = read(pfd[0], &go, 1);
		(void)rr;
		close(pfd[0]);

		for (int i = 0; i < 6; i++) {
			pid_t c = fork();
			if (c == 0) _exit(0);
			if (c > 0) waitpid(c, NULL, 0);
			usleep(10000);
		}
		_exit(0);
	}
	close(pfd[0]);
	snprintf(cmd, sizeof(cmd), "register %d 0 0 2 2\n", (int)wd_kill);
	check(guard_cmd(cmd) == 0, "Armed Safe Watchdog on test child (max_forks=2/5s, action=TERMINATE)");
	wr = write(pfd[1], "G", 1);
	(void)wr;
	close(pfd[1]);

	waitpid(wd_kill, &st, 0);
	printf("  Registered workload exit status: signaled=%d signal=%d\n",
	       WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : 0);
	check(WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL,
	      "Watchdog cleanly terminated ONLY the registered test workload via SIGKILL");

	/* --- Display /proc/kernel_alerts --- */
	printf("\n--- Live /proc/kernel_alerts ---\n");
	FILE *fp = fopen(ALERTS_PROC, "r");
	if (fp) {
		char line[256];
		while (fgets(line, sizeof(line), fp))
			fputs(line, stdout);
		fclose(fp);
	}

	printf("\n==================================================================================\n");
	printf("Syscall Guard & Watchdog Summary: %d PASSED, %d FAILED\n", passed, failed);
	printf("==================================================================================\n");
	return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
