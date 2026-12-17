// SPDX-License-Identifier: GPL-2.0
/*
 * kernel/hashir_syscalls.c
 *
 * HashirOS (G=242729) Custom System Calls, Live Module Status Registry,
 * and Nanosecond Syscall Execution Timer (/proc/hashiros_syscall_stats).
 *
 * Implements:
 *   1. Live atomic module status registry (exported to custom modules)
 *   2. High-resolution ktime_get_ns() syscall execution timer (zero hot-path printk)
 *   3. sys_get_proc_info        (NR 454) - Calling process metrics
 *   4. sys_get_group_info       (NR 455) - Group identity, config, HZ, uptime, live modules
 *   5. sys_get_target_proc_info (NR 456) - Target PID metrics & memory stats
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 * University: Air University Islamabad
 */

#include <linux/atomic.h>
#include <linux/errno.h>
#include <linux/export.h>
#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/mm.h>
#include <linux/mmap_lock.h>
#include <linux/pid.h>
#include <linux/proc_fs.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/cputime.h>
#include <linux/sched/mm.h>
#include <linux/sched/rt.h>
#include <linux/sched/signal.h>
#include <linux/sched/task.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/syscalls.h>
#include <linux/timekeeping.h>
#include <linux/uaccess.h>
#include <linux/hashiros_status.h>

/* Concurrency-safe bitmask tracking actually initialized custom modules */
static atomic_t hashiros_mod_status_mask = ATOMIC_INIT(0);

int hashiros_register_module(unsigned int flag)
{
	if (!flag || (flag & ~HASHIROS_MOD_VALID_MASK))
		return -EINVAL;

	atomic_or(flag, &hashiros_mod_status_mask);
	pr_info("HashirOS: registered custom module flag 0x%x (active mask=0x%x)\n",
		flag, (unsigned int)atomic_read(&hashiros_mod_status_mask));
	return 0;
}
EXPORT_SYMBOL_GPL(hashiros_register_module);

int hashiros_unregister_module(unsigned int flag)
{
	if (!flag || (flag & ~HASHIROS_MOD_VALID_MASK))
		return -EINVAL;

	atomic_andnot(flag, &hashiros_mod_status_mask);
	pr_info("HashirOS: unregistered custom module flag 0x%x (active mask=0x%x)\n",
		flag, (unsigned int)atomic_read(&hashiros_mod_status_mask));
	return 0;
}
EXPORT_SYMBOL_GPL(hashiros_unregister_module);

unsigned int hashiros_get_module_status_mask(void)
{
	return (unsigned int)atomic_read(&hashiros_mod_status_mask);
}
EXPORT_SYMBOL_GPL(hashiros_get_module_status_mask);

/* -------------------------------------------------------------------------
 * Nanosecond Syscall Execution Timer (zero printk in hot path)
 * Exposed read-only via /proc/hashiros_syscall_stats
 * ------------------------------------------------------------------------- */
enum hashiros_sc_idx {
	SC_GET_PROC_INFO = 0,
	SC_GET_GROUP_INFO = 1,
	SC_GET_TARGET_PROC_INFO = 2,
	SC_NUM_CUSTOM = 3
};

struct hashiros_sc_stat {
	const char *name;
	unsigned int nr;
	u64 call_count;
	u64 last_ns;
	u64 min_ns;
	u64 max_ns;
	u64 total_ns;
};

static DEFINE_SPINLOCK(sc_stats_lock);
static struct hashiros_sc_stat sc_stats[SC_NUM_CUSTOM] = {
	[SC_GET_PROC_INFO]        = { "sys_get_proc_info",        454, 0, 0, U64_MAX, 0, 0 },
	[SC_GET_GROUP_INFO]       = { "sys_get_group_info",       455, 0, 0, U64_MAX, 0, 0 },
	[SC_GET_TARGET_PROC_INFO] = { "sys_get_target_proc_info", 456, 0, 0, U64_MAX, 0, 0 },
};

static inline void hashiros_record_sc_time(enum hashiros_sc_idx idx, u64 elapsed_ns)
{
	unsigned long flags;
	struct hashiros_sc_stat *st = &sc_stats[idx];

	spin_lock_irqsave(&sc_stats_lock, flags);
	st->call_count++;
	st->last_ns = elapsed_ns;
	if (elapsed_ns < st->min_ns)
		st->min_ns = elapsed_ns;
	if (elapsed_ns > st->max_ns)
		st->max_ns = elapsed_ns;
	st->total_ns += elapsed_ns;
	spin_unlock_irqrestore(&sc_stats_lock, flags);
}

