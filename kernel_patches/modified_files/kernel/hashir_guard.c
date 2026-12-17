// SPDX-License-Identifier: GPL-2.0
/*
 * kernel/hashir_guard.c
 *
 * HashirOS (G=242729) Syscall Guard, Safe Watchdog, Runtime Memory-Breach
 * Protection, and Bounded Kernel Alert Ring Buffer (/proc/kernel_alerts).
 *
 * Safety Guarantees:
 *   - Restrictions ONLY apply to explicitly registered non-system PIDs (pid > 1, !PF_KTHREAD).
 *   - Admin control requires CAP_SYS_ADMIN (non-root modifications return -EPERM).
 *   - Bounded static tables (32 guarded processes, 128 alert ring entries) — zero unbounded alloc.
 *   - Fast-path fork hook checks a single atomic counter (zero overhead when idle).
 *   - Automatic cleanup of exited registered PIDs.
 *
 * Interfaces:
 *   /proc/kernel_alerts   (0444) - Bounded security/watchdog/memory alert log
 *   /proc/hashiros_guard  (0644) - Guard & Watchdog status + root-only control commands
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#include <linux/atomic.h>
#include <linux/capability.h>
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
#include <linux/sched/mm.h>
#include <linux/sched/signal.h>
#include <linux/sched/task.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/timekeeping.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>
#include <linux/hashiros_status.h>

#define HASHIROS_MAX_ALERTS        128
#define HASHIROS_MAX_GUARDED       32
#define HASHIROS_WATCHDOG_WIN_NS   (5ULL * NSEC_PER_SEC)
#define HASHIROS_MEM_POLL_MS       200

/* -------------------------------------------------------------------------
 * 1. Bounded Kernel Alert Ring Buffer (/proc/kernel_alerts)
 * ------------------------------------------------------------------------- */
struct hashiros_alert_entry {
	u64 seq;
	u64 ts_sec;
	u32 ts_msec;
	pid_t pid;
	char category[20];
	char observed[32];
	char threshold[32];
	char action[24];
};

static DEFINE_SPINLOCK(alerts_lock);
static struct hashiros_alert_entry alert_ring[HASHIROS_MAX_ALERTS];
static u64 alert_total_count;

void hashiros_log_alert(pid_t pid, const char *category,
			const char *observed, const char *threshold,
			const char *action)
{
	struct timespec64 ts;
	unsigned long flags;
	struct hashiros_alert_entry *e;

	ktime_get_boottime_ts64(&ts);

	spin_lock_irqsave(&alerts_lock, flags);
	e = &alert_ring[alert_total_count % HASHIROS_MAX_ALERTS];
	alert_total_count++;
	e->seq = alert_total_count;
	e->ts_sec = (u64)ts.tv_sec;
	e->ts_msec = (u32)(ts.tv_nsec / 1000000L);
	e->pid = pid;
	strscpy(e->category,  category  ? category  : "UNKNOWN", sizeof(e->category));
	strscpy(e->observed,  observed  ? observed  : "-",       sizeof(e->observed));
	strscpy(e->threshold, threshold ? threshold : "-",       sizeof(e->threshold));
	strscpy(e->action,    action    ? action    : "LOGGED",  sizeof(e->action));
	spin_unlock_irqrestore(&alerts_lock, flags);
}
EXPORT_SYMBOL_GPL(hashiros_log_alert);

static int kernel_alerts_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	u64 total, count, start_idx, i;
	struct hashiros_alert_entry snap;

	spin_lock_irqsave(&alerts_lock, flags);
	total = alert_total_count;
	spin_unlock_irqrestore(&alerts_lock, flags);

	seq_puts(m, "====================================================================================================\n");
	seq_printf(m, "HashirOS Kernel Security & Resource Alerts (/proc/kernel_alerts) | G=%u | Total=%llu (Cap=%d)\n",
		   HASHIROS_GROUP_NUM, (unsigned long long)total, HASHIROS_MAX_ALERTS);
	seq_puts(m, "====================================================================================================\n");
	seq_printf(m, "%-12s %-8s %-16s %-20s %-18s %-18s\n",
		   "TIMESTAMP", "PID", "CATEGORY", "OBSERVED", "THRESHOLD", "ACTION");
	seq_puts(m, "----------------------------------------------------------------------------------------------------\n");

	count = (total > HASHIROS_MAX_ALERTS) ? HASHIROS_MAX_ALERTS : total;
	start_idx = total - count;

	for (i = 0; i < count; i++) {
		spin_lock_irqsave(&alerts_lock, flags);
		snap = alert_ring[(start_idx + i) % HASHIROS_MAX_ALERTS];
		spin_unlock_irqrestore(&alerts_lock, flags);

		seq_printf(m, "%6llu.%03u   %-8d %-16s %-20s %-18s %-18s\n",
			   (unsigned long long)snap.ts_sec, snap.ts_msec,
			   snap.pid, snap.category, snap.observed,
			   snap.threshold, snap.action);
	}
	if (count == 0)
		seq_puts(m, "  (No alerts recorded yet)\n");
	seq_puts(m, "====================================================================================================\n");
	return 0;
}

