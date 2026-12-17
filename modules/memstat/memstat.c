// SPDX-License-Identifier: GPL-2.0
/*
 * modules/memstat/memstat.c
 *
 * Area 3: HashirOS (G=242729) Memory Management & Memory Address Map Module
 *
 * Interfaces:
 *   1. /proc/memstat_g242729 (0666) - System RAM, target PID VSZ/RSS/VMAs/page faults,
 *      96 MB group threshold warning (+ /proc/kernel_alerts logging), runtime guard limit display.
 *   2. /proc/memmap_g242729  (0666) - Full process virtual memory address map with
 *      start-end addresses, rwxp permissions, size, and mapping type ([heap], [stack],
 *      [vdso], file path, or [anon]), with UID / CAP_SYS_PTRACE access enforcement.
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#include <linux/capability.h>
#include <linux/cred.h>
#include <linux/dcache.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/mmap_lock.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/pid.h>
#include <linux/proc_fs.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/mm.h>
#include <linux/sched/task.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/hashiros_status.h>

#define MEMSTAT_PROC_NAME       "memstat_g242729"
#define MEMMAP_PROC_NAME        "memmap_g242729"
#define MEMSTAT_MAX_VMA_PREVIEW 12

MODULE_LICENSE("GPL");
MODULE_AUTHOR("M Hashir Hameed (Roll No: 242729)");
MODULE_DESCRIPTION("HashirOS (G=242729) Memory Statistics, rwxp Address Map & Alert Module");
MODULE_VERSION("2.0");

/* Group default threshold = 96 MB; optionally tunable at runtime by root */
static unsigned int threshold_mb = HASHIROS_MEM_THRESH_MB;
module_param(threshold_mb, uint, 0644);
MODULE_PARM_DESC(threshold_mb, "Memory warning threshold in MB (default 96 MB for G=242729)");

static struct proc_dir_entry *memstat_entry;
static struct proc_dir_entry *memmap_entry;
static DEFINE_MUTEX(memstat_lock);
static pid_t selected_pid = 1;

static const char *guard_act_name(u8 act)
{
	switch (act) {
	case HASHIROS_ACT_PAUSE:
		return "PAUSE (SIGSTOP)";
	case HASHIROS_ACT_TERMINATE:
		return "TERMINATE (SIGKILL)";
	default:
		return "ALERT_ONLY";
	}
}

static bool can_inspect_memmap(struct task_struct *task)
{
	const struct cred *tcred;
	bool allowed;

	if (capable(CAP_SYS_PTRACE) || capable(CAP_SYS_ADMIN))
		return true;

	rcu_read_lock();
	tcred = __task_cred(task);
	allowed = uid_eq(current_euid(), tcred->uid) ||
		  uid_eq(current_euid(), tcred->euid);
	rcu_read_unlock();
	return allowed;
}

static const char *classify_vma(struct mm_struct *mm, struct vm_area_struct *vma,
				char *path_buf, size_t path_len)
{
	if (vma->vm_file) {
		char *p = d_path(&vma->vm_file->f_path, path_buf, (int)path_len);

		if (!IS_ERR(p))
			return p;
		return "[file]";
	}
	if (vma->vm_start <= mm->brk && vma->vm_end >= mm->start_brk)
		return "[heap]";
	if (vma->vm_start <= mm->start_stack && vma->vm_end >= mm->start_stack)
		return "[stack]";
	if (vma->vm_ops && vma->vm_ops->name) {
		const char *n = vma->vm_ops->name(vma);

		if (n)
			return n;
	}
	if (vma->anon_vma)
		return "[anon]";
	return "[anon/unmapped]";
}

