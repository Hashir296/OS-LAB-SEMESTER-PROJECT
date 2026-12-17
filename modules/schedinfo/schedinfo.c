// SPDX-License-Identifier: GPL-2.0
/*
 * modules/schedinfo/schedinfo.c
 *
 * Area 2: HashirOS (G=242729) Process Scheduler Information Module
 * Creates /proc/schedinfo_g242729 showing PID, process name, nice value,
 * scheduling policy (NORMAL, FIFO, RR, BATCH), voluntary and involuntary
 * context switches, plus optional runtime policy and nice filtering.
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/proc_fs.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/rt.h>
#include <linux/sched/signal.h>
#include <linux/seq_file.h>
#include <linux/string.h>
#include <linux/hashiros_status.h>

#define SCHEDINFO_PROC_NAME "schedinfo_g242729"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("M Hashir Hameed (Roll No: 242729)");
MODULE_DESCRIPTION("HashirOS (G=242729) Scheduler Information /proc Module");
MODULE_VERSION("1.0");

/* Optional runtime filter parameters (modifiable via /sys/module/schedinfo/parameters/) */
static char *filter_policy = "ALL";
module_param(filter_policy, charp, 0644);
MODULE_PARM_DESC(filter_policy, "Filter by scheduling policy: ALL, NORMAL, FIFO, RR, BATCH");

static int min_nice = -20;
module_param(min_nice, int, 0644);
MODULE_PARM_DESC(min_nice, "Minimum nice value filter (-20 to 19)");

static int max_nice = 19;
module_param(max_nice, int, 0644);
MODULE_PARM_DESC(max_nice, "Maximum nice value filter (-20 to 19)");

static struct proc_dir_entry *schedinfo_entry;

static const char *policy_to_str(unsigned int policy)
{
	switch (policy) {
	case SCHED_NORMAL:
		return "NORMAL";
	case SCHED_FIFO:
		return "FIFO";
	case SCHED_RR:
		return "RR";
	case SCHED_BATCH:
		return "BATCH";
	case SCHED_IDLE:
		return "IDLE";
	case SCHED_DEADLINE:
		return "DEADLINE";
	default:
		return "OTHER";
	}
}

static bool policy_matches_filter(const char *pol_str)
{
	if (!filter_policy || !filter_policy[0] || strcasecmp(filter_policy, "ALL") == 0)
		return true;
	return strcasecmp(filter_policy, pol_str) == 0;
}

static int schedinfo_show(struct seq_file *m, void *v)
{
	struct task_struct *task;
	unsigned long total_shown = 0;
	unsigned long cnt_normal = 0, cnt_fifo = 0, cnt_rr = 0, cnt_batch = 0, cnt_other = 0;
	u64 total_nvcsw = 0, total_nivcsw = 0;

	seq_puts(m, "======================================================================================\n");
	seq_printf(m, "HashirOS Scheduler Info | Group: G=%u | Student: %s (%u)\n",
		   HASHIROS_GROUP_NUM, HASHIROS_STUDENT_NAME, HASHIROS_ROLL_NO);
	seq_printf(m, "Configured SCHED_RR Time Slice: %u ms (%u jiffies @ HZ=%d)\n",
		   jiffies_to_msecs(RR_TIMESLICE), (unsigned int)RR_TIMESLICE, HZ);
	seq_printf(m, "Active Filters: policy=%s | nice=[%d .. %d]\n",
		   filter_policy ? filter_policy : "ALL", min_nice, max_nice);
	seq_puts(m, "======================================================================================\n");
	seq_printf(m, "%-8s %-18s %-6s %-10s %-14s %-14s %-6s\n",
		   "PID", "COMM", "NICE", "POLICY", "NVCSW", "NIVCSW", "PRIO");
	seq_puts(m, "--------------------------------------------------------------------------------------\n");

	rcu_read_lock();
	for_each_process(task) {
		int nice_val = task_nice(task);
		const char *pol_str = policy_to_str(task->policy);

		if (nice_val < min_nice || nice_val > max_nice)
			continue;
		if (!policy_matches_filter(pol_str))
			continue;

		seq_printf(m, "%-8d %-18s %-6d %-10s %-14lu %-14lu %-6d\n",
			   task_pid_vnr(task),
			   task->comm,
			   nice_val,
			   pol_str,
			   task->nvcsw,
			   task->nivcsw,
			   task->prio);

		total_shown++;
		total_nvcsw += task->nvcsw;
		total_nivcsw += task->nivcsw;

		switch (task->policy) {
		case SCHED_NORMAL:
			cnt_normal++;
			break;
		case SCHED_FIFO:
			cnt_fifo++;
			break;
		case SCHED_RR:
			cnt_rr++;
			break;
		case SCHED_BATCH:
			cnt_batch++;
			break;
		default:
			cnt_other++;
			break;
		}
	}
	rcu_read_unlock();

	seq_puts(m, "--------------------------------------------------------------------------------------\n");
	seq_printf(m, "Summary: Shown=%lu | NORMAL=%lu FIFO=%lu RR=%lu BATCH=%lu OTHER=%lu\n",
		   total_shown, cnt_normal, cnt_fifo, cnt_rr, cnt_batch, cnt_other);
	seq_printf(m, "Total Context Switches (shown): Voluntary=%llu | Involuntary=%llu\n",
		   total_nvcsw, total_nivcsw);
	seq_puts(m, "======================================================================================\n");
	return 0;
}

static int schedinfo_open(struct inode *inode, struct file *file)
{
	return single_open(file, schedinfo_show, NULL);
}

static const struct proc_ops schedinfo_proc_ops = {
	.proc_open    = schedinfo_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int __init schedinfo_init(void)
{
	schedinfo_entry = proc_create(SCHEDINFO_PROC_NAME, 0444, NULL, &schedinfo_proc_ops);
	if (!schedinfo_entry) {
		pr_err("HashirOS schedinfo: failed to create /proc/%s\n", SCHEDINFO_PROC_NAME);
		return -ENOMEM;
	}

	hashiros_register_module(HASHIROS_MOD_SCHEDINFO);
	pr_info("HashirOS schedinfo: loaded (/proc/%s, RR_TIMESLICE=%u ms)\n",
		SCHEDINFO_PROC_NAME, jiffies_to_msecs(RR_TIMESLICE));
	return 0;
}

static void __exit schedinfo_exit(void)
{
	hashiros_unregister_module(HASHIROS_MOD_SCHEDINFO);
	if (schedinfo_entry)
		proc_remove(schedinfo_entry);
	pr_info("HashirOS schedinfo: unloaded (/proc/%s removed)\n", SCHEDINFO_PROC_NAME);
}

module_init(schedinfo_init);
module_exit(schedinfo_exit);
