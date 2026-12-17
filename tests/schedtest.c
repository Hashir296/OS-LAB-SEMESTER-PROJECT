/*
 * tests/schedtest.c
 *
 * Area 2 Test Suite: HashirOS (G=242729) Process Scheduler Experiments
 *
 * Performs two SEPARATE experiments (as nice values and real-time priorities
 * belong to distinct Linux scheduling classes: CFS vs RT):
 *   Experiment A: SCHED_NORMAL (CFS) workers pinned to 1 CPU with different nice values
 *   Experiment B: SCHED_RR (Real-Time) workers pinned to 1 CPU with different RT priorities
 *
 * Measures CPU execution time, computes CPU share percentages, verifies
 * /proc/sys/kernel/sched_rr_timeslice_ms (100 ms for G=242729) and
 * /proc/schedinfo_g242729, and handles insufficient RT permissions gracefully.
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../config/group_config.h"

#define NUM_WORKERS 3
#define EXP_DURATION_SEC 3

struct worker_result {
	pid_t pid;
	int param_val;     /* nice value for CFS, RT prio for SCHED_RR */
	int policy;
	double cpu_sec;
	unsigned long long iterations;
	long nvcsw;
	long nivcsw;
	int perm_error;
};

static double now_monotonic(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void pin_to_cpu0(void)
{
	cpu_set_t set;
	CPU_ZERO(&set);
	CPU_SET(0, &set);
	sched_setaffinity(0, sizeof(set), &set);
}

static void run_worker_cpu_loop(double end_t, unsigned long long *iters_out)
{
	unsigned long long count = 0;
	volatile double x = 1.0001;

	while (now_monotonic() < end_t) {
		for (int i = 0; i < 10000; i++) {
			x = x * 1.000001 + 0.000001;
			if (x > 1e6)
				x = 1.0001;
		}
		count++;
	}
	*iters_out = count;
}

static void print_rr_timeslice_sysctl(void)
{
	FILE *fp = fopen("/proc/sys/kernel/sched_rr_timeslice_ms", "r");
	if (!fp) {
		printf("  /proc/sys/kernel/sched_rr_timeslice_ms: unreadable (%s)\n", strerror(errno));
		return;
	}
	int val = -1;
	if (fscanf(fp, "%d", &val) == 1) {
		printf("  Kernel /proc/sys/kernel/sched_rr_timeslice_ms = %d ms (Expected for G=%u: %u ms)\n",
		       val, HASHIROS_GROUP_NUM, HASHIROS_SCHED_RR_MS);
	}
	fclose(fp);
}

static void run_experiment(const char *title, int use_rt, const int params[NUM_WORKERS])
{
	int pipes[NUM_WORKERS][2];
	pid_t pids[NUM_WORKERS];
	struct worker_result results[NUM_WORKERS];
	double total_cpu = 0.0;
	int any_perm_err = 0;

	printf("\n========================================================================\n");
	printf("%s\n", title);
	printf("  All %d CPU-bound workers pinned to CPU 0 for %d seconds to contend fairly\n",
	       NUM_WORKERS, EXP_DURATION_SEC);
	printf("========================================================================\n");

	for (int i = 0; i < NUM_WORKERS; i++) {
		if (pipe(pipes[i]) != 0) {
			perror("pipe");
			exit(EXIT_FAILURE);
		}
	}

	double shared_start = now_monotonic() + 0.25;
	double shared_end = shared_start + (double)EXP_DURATION_SEC;

	for (int i = 0; i < NUM_WORKERS; i++) {
		pid_t pid = fork();
		if (pid < 0) {
			perror("fork");
			exit(EXIT_FAILURE);
		}
		if (pid == 0) {
			/* Child worker */
			for (int j = 0; j < NUM_WORKERS; j++) {
				close(pipes[j][0]);
				if (j != i)
					close(pipes[j][1]);
			}

			pin_to_cpu0();

			struct worker_result res;
			memset(&res, 0, sizeof(res));
			res.pid = getpid();
			res.param_val = params[i];

			if (use_rt) {
				struct sched_param sp;
				memset(&sp, 0, sizeof(sp));
				sp.sched_priority = params[i];
				if (sched_setscheduler(0, SCHED_RR, &sp) != 0) {
					res.perm_error = errno;
					res.policy = sched_getscheduler(0);
					ssize_t w = write(pipes[i][1], &res, sizeof(res));
					(void)w;
					close(pipes[i][1]);
					_exit(0);
				}
				res.policy = SCHED_RR;
			} else {
				if (setpriority(PRIO_PROCESS, 0, params[i]) != 0)
					res.perm_error = errno;
				res.policy = sched_getscheduler(0);
			}

			/* Wait until synchronized start time so all workers contend in same window */
			double wait_sec = shared_start - now_monotonic();
			if (wait_sec > 0.0)
				usleep((useconds_t)(wait_sec * 1e6));

			run_worker_cpu_loop(shared_end, &res.iterations);

			struct rusage ru;
			getrusage(RUSAGE_SELF, &ru);
			res.cpu_sec = (double)ru.ru_utime.tv_sec + (double)ru.ru_utime.tv_usec / 1e6 +
				      (double)ru.ru_stime.tv_sec + (double)ru.ru_stime.tv_usec / 1e6;
			res.nvcsw = ru.ru_nvcsw;
			res.nivcsw = ru.ru_nivcsw;

			ssize_t w = write(pipes[i][1], &res, sizeof(res));
			(void)w;
			close(pipes[i][1]);
			_exit(0);
		}
		pids[i] = pid;
		close(pipes[i][1]);
	}

	for (int i = 0; i < NUM_WORKERS; i++) {
		ssize_t r = read(pipes[i][0], &results[i], sizeof(results[i]));
		(void)r;
		close(pipes[i][0]);
		waitpid(pids[i], NULL, 0);
		if (results[i].perm_error == 0)
			total_cpu += results[i].cpu_sec;
		else
			any_perm_err = results[i].perm_error;
	}

	if (use_rt && any_perm_err == EPERM) {
		printf("  [INFO] SCHED_RR requires CAP_SYS_NICE (root privileges).\n");
		printf("  [INFO] Run 'sudo ./schedtest' to execute real-time SCHED_RR comparison.\n");
		return;
	}

	printf("%-8s %-10s %-10s %-12s %-10s %-12s %-10s %-10s\n",
	       "WORKER", "PID", use_rt ? "RT_PRIO" : "NICE", "CPU_TIME(s)",
	       "CPU_SHARE", "WORK_UNITS", "VOL_CSW", "INVOL_CSW");
	printf("------------------------------------------------------------------------------------\n");
	for (int i = 0; i < NUM_WORKERS; i++) {
		double share = (total_cpu > 0.0) ? (results[i].cpu_sec / total_cpu * 100.0) : 0.0;
		printf("W%-7d %-10d %-10d %-12.4f %8.2f%%  %-12llu %-10ld %-10ld\n",
		       i + 1, (int)results[i].pid, results[i].param_val,
		       results[i].cpu_sec, share, results[i].iterations,
		       results[i].nvcsw, results[i].nivcsw);
	}
	printf("------------------------------------------------------------------------------------\n");
	printf("Total Measured CPU Time: %.4f s\n", total_cpu);
}

static void preview_schedinfo_proc(void)
{
	FILE *fp = fopen(HASHIROS_SCHED_PROC_PATH, "r");
	printf("\n--- Previewing %s (first 18 lines) ---\n", HASHIROS_SCHED_PROC_PATH);
	if (!fp) {
		printf("  [NOTE] %s not available (%s). Load schedinfo.ko first.\n",
		       HASHIROS_SCHED_PROC_PATH, strerror(errno));
		return;
	}
	char line[256];
	int n = 0;
	while (fgets(line, sizeof(line), fp) && n < 18) {
		fputs(line, stdout);
		n++;
	}
	fclose(fp);
}

int main(void)
{
	printf("========================================================================\n");
	printf("HashirOS Process Scheduler Test Suite | Project: %s | G=%u\n",
	       HASHIROS_PROJECT_ID, HASHIROS_GROUP_NUM);
	printf("========================================================================\n");
	print_rr_timeslice_sysctl();

	/*
	 * Experiment A: CFS (SCHED_NORMAL) with distinct nice values.
	 * Uses 0, 5, 15 so even non-root users can increase niceness cleanly.
	 */
	const int cfs_nice[NUM_WORKERS] = { 0, 5, 15 };
	run_experiment("Experiment A: SCHED_NORMAL (CFS) with Distinct Nice Values (0, 5, 15)",
		       0, cfs_nice);

	/*
	 * Experiment B1: SCHED_RR with EQUAL RT priority (20, 20, 20)
	 * Demonstrates equal round-robin sharing using 100 ms RR_TIMESLICE.
	 */
	const int rr_equal[NUM_WORKERS] = { 20, 20, 20 };
	run_experiment("Experiment B1: SCHED_RR with Equal RT Priorities (20, 20, 20) [100ms RR slice]",
		       1, rr_equal);

	/*
	 * Experiment B2: SCHED_RR with DIFFERENT RT priorities (10, 30, 50)
	 * Demonstrates strict priority preemption in RT scheduling class.
	 */
	const int rr_diff[NUM_WORKERS] = { 10, 30, 50 };
	run_experiment("Experiment B2: SCHED_RR with Distinct RT Priorities (10, 30, 50)",
		       1, rr_diff);

	preview_schedinfo_proc();
	return EXIT_SUCCESS;
}