static int memstat_show(struct seq_file *m, void *v)
{
	struct sysinfo si;
	unsigned long total_ram_kb, free_ram_kb;
	unsigned long total_ram_mb, free_ram_mb;
	unsigned int active_thresh;
	pid_t pid;
	struct pid *pid_struct;
	struct task_struct *task = NULL;
	struct mm_struct *mm = NULL;
	u32 rt_limit_mb = 0;
	u8 rt_action = 0;
	int has_rt_limit;

	si_meminfo(&si);
	total_ram_kb = (si.totalram * (unsigned long)si.mem_unit) >> 10;
	free_ram_kb  = (si.freeram  * (unsigned long)si.mem_unit) >> 10;
	total_ram_mb = total_ram_kb >> 10;
	free_ram_mb  = free_ram_kb  >> 10;

	active_thresh = threshold_mb ? threshold_mb : HASHIROS_MEM_THRESH_MB;

	mutex_lock(&memstat_lock);
	pid = selected_pid;
	mutex_unlock(&memstat_lock);

	seq_puts(m, "========================================================================\n");
	seq_printf(m, "HashirOS Memory Statistics | Group: G=%u | Student: %s (%u)\n",
		   HASHIROS_GROUP_NUM, HASHIROS_STUDENT_NAME, HASHIROS_ROLL_NO);
	seq_puts(m, "========================================================================\n");
	seq_puts(m, "[System Memory]\n");
	seq_printf(m, "  Total RAM              : %lu MB (%lu KB)\n", total_ram_mb, total_ram_kb);
	seq_printf(m, "  Free RAM               : %lu MB (%lu KB)\n", free_ram_mb, free_ram_kb);
	seq_printf(m, "  Group Memory Threshold : %u MB (Formula: 64 + 8 * (242729 %% 5))\n",
		   active_thresh);
	seq_printf(m, "  Selected PID           : %d\n", pid);
	seq_puts(m, "------------------------------------------------------------------------\n");
	seq_puts(m, "[Process Memory]\n");

	rcu_read_lock();
	pid_struct = find_vpid(pid);
	task = pid_task(pid_struct, PIDTYPE_PID);
	if (task)
		get_task_struct(task);
	rcu_read_unlock();

	if (!task) {
		seq_printf(m, "  Status                 : Process PID %d not found (may have exited)\n", pid);
		seq_puts(m, "========================================================================\n");
		return 0;
	}

	has_rt_limit = hashiros_guard_get_mem_policy(task_pid_vnr(task), &rt_limit_mb, &rt_action);

	seq_printf(m, "  PID                    : %d\n", task_pid_vnr(task));
	seq_printf(m, "  Process Name           : %s\n", task->comm);
	seq_printf(m, "  Minor Page Faults      : %lu\n", task->min_flt);
	seq_printf(m, "  Major Page Faults      : %lu\n", task->maj_flt);
	if (has_rt_limit)
		seq_printf(m, "  Runtime Guard Limit    : %u MB (Action: %s)\n",
			   rt_limit_mb, guard_act_name(rt_action));
	else
		seq_puts(m, "  Runtime Guard Limit    : Not Registered (Group Default Applies)\n");

	mm = get_task_mm(task);
	if (!mm) {
		seq_puts(m, "  Memory Map (mm_struct) : None (kernel thread or exiting process)\n");
		put_task_struct(task);
		seq_puts(m, "========================================================================\n");
		return 0;
	}

	mmap_read_lock(mm);
	{
		unsigned long vsz_kb = (mm->total_vm << (PAGE_SHIFT - 10));
		unsigned long rss_pages = get_mm_rss(mm);
		unsigned long rss_kb = (rss_pages << (PAGE_SHIFT - 10));
		unsigned long vsz_mb = vsz_kb >> 10;
		unsigned long rss_mb = rss_kb >> 10;
		int vma_count = mm->map_count;
		bool exceeded = (rss_kb >= ((unsigned long)active_thresh << 10));
		struct vm_area_struct *vma;
		int shown = 0;

		VMA_ITERATOR(vmi, mm, 0);

		seq_printf(m, "  VSZ (Virtual Memory)   : %lu KB (%lu MB)\n", vsz_kb, vsz_mb);
		seq_printf(m, "  RSS (Resident Set)     : %lu KB (%lu MB, %lu pages)\n",
			   rss_kb, rss_mb, rss_pages);
		seq_printf(m, "  VMA Count              : %d\n", vma_count);
		seq_printf(m, "  Threshold Status       : %s (Threshold = %u MB)\n",
			   exceeded ? "EXCEEDED - WARNING LOGGED" : "WITHIN LIMIT",
			   active_thresh);

		if (exceeded) {
			char obs[32], thr[32];

			snprintf(obs, sizeof(obs), "%lu MB (%lu KB)", rss_mb, rss_kb);
			snprintf(thr, sizeof(thr), "%u MB", active_thresh);
			printk(KERN_WARNING
			       "HashirOS memstat [G=%u]: WARNING PID %d (%s) RSS=%lu MB (%lu KB) exceeded group threshold %u MB (VSZ=%lu MB, VMAs=%d)\n",
			       HASHIROS_GROUP_NUM, task_pid_vnr(task), task->comm,
			       rss_mb, rss_kb, active_thresh, vsz_mb, vma_count);
			hashiros_log_alert(task_pid_vnr(task), "MEM_THRESHOLD", obs, thr, "KERN_WARNING");
		}

		seq_puts(m, "------------------------------------------------------------------------\n");
		seq_printf(m, "[VMA Preview (first %d of %d regions — see /proc/%s for full map)]\n",
			   vma_count < MEMSTAT_MAX_VMA_PREVIEW ? vma_count : MEMSTAT_MAX_VMA_PREVIEW,
			   vma_count, MEMMAP_PROC_NAME);
		for_each_vma(vmi, vma) {
			if (shown >= MEMSTAT_MAX_VMA_PREVIEW)
				break;
			seq_printf(m, "  %016lx-%016lx %c%c%c%c (%lu KB)\n",
				   vma->vm_start, vma->vm_end,
				   (vma->vm_flags & VM_READ) ? 'r' : '-',
				   (vma->vm_flags & VM_WRITE) ? 'w' : '-',
				   (vma->vm_flags & VM_EXEC) ? 'x' : '-',
				   (vma->vm_flags & VM_MAYSHARE) ? 's' : 'p',
				   (vma->vm_end - vma->vm_start) >> 10);
			shown++;
		}
	}
	mmap_read_unlock(mm);
	mmput(mm);
	put_task_struct(task);

	seq_puts(m, "========================================================================\n");
	return 0;
}