static int kernel_alerts_open(struct inode *inode, struct file *file)
{
	return single_open(file, kernel_alerts_show, NULL);
}

static const struct proc_ops kernel_alerts_proc_ops = {
	.proc_open    = kernel_alerts_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

/* -------------------------------------------------------------------------
 * 2. Syscall Guard, Watchdog & Memory-Breach Enforcement (/proc/hashiros_guard)
 * ------------------------------------------------------------------------- */
struct hashiros_guard_entry {
	bool in_use;
	pid_t pid;
	char comm[TASK_COMM_LEN];
	u32 mem_limit_mb;        /* 0 = no per-process limit */
	u8 fork_block;           /* 1 = block fork/clone for this registered PID */
	u8 breach_action;        /* 0=ALERT_ONLY, 1=PAUSE, 2=TERMINATE */
	u32 max_forks_window;    /* 0 = watchdog disabled; >0 = max child creations per 5s */
	u32 fork_count_window;
	u64 window_start_ns;
	u64 blocked_forks;
	u64 last_rss_kb;
	bool mem_breach_notified;
};

static DEFINE_SPINLOCK(guard_lock);
static struct hashiros_guard_entry guard_table[HASHIROS_MAX_GUARDED];
static atomic_t hashiros_guard_active_count = ATOMIC_INIT(0);

static void guard_mem_monitor_fn(struct work_struct *work);
static DECLARE_DELAYED_WORK(guard_mem_work, guard_mem_monitor_fn);

static const char *action_to_str(u8 act)
{
	switch (act) {
	case HASHIROS_ACT_ALERT_ONLY:
		return "ALERT_ONLY";
	case HASHIROS_ACT_PAUSE:
		return "PAUSE";
	case HASHIROS_ACT_TERMINATE:
		return "TERMINATE";
	default:
		return "ALERT_ONLY";
	}
}

static struct hashiros_guard_entry *find_entry_locked(pid_t pid)
{
	int i;

	for (i = 0; i < HASHIROS_MAX_GUARDED; i++) {
		if (guard_table[i].in_use && guard_table[i].pid == pid)
			return &guard_table[i];
	}
	return NULL;
}

static int validate_target_user_pid(pid_t pid, char comm_out[TASK_COMM_LEN])
{
	struct pid *pid_struct;
	struct task_struct *task;
	int ret = 0;

	/* Never allow PID 0, PID 1 (init/systemd), or kernel threads */
	if (pid <= 1)
		return -EINVAL;

	rcu_read_lock();
	pid_struct = find_vpid(pid);
	task = pid_task(pid_struct, PIDTYPE_PID);
	if (!task) {
		ret = -ESRCH;
	} else if (task->flags & PF_KTHREAD) {
		ret = -EPERM;
	} else if (READ_ONCE(task->exit_state) == EXIT_DEAD) {
		ret = -ESRCH;
	} else if (comm_out) {
		char tmp[TASK_COMM_LEN];

		get_task_comm(tmp, task);
		memcpy(comm_out, tmp, TASK_COMM_LEN);
	}
	rcu_read_unlock();
	return ret;
}

/*
 * Surgical hook invoked from kernel/fork.c (kernel_clone).
 * Fast-path atomic check ensures ~0 overhead when no test process is registered.
 */
int hashiros_guard_check_fork(void)
{
	unsigned long flags;
	struct hashiros_guard_entry *e;
	pid_t cur_tgid;
	u64 now_ns;
	bool block = false;
	bool watchdog_tripped = false;
	bool do_terminate = false;
	u32 obs_forks = 0, max_forks = 0;

	if (likely(atomic_read(&hashiros_guard_active_count) == 0))
		return 0;

	/* Never interfere with kernel threads */
	if (current->flags & PF_KTHREAD)
		return 0;

	cur_tgid = task_tgid_vnr(current);
	now_ns = ktime_get_ns();

	spin_lock_irqsave(&guard_lock, flags);
	e = find_entry_locked(cur_tgid);
	if (e) {
		if (e->fork_block) {
			e->blocked_forks++;
			block = true;
		} else if (e->max_forks_window > 0) {
			if (now_ns - e->window_start_ns > HASHIROS_WATCHDOG_WIN_NS) {
				e->window_start_ns = now_ns;
				e->fork_count_window = 0;
			}
			e->fork_count_window++;
			if (e->fork_count_window > e->max_forks_window) {
				e->fork_block = 1;
				e->blocked_forks++;
				obs_forks = e->fork_count_window;
				max_forks = e->max_forks_window;
				watchdog_tripped = true;
				block = true;
				if (e->breach_action == HASHIROS_ACT_TERMINATE)
					do_terminate = true;
			}
		}
	}
	spin_unlock_irqrestore(&guard_lock, flags);

	if (watchdog_tripped) {
		char obs[32], thr[32];

		snprintf(obs, sizeof(obs), "%u forks/5s", obs_forks);
		snprintf(thr, sizeof(thr), "%u forks/5s", max_forks);
		printk(KERN_WARNING
		       "HashirOS watchdog [G=%u]: PID %d (%s) exceeded child creation rate (%s > %s) -> %s\n",
		       HASHIROS_GROUP_NUM, cur_tgid, current->comm, obs, thr,
		       do_terminate ? "BLOCK+TERMINATE" : "BLOCKED");
		hashiros_log_alert(cur_tgid, "WATCHDOG_RATE", obs, thr,
				   do_terminate ? "TERMINATED" : "BLOCKED");
		if (do_terminate)
			send_sig(SIGKILL, current, 0);
		return -EPERM;
	}

	if (block) {
		hashiros_log_alert(cur_tgid, "FORK_BLOCK", "fork() attempted",
				   "fork_block=1", "BLOCKED (-EPERM)");
		return -EPERM;
	}

	return 0;
}
EXPORT_SYMBOL_GPL(hashiros_guard_check_fork);

int hashiros_guard_get_mem_policy(pid_t pid, u32 *limit_mb_out, u8 *action_out)
{
	unsigned long flags;
	struct hashiros_guard_entry *e;
	int found = 0;

	spin_lock_irqsave(&guard_lock, flags);
	e = find_entry_locked(pid);
	if (e && e->mem_limit_mb > 0) {
		if (limit_mb_out)
			*limit_mb_out = e->mem_limit_mb;
		if (action_out)
			*action_out = e->breach_action;
		found = 1;
	}
	spin_unlock_irqrestore(&guard_lock, flags);
	return found;
}
EXPORT_SYMBOL_GPL(hashiros_guard_get_mem_policy);

/*
 * Lightweight periodic workqueue enforcing per-process memory limits
 * ONLY for explicitly registered test processes. Automatically stops
 * rescheduling when no processes are registered.
 */
static void guard_mem_monitor_fn(struct work_struct *work)
{
	int i;

	for (i = 0; i < HASHIROS_MAX_GUARDED; i++) {
		unsigned long flags;
		pid_t pid = 0;
		u32 limit_mb = 0;
		u8 action = 0;
		bool already_notified = false;
		struct pid *pid_struct;
		struct task_struct *task = NULL;
		struct mm_struct *mm = NULL;
		unsigned long rss_kb = 0, rss_mb = 0;
		bool dead = false;

		spin_lock_irqsave(&guard_lock, flags);
		if (guard_table[i].in_use) {
			pid = guard_table[i].pid;
			limit_mb = guard_table[i].mem_limit_mb;
			action = guard_table[i].breach_action;
			already_notified = guard_table[i].mem_breach_notified;
		}
		spin_unlock_irqrestore(&guard_lock, flags);

		if (pid <= 1)
			continue;

		rcu_read_lock();
		pid_struct = find_vpid(pid);
		task = pid_task(pid_struct, PIDTYPE_PID);
		if (task)
			get_task_struct(task);
		rcu_read_unlock();

		if (!task || READ_ONCE(task->exit_state) == EXIT_DEAD ||
		    READ_ONCE(task->exit_state) == EXIT_ZOMBIE) {
			dead = true;
		} else {
			mm = get_task_mm(task);
			if (mm) {
				mmap_read_lock(mm);
				rss_kb = get_mm_rss(mm) << (PAGE_SHIFT - 10);
				mmap_read_unlock(mm);
				mmput(mm);
				rss_mb = rss_kb >> 10;
			}
		}

		if (dead) {
			if (task)
				put_task_struct(task);
			spin_lock_irqsave(&guard_lock, flags);
			if (guard_table[i].in_use && guard_table[i].pid == pid) {
				guard_table[i].in_use = false;
				atomic_dec(&hashiros_guard_active_count);
			}
			spin_unlock_irqrestore(&guard_lock, flags);
			continue;
		}

		spin_lock_irqsave(&guard_lock, flags);
		if (guard_table[i].in_use && guard_table[i].pid == pid)
			guard_table[i].last_rss_kb = rss_kb;
		spin_unlock_irqrestore(&guard_lock, flags);

		if (limit_mb > 0 && rss_kb >= ((unsigned long)limit_mb << 10) && !already_notified) {
			char obs[32], thr[32];
			const char *act_taken = "ALERT_ONLY";

			snprintf(obs, sizeof(obs), "%lu MB (%lu KB)", rss_mb, rss_kb);
			snprintf(thr, sizeof(thr), "%u MB", limit_mb);

			if (action == HASHIROS_ACT_PAUSE) {
				send_sig(SIGSTOP, task, 0);
				act_taken = "PAUSED (SIGSTOP)";
			} else if (action == HASHIROS_ACT_TERMINATE) {
				send_sig(SIGKILL, task, 0);
				act_taken = "TERMINATED (SIGKILL)";
			}

			printk(KERN_WARNING
			       "HashirOS mem-guard [G=%u]: PID %d (%s) RSS=%lu MB exceeded runtime limit %u MB -> %s\n",
			       HASHIROS_GROUP_NUM, pid, task->comm, rss_mb, limit_mb, act_taken);
			hashiros_log_alert(pid, "MEM_BREACH", obs, thr, act_taken);

			spin_lock_irqsave(&guard_lock, flags);
			if (guard_table[i].in_use && guard_table[i].pid == pid)
				guard_table[i].mem_breach_notified = true;
			spin_unlock_irqrestore(&guard_lock, flags);
		}

		put_task_struct(task);
	}

	if (atomic_read(&hashiros_guard_active_count) > 0)
		schedule_delayed_work(&guard_mem_work, msecs_to_jiffies(HASHIROS_MEM_POLL_MS));
}

static int guard_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	int i, shown = 0;

	seq_puts(m, "====================================================================================================\n");
	seq_printf(m, "HashirOS Syscall Guard & Safe Watchdog (/proc/hashiros_guard) | G=%u | Active=%d\n",
		   HASHIROS_GROUP_NUM, atomic_read(&hashiros_guard_active_count));
	seq_puts(m, "Commands (root only): register <pid> <mem_mb> <fork_blk> <max_forks> <act 0|1|2>\n");
	seq_puts(m, "                      set_mem <pid> <mem_mb> <act> | set_fork <pid> <0|1> | unregister <pid>\n");
	seq_puts(m, "====================================================================================================\n");
	seq_printf(m, "%-8s %-16s %-10s %-10s %-10s %-12s %-10s %-12s\n",
		   "PID", "COMM", "MEM_LIM", "LAST_RSS", "FORK_BLK", "WD_MAX/5S", "BLK_CNT", "ACTION");
	seq_puts(m, "----------------------------------------------------------------------------------------------------\n");

	spin_lock_irqsave(&guard_lock, flags);
	for (i = 0; i < HASHIROS_MAX_GUARDED; i++) {
		struct hashiros_guard_entry *e = &guard_table[i];

		if (!e->in_use)
			continue;
		seq_printf(m, "%-8d %-16s %-6u MB  %-6lu MB  %-10s %-12u %-10llu %-12s\n",
			   e->pid, e->comm, e->mem_limit_mb,
			   (unsigned long)(e->last_rss_kb >> 10),
			   e->fork_block ? "YES" : "NO",
			   e->max_forks_window,
			   (unsigned long long)e->blocked_forks,
			   action_to_str(e->breach_action));
		shown++;
	}
	spin_unlock_irqrestore(&guard_lock, flags);

	if (shown == 0)
		seq_puts(m, "  (No test processes currently registered)\n");
	seq_puts(m, "====================================================================================================\n");
	return 0;
}