static int sc_stats_show(struct seq_file *m, void *v)
{
	struct hashiros_sc_stat snap[SC_NUM_CUSTOM];
	unsigned long flags;
	int i;

	spin_lock_irqsave(&sc_stats_lock, flags);
	memcpy(snap, sc_stats, sizeof(snap));
	spin_unlock_irqrestore(&sc_stats_lock, flags);

	seq_puts(m, "========================================================================================\n");
	seq_printf(m, "HashirOS Nanosecond Syscall Timer | Clock: ktime_get_ns() | G=%u\n",
		   HASHIROS_GROUP_NUM);
	seq_puts(m, "========================================================================================\n");
	seq_printf(m, "%-4s %-26s %-10s %-10s %-10s %-10s %-10s\n",
		   "NR", "SYSCALL", "CALLS", "LAST_NS", "MIN_NS", "AVG_NS", "MAX_NS");
	seq_puts(m, "----------------------------------------------------------------------------------------\n");

	for (i = 0; i < SC_NUM_CUSTOM; i++) {
		u64 min_v = snap[i].call_count ? snap[i].min_ns : 0;
		u64 avg_v = snap[i].call_count ? div64_u64(snap[i].total_ns, snap[i].call_count) : 0;

		seq_printf(m, "%-4u %-26s %-10llu %-10llu %-10llu %-10llu %-10llu\n",
			   snap[i].nr, snap[i].name,
			   (unsigned long long)snap[i].call_count,
			   (unsigned long long)snap[i].last_ns,
			   (unsigned long long)min_v,
			   (unsigned long long)avg_v,
			   (unsigned long long)snap[i].max_ns);
	}
	seq_puts(m, "========================================================================================\n");
	return 0;
}

static int sc_stats_open(struct inode *inode, struct file *file)
{
	return single_open(file, sc_stats_show, NULL);
}