static int memmap_show(struct seq_file *m, void *v)
{
	pid_t pid;
	struct pid *pid_struct;
	struct task_struct *task = NULL;
	struct mm_struct *mm = NULL;
	char *path_buf;

	mutex_lock(&memstat_lock);
	pid = selected_pid;
	mutex_unlock(&memstat_lock);

	rcu_read_lock();
	pid_struct = find_vpid(pid);
	task = pid_task(pid_struct, PIDTYPE_PID);
	if (task)
		get_task_struct(task);
	rcu_read_unlock();

	if (!task) {
		seq_printf(m, "HashirOS Memory Address Map: PID %d not found\n", pid);
		return 0;
	}

	/* Enforce UID / CAP_SYS_PTRACE access restriction */
	if (!can_inspect_memmap(task)) {
		put_task_struct(task);
		return -EACCES;
	}

	seq_puts(m, "==================================================================================================\n");
	seq_printf(m, "HashirOS Process Memory Address Map (/proc/%s) | PID=%d (%s) | G=%u\n",
		   MEMMAP_PROC_NAME, task_pid_vnr(task), task->comm, HASHIROS_GROUP_NUM);
	seq_puts(m, "==================================================================================================\n");
	seq_printf(m, "%-16s %-16s %-6s %-10s %s\n",
		   "START_ADDR", "END_ADDR", "PERMS", "SIZE_KB", "MAPPING_TYPE");
	seq_puts(m, "--------------------------------------------------------------------------------------------------\n");

	mm = get_task_mm(task);
	if (!mm) {
		seq_puts(m, "  (No userspace memory map — kernel thread or exiting process)\n");
		put_task_struct(task);
		return 0;
	}

	path_buf = kmalloc(PATH_MAX, GFP_KERNEL);
	if (!path_buf) {
		mmput(mm);
		put_task_struct(task);
		return -ENOMEM;
	}

	mmap_read_lock(mm);
	{
		struct vm_area_struct *vma;
		int total_vmas = 0;

		VMA_ITERATOR(vmi, mm, 0);

		for_each_vma(vmi, vma) {
			const char *mtype = classify_vma(mm, vma, path_buf, PATH_MAX);

			seq_printf(m, "%016lx %016lx %c%c%c%c   %-10lu %s\n",
				   vma->vm_start, vma->vm_end,
				   (vma->vm_flags & VM_READ) ? 'r' : '-',
				   (vma->vm_flags & VM_WRITE) ? 'w' : '-',
				   (vma->vm_flags & VM_EXEC) ? 'x' : '-',
				   (vma->vm_flags & VM_MAYSHARE) ? 's' : 'p',
				   (vma->vm_end - vma->vm_start) >> 10,
				   mtype);
			total_vmas++;
		}
		seq_puts(m, "--------------------------------------------------------------------------------------------------\n");
		seq_printf(m, "Total Mapped VMAs: %d\n", total_vmas);
	}
	mmap_read_unlock(mm);

	kfree(path_buf);
	mmput(mm);
	put_task_struct(task);
	seq_puts(m, "==================================================================================================\n");
	return 0;
}

