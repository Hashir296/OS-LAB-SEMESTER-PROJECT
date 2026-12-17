/*
 * tests/memtest.c
 *
 * Area 3 Test Suite: HashirOS (G=242729) Memory Management Verification
 *
 * Demonstrates (as a normal non-root user via 0666 /proc/memstat_g242729):
 *   1. Writing current PID to /proc/memstat_g242729
 *   2. Controlled memory allocation steps (0, 32, 64, 96, 112 MB)
 *   3. Touching pages via memset() to trigger demand paging & RSS growth
 *   4. Reading VSZ, RSS, VMA count, minor/major page faults at each step
 *   5. Crossing the 96 MB group memory threshold to trigger KERN_WARNING in dmesg
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../config/group_config.h"

#define STEP_MB 32
#define NUM_STEPS 4  /* 32, 64, 96, 128 MB -> crosses 96 MB group threshold */

static int write_pid_to_proc(pid_t pid)
{
	char buf[32];
	int fd = open(HASHIROS_MEM_PROC_PATH, O_WRONLY);
	if (fd < 0) {
		fprintf(stderr, "[ERROR] Failed to open %s for writing: %s\n",
			HASHIROS_MEM_PROC_PATH, strerror(errno));
		return -1;
	}
	int len = snprintf(buf, sizeof(buf), "%d\n", (int)pid);
	ssize_t written = write(fd, buf, (size_t)len);
	int saved_errno = errno;
	close(fd);
	if (written != len) {
		fprintf(stderr, "[ERROR] Failed to write PID to %s: %s\n",
			HASHIROS_MEM_PROC_PATH, strerror(saved_errno));
		return -1;
	}
	return 0;
}

static int read_and_display_proc(const char *label, int full_dump)
{
	FILE *fp = fopen(HASHIROS_MEM_PROC_PATH, "r");
	if (!fp) {
		fprintf(stderr, "[ERROR] Failed to open %s for reading: %s\n",
			HASHIROS_MEM_PROC_PATH, strerror(errno));
		return -1;
	}

	printf("\n--- [%s] Reading %s ---\n", label, HASHIROS_MEM_PROC_PATH);
	char line[256];
	while (fgets(line, sizeof(line), fp)) {
		if (full_dump) {
			fputs(line, stdout);
		} else {
			if (strstr(line, "Total RAM") ||
			    strstr(line, "Free RAM") ||
			    strstr(line, "Group Memory Threshold") ||
			    strstr(line, "VSZ") ||
			    strstr(line, "RSS") ||
			    strstr(line, "VMA Count") ||
			    strstr(line, "Minor Page Faults") ||
			    strstr(line, "Major Page Faults") ||
			    strstr(line, "Threshold Status")) {
				fputs(line, stdout);
			}
		}
	}
	fclose(fp);
	return 0;
}

int main(void)
{
	pid_t my_pid = getpid();
	void *blocks[NUM_STEPS] = { NULL };
	size_t step_bytes = (size_t)STEP_MB * 1024UL * 1024UL;

	printf("========================================================================\n");
	printf("HashirOS Memory Management Test Suite | Project: %s | G=%u\n",
	       HASHIROS_PROJECT_ID, HASHIROS_GROUP_NUM);
	printf("  Process PID       : %d\n", (int)my_pid);
	printf("  Effective UID     : %u (%s)\n", (unsigned int)geteuid(),
	       geteuid() == 0 ? "root" : "non-root user");
	printf("  Proc Interface    : %s (mode 0666)\n", HASHIROS_MEM_PROC_PATH);
	printf("  Group Threshold   : %u MB\n", HASHIROS_MEM_THRESH_MB);
	printf("========================================================================\n");

	if (write_pid_to_proc(my_pid) != 0)
		return EXIT_FAILURE;

	printf("[PASS] Wrote PID %d to %s successfully (UID=%u)\n",
	       (int)my_pid, HASHIROS_MEM_PROC_PATH, (unsigned int)geteuid());

	/* Baseline measurement before heap allocations */
	if (read_and_display_proc("Step 0: Baseline (0 MB allocated)", 0) != 0)
		return EXIT_FAILURE;

	/* Progressive allocation & memset() page touching */
	for (int i = 0; i < NUM_STEPS; i++) {
		int total_mb = (i + 1) * STEP_MB;
		char label[128];

		blocks[i] = malloc(step_bytes);
		if (!blocks[i]) {
			fprintf(stderr, "[ERROR] malloc(%d MB) failed\n", STEP_MB);
			break;
		}
		/* Touch every allocated page so demand paging brings pages into RSS */
		memset(blocks[i], 0x5A + i, step_bytes);

		snprintf(label, sizeof(label), "Step %d: Allocated & Touched %d MB total",
			 i + 1, total_mb);
		/* Print full proc report (including VMA preview) on final threshold-crossing step */
		read_and_display_proc(label, (i == NUM_STEPS - 1) ? 1 : 0);
	}

	/* Clean up all allocated memory */
	for (int i = 0; i < NUM_STEPS; i++) {
		free(blocks[i]);
		blocks[i] = NULL;
	}

	printf("\n[PASS] Freed all test allocations cleanly.\n");
	printf("[INFO] Check 'dmesg | grep memstat' to verify the KERN_WARNING for exceeding %u MB.\n",
	       HASHIROS_MEM_THRESH_MB);
	return EXIT_SUCCESS;
}