static const struct proc_ops sc_stats_proc_ops = {
	.proc_open    = sc_stats_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int __init hashiros_syscall_stats_init(void)
{
	if (!proc_create("hashiros_syscall_stats", 0444, NULL, &sc_stats_proc_ops))
		pr_warn("HashirOS: failed to create /proc/hashiros_syscall_stats\n");
	return 0;
}
late_initcall(hashiros_syscall_stats_init);

/*
 * System Call 1: sys_get_proc_info
 * Returns runtime process information about the calling task.
 */
SYSCALL_DEFINE1(get_proc_info, struct hashiros_proc_info __user *, uinfo)
{
	struct hashiros_proc_info kinfo;
	struct task_struct *parent;
	u64 utime = 0, stime = 0;
	u64 t_start = ktime_get_ns();

	if (!uinfo)
		return -EINVAL;

	if (!access_ok(uinfo, sizeof(kinfo)))
		return -EFAULT;

	memset(&kinfo, 0, sizeof(kinfo));

	kinfo.pid = task_pid_vnr(current);
	kinfo.tgid = task_tgid_vnr(current);

	rcu_read_lock();
	parent = rcu_dereference(current->real_parent);
	kinfo.ppid = parent ? task_tgid_vnr(parent) : 0;
	rcu_read_unlock();

	kinfo.nice = task_nice(current);
	kinfo.state = (s64)READ_ONCE(current->__state);
	get_task_comm(kinfo.comm, current);

	task_cputime_adjusted(current, &utime, &stime);
	kinfo.utime_ns = utime;
	kinfo.stime_ns = stime;

	kinfo.nvcsw = current->nvcsw;
	kinfo.nivcsw = current->nivcsw;

	if (copy_to_user(uinfo, &kinfo, sizeof(kinfo)))
		return -EFAULT;

	hashiros_record_sc_time(SC_GET_PROC_INFO, ktime_get_ns() - t_start);
	return 0;
}

/*
 * System Call 2: sys_get_group_info
 * Returns HashirOS identity, group-specific configuration, live HZ,
 * live kernel boottime uptime, and live custom module status registry.
 */
SYSCALL_DEFINE1(get_group_info, struct hashiros_group_info __user *, uinfo)
{
	struct hashiros_group_info kinfo;
	struct timespec64 uptime;
	unsigned int mask;
	u64 t_start = ktime_get_ns();

	if (!uinfo)
		return -EINVAL;

	if (!access_ok(uinfo, sizeof(kinfo)))
		return -EFAULT;

	memset(&kinfo, 0, sizeof(kinfo));

	kinfo.group_number = HASHIROS_GROUP_NUM;
	kinfo.roll_number = HASHIROS_ROLL_NO;
	strscpy(kinfo.os_name, HASHIROS_OS_NAME, sizeof(kinfo.os_name));
	strscpy(kinfo.student_name, HASHIROS_STUDENT_NAME, sizeof(kinfo.student_name));

	kinfo.sched_rr_timeslice_ms = jiffies_to_msecs(RR_TIMESLICE);
	kinfo.mem_threshold_mb = HASHIROS_MEM_THRESH_MB;
	kinfo.dev_buffer_bytes = HASHIROS_DEV_BUF_SIZE;

	kinfo.kernel_hz = HZ;
	ktime_get_boottime_ts64(&uptime);
	kinfo.uptime_sec = (u64)uptime.tv_sec;

	mask = hashiros_get_module_status_mask();
	kinfo.sched_module_loaded = !!(mask & HASHIROS_MOD_SCHEDINFO);
	kinfo.mem_module_loaded = !!(mask & HASHIROS_MOD_MEMSTAT);
	kinfo.dev_module_loaded = !!(mask & HASHIROS_MOD_GROUP_DEV);
	kinfo.module_status_mask = mask;

	if (copy_to_user(uinfo, &kinfo, sizeof(kinfo)))
		return -EFAULT;

	hashiros_record_sc_time(SC_GET_GROUP_INFO, ktime_get_ns() - t_start);
	return 0;
}

/*
 * System Call 3: sys_get_target_proc_info
 * Returns process and memory statistics for a specified target PID.
 */
SYSCALL_DEFINE2(get_target_proc_info, pid_t, pid,
		struct hashiros_target_proc_info __user *, uinfo)
{
	struct hashiros_target_proc_info kinfo;
	struct pid *pid_struct;
	struct task_struct *task;
	struct task_struct *parent;
	struct mm_struct *mm;
	u64 utime = 0, stime = 0;
	u64 t_start = ktime_get_ns();

	if (pid <= 0 || !uinfo)
		return -EINVAL;

	if (!access_ok(uinfo, sizeof(kinfo)))
		return -EFAULT;

	memset(&kinfo, 0, sizeof(kinfo));

	rcu_read_lock();
	pid_struct = find_vpid(pid);
	task = pid_task(pid_struct, PIDTYPE_PID);
	if (task)
		get_task_struct(task);
	rcu_read_unlock();

	if (!task)
		return -ESRCH;

	if (READ_ONCE(task->exit_state) == EXIT_DEAD) {
		put_task_struct(task);
		return -ESRCH;
	}

	kinfo.pid = task_pid_vnr(task);
	kinfo.tgid = task_tgid_vnr(task);

	rcu_read_lock();
	parent = rcu_dereference(task->real_parent);
	kinfo.ppid = parent ? task_tgid_vnr(parent) : 0;
	rcu_read_unlock();

	kinfo.nice = task_nice(task);
	kinfo.state = (s64)(READ_ONCE(task->exit_state) ?
			    READ_ONCE(task->exit_state) :
			    READ_ONCE(task->__state));
	get_task_comm(kinfo.comm, task);

	mm = get_task_mm(task);
	if (mm) {
		mmap_read_lock(mm);
		kinfo.vsize_bytes = (u64)mm->total_vm << PAGE_SHIFT;
		kinfo.rss_pages = (u64)get_mm_rss(mm);
		mmap_read_unlock(mm);
		mmput(mm);
	}

	kinfo.min_flt = task->min_flt;
	kinfo.maj_flt = task->maj_flt;

	task_cputime_adjusted(task, &utime, &stime);
	kinfo.utime_ns = utime;
	kinfo.stime_ns = stime;

	put_task_struct(task);

	if (copy_to_user(uinfo, &kinfo, sizeof(kinfo)))
		return -EFAULT;

	hashiros_record_sc_time(SC_GET_TARGET_PROC_INFO, ktime_get_ns() - t_start);
	return 0;
}