static ssize_t memstat_write(struct file *file, const char __user *ubuf,
			     size_t count, loff_t *ppos)
{
	char kbuf[32];
	char *trimmed;
	int pid_val;
	int ret;
	struct pid *pid_struct;
	struct task_struct *task;

	if (count == 0 || count >= sizeof(kbuf))
		return -EINVAL;

	if (copy_from_user(kbuf, ubuf, count))
		return -EFAULT;

	kbuf[count] = '\0';
	trimmed = strim(kbuf);
	if (!trimmed[0])
		return -EINVAL;

	ret = kstrtoint(trimmed, 10, &pid_val);
	if (ret < 0 || pid_val <= 0)
		return -EINVAL;

	/* Verify PID refers to a valid live process before accepting */
	rcu_read_lock();
	pid_struct = find_vpid(pid_val);
	task = pid_task(pid_struct, PIDTYPE_PID);
	rcu_read_unlock();

	if (!task)
		return -ESRCH;

	mutex_lock(&memstat_lock);
	selected_pid = (pid_t)pid_val;
	mutex_unlock(&memstat_lock);

	return count;
}

static int memstat_open(struct inode *inode, struct file *file)
{
	return single_open(file, memstat_show, NULL);
}

static int memmap_open(struct inode *inode, struct file *file)
{
	return single_open(file, memmap_show, NULL);
}

static const struct proc_ops memstat_proc_ops = {
	.proc_open    = memstat_open,
	.proc_read    = seq_read,
	.proc_write   = memstat_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static const struct proc_ops memmap_proc_ops = {
	.proc_open    = memmap_open,
	.proc_read    = seq_read,
	.proc_write   = memstat_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int __init memstat_init(void)
{
	memstat_entry = proc_create(MEMSTAT_PROC_NAME, 0666, NULL, &memstat_proc_ops);
	if (!memstat_entry) {
		pr_err("HashirOS memstat: failed to create /proc/%s\n", MEMSTAT_PROC_NAME);
		return -ENOMEM;
	}

	memmap_entry = proc_create(MEMMAP_PROC_NAME, 0666, NULL, &memmap_proc_ops);
	if (!memmap_entry)
		pr_warn("HashirOS memstat: failed to create /proc/%s\n", MEMMAP_PROC_NAME);

	hashiros_register_module(HASHIROS_MOD_MEMSTAT);
	pr_info("HashirOS memstat v2.0: loaded (/proc/%s + /proc/%s, mode=0666, threshold=%u MB)\n",
		MEMSTAT_PROC_NAME, MEMMAP_PROC_NAME, threshold_mb);
	return 0;
}

static void __exit memstat_exit(void)
{
	hashiros_unregister_module(HASHIROS_MOD_MEMSTAT);
	if (memmap_entry)
		proc_remove(memmap_entry);
	if (memstat_entry)
		proc_remove(memstat_entry);
	pr_info("HashirOS memstat: unloaded (/proc/%s and /proc/%s removed)\n",
		MEMSTAT_PROC_NAME, MEMMAP_PROC_NAME);
}

module_init(memstat_init);
module_exit(memstat_exit);