static ssize_t guard_write(struct file *file, const char __user *ubuf,
			   size_t count, loff_t *ppos)
{
	char kbuf[128];
	char cmd[24];
	char comm[TASK_COMM_LEN] = { 0 };
	int pid_i = 0, mem_i = 0, fblk_i = 0, wd_i = 0, act_i = 0;
	int n, ret, i;
	unsigned long flags;
	struct hashiros_guard_entry *e;

	/* Strict permission check: only privileged administrator may alter guard controls */
	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;

	if (count == 0 || count >= sizeof(kbuf))
		return -EINVAL;

	if (copy_from_user(kbuf, ubuf, count))
		return -EFAULT;
	kbuf[count] = '\0';

	if (sscanf(kbuf, "%23s", cmd) != 1)
		return -EINVAL;

	if (strcmp(cmd, "clear_alerts") == 0) {
		spin_lock_irqsave(&alerts_lock, flags);
		alert_total_count = 0;
		memset(alert_ring, 0, sizeof(alert_ring));
		spin_unlock_irqrestore(&alerts_lock, flags);
		return count;
	}

	if (strcmp(cmd, "register") == 0) {
		n = sscanf(kbuf, "%23s %d %d %d %d %d", cmd, &pid_i, &mem_i, &fblk_i, &wd_i, &act_i);
		if (n < 2 || mem_i < 0 || mem_i > 4096 || (fblk_i != 0 && fblk_i != 1) ||
		    wd_i < 0 || wd_i > 1000 || act_i < 0 || act_i > 2)
			return -EINVAL;

		ret = validate_target_user_pid((pid_t)pid_i, comm);
		if (ret < 0)
			return ret;

		spin_lock_irqsave(&guard_lock, flags);
		e = find_entry_locked((pid_t)pid_i);
		if (!e) {
			for (i = 0; i < HASHIROS_MAX_GUARDED; i++) {
				if (!guard_table[i].in_use) {
					e = &guard_table[i];
					break;
				}
			}
			if (!e) {
				spin_unlock_irqrestore(&guard_lock, flags);
				return -ENOSPC;
			}
			memset(e, 0, sizeof(*e));
			e->in_use = true;
			e->pid = (pid_t)pid_i;
			atomic_inc(&hashiros_guard_active_count);
		}
		strscpy(e->comm, comm, sizeof(e->comm));
		e->mem_limit_mb = (u32)mem_i;
		e->fork_block = (u8)fblk_i;
		e->max_forks_window = (u32)wd_i;
		e->breach_action = (u8)act_i;
		e->fork_count_window = 0;
		e->window_start_ns = ktime_get_ns();
		e->mem_breach_notified = false;
		spin_unlock_irqrestore(&guard_lock, flags);

		{
			char obs[32], thr[32];

			snprintf(obs, sizeof(obs), "fork_blk=%d wd=%d", fblk_i, wd_i);
			snprintf(thr, sizeof(thr), "mem=%d MB", mem_i);
			hashiros_log_alert((pid_t)pid_i, "GUARD_REG", obs, thr,
					   action_to_str((u8)act_i));
		}

		schedule_delayed_work(&guard_mem_work, msecs_to_jiffies(HASHIROS_MEM_POLL_MS));
		return count;
	}

	if (strcmp(cmd, "set_mem") == 0) {
		n = sscanf(kbuf, "%23s %d %d %d", cmd, &pid_i, &mem_i, &act_i);
		if (n < 3 || pid_i <= 1 || mem_i <= 0 || mem_i > 4096 || act_i < 0 || act_i > 2)
			return -EINVAL;

		spin_lock_irqsave(&guard_lock, flags);
		e = find_entry_locked((pid_t)pid_i);
		if (!e) {
			spin_unlock_irqrestore(&guard_lock, flags);
			return -ESRCH;
		}
		e->mem_limit_mb = (u32)mem_i;
		if (n >= 4)
			e->breach_action = (u8)act_i;
		e->mem_breach_notified = false;
		spin_unlock_irqrestore(&guard_lock, flags);

		{
			char thr[32];

			snprintf(thr, sizeof(thr), "%d MB", mem_i);
			hashiros_log_alert((pid_t)pid_i, "LIMIT_CHANGE", "runtime update",
					   thr, action_to_str((u8)act_i));
		}
		schedule_delayed_work(&guard_mem_work, msecs_to_jiffies(HASHIROS_MEM_POLL_MS));
		return count;
	}

	if (strcmp(cmd, "set_fork") == 0) {
		n = sscanf(kbuf, "%23s %d %d", cmd, &pid_i, &fblk_i);
		if (n != 3 || pid_i <= 1 || (fblk_i != 0 && fblk_i != 1))
			return -EINVAL;

		spin_lock_irqsave(&guard_lock, flags);
		e = find_entry_locked((pid_t)pid_i);
		if (!e) {
			spin_unlock_irqrestore(&guard_lock, flags);
			return -ESRCH;
		}
		e->fork_block = (u8)fblk_i;
		spin_unlock_irqrestore(&guard_lock, flags);

		hashiros_log_alert((pid_t)pid_i, "FORK_CTRL",
				   fblk_i ? "fork_block=1" : "fork_block=0",
				   "registered PID", "CONFIGURED");
		return count;
	}

	if (strcmp(cmd, "set_watchdog") == 0) {
		n = sscanf(kbuf, "%23s %d %d %d", cmd, &pid_i, &wd_i, &act_i);
		if (n < 3 || pid_i <= 1 || wd_i < 0 || wd_i > 1000 || act_i < 0 || act_i > 2)
			return -EINVAL;

		spin_lock_irqsave(&guard_lock, flags);
		e = find_entry_locked((pid_t)pid_i);
		if (!e) {
			spin_unlock_irqrestore(&guard_lock, flags);
			return -ESRCH;
		}
		e->max_forks_window = (u32)wd_i;
		e->fork_count_window = 0;
		e->window_start_ns = ktime_get_ns();
		e->fork_block = 0;
		if (n >= 4)
			e->breach_action = (u8)act_i;
		spin_unlock_irqrestore(&guard_lock, flags);

		{
			char thr[32];

			snprintf(thr, sizeof(thr), "%d forks/5s", wd_i);
			hashiros_log_alert((pid_t)pid_i, "WATCHDOG_CFG", "armed",
					   thr, action_to_str((u8)act_i));
		}
		return count;
	}

	if (strcmp(cmd, "unregister") == 0) {
		n = sscanf(kbuf, "%23s %d", cmd, &pid_i);
		if (n != 2 || pid_i <= 1)
			return -EINVAL;

		spin_lock_irqsave(&guard_lock, flags);
		e = find_entry_locked((pid_t)pid_i);
		if (!e) {
			spin_unlock_irqrestore(&guard_lock, flags);
			return -ESRCH;
		}
		e->in_use = false;
		atomic_dec(&hashiros_guard_active_count);
		spin_unlock_irqrestore(&guard_lock, flags);

		hashiros_log_alert((pid_t)pid_i, "GUARD_UNREG", "removed", "-", "UNREGISTERED");
		return count;
	}

	return -EINVAL;
}

static int guard_open(struct inode *inode, struct file *file)
{
	return single_open(file, guard_show, NULL);
}

static const struct proc_ops guard_proc_ops = {
	.proc_open    = guard_open,
	.proc_read    = seq_read,
	.proc_write   = guard_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int __init hashiros_guard_init(void)
{
	if (!proc_create("kernel_alerts", 0444, NULL, &kernel_alerts_proc_ops))
		pr_warn("HashirOS: failed to create /proc/kernel_alerts\n");
	if (!proc_create("hashiros_guard", 0644, NULL, &guard_proc_ops))
		pr_warn("HashirOS: failed to create /proc/hashiros_guard\n");

	pr_info("HashirOS: Syscall Guard, Watchdog & /proc/kernel_alerts initialized (G=%u)\n",
		HASHIROS_GROUP_NUM);
	return 0;
}
late_initcall(hashiros_guard_init);
