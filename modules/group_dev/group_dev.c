// SPDX-License-Identifier: GPL-2.0
/*
 * modules/group_dev/group_dev.c
 *
 * Area 4: HashirOS (G=242729) Character Device Driver v2.0
 * Device Node: /dev/group242729
 * Logical Buffer Capacity: ((242729 % 4) + 1) * 1024 = 2048 bytes (2 KB)
 * Backing Page: Single page-aligned PAGE_SIZE (4096 B) kernel page for safe zero-copy mmap
 *
 * Features:
 *   - Real Linux character device (alloc_chrdev_region, cdev, class, device_create)
 *   - Mutex-protected shared 2048-byte buffer (supports O_APPEND concurrent writes)
 *   - Wait-queue blocking read + O_NONBLOCK (-EAGAIN) + clean signal interruption (-ERESTARTSYS)
 *   - Safe zero-copy mmap via vm_insert_page() with strict length/offset/permission validation
 *   - IOCTL commands: GROUP_IOC_CLEAR, GROUP_IOC_GET_COUNT, GROUP_IOC_SET_BLOCKING, GROUP_IOC_SET_COUNT
 *   - Live driver telemetry at /proc/group242729_stats
 *   - Live registration with HashirOS kernel module status registry
 *
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/gfp.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <linux/hashiros_status.h>

#include "group_dev_ioctl.h"

#define GROUP_DEV_NAME       "group242729"
#define GROUP_DEV_CLASS      "group242729_class"
#define GROUP_DEV_STATS_PROC "group242729_stats"
#define GROUP_DEV_BUF_SIZE   HASHIROS_DEV_BUF_SIZE /* 2048 bytes */

MODULE_LICENSE("GPL");
MODULE_AUTHOR("M Hashir Hameed (Roll No: 242729)");
MODULE_DESCRIPTION("HashirOS (G=242729) Synchronized Char Device with Blocking Read & Zero-Copy mmap");
MODULE_VERSION("2.0");

static bool blocking_read;
module_param(blocking_read, bool, 0644);
MODULE_PARM_DESC(blocking_read, "Block readers on empty buffer until data arrives (default: false)");

static dev_t dev_number;
static struct cdev group_cdev;
static struct class *group_class;
static struct device *group_device;
static struct proc_dir_entry *stats_proc_entry;

static struct page *dev_page;
static char *dev_buffer;
static size_t data_len;
static bool unloading;
static DEFINE_MUTEX(dev_mutex);
static DECLARE_WAIT_QUEUE_HEAD(read_wq);

/* Driver telemetry & reference counters */
static unsigned long stat_open_count;
static unsigned long stat_bytes_read;
static unsigned long stat_bytes_written;
static unsigned long stat_clear_count;
static unsigned long stat_blocking_waits;
static unsigned long stat_wakeups;
static unsigned long stat_mmap_total;
static atomic_t active_waiters = ATOMIC_INIT(0);
static atomic_t active_mmaps   = ATOMIC_INIT(0);

static char *group_devnode(const struct device *dev, umode_t *mode)
{
	if (mode)
		*mode = 0666;
	return NULL;
}

static int group_open(struct inode *inode, struct file *filp)
{
	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;
	stat_open_count++;
	mutex_unlock(&dev_mutex);
	return 0;
}

static int group_release(struct inode *inode, struct file *filp)
{
	return 0;
}

static ssize_t group_read(struct file *filp, char __user *ubuf,
			  size_t count, loff_t *ppos)
{
	size_t available;
	size_t to_copy;

	if (count == 0)
		return 0;

	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	/* Wait-queue blocking read when enabled and buffer is empty */
	while (blocking_read && data_len == 0 && *ppos == 0 && !unloading) {
		mutex_unlock(&dev_mutex);
		if (filp->f_flags & O_NONBLOCK)
			return -EAGAIN;

		atomic_inc(&active_waiters);
		if (wait_event_interruptible(read_wq, data_len > 0 || !blocking_read || unloading)) {
			atomic_dec(&active_waiters);
			return -ERESTARTSYS;
		}
		atomic_dec(&active_waiters);

		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		stat_blocking_waits++;
	}

	if (*ppos < 0) {
		mutex_unlock(&dev_mutex);
		return -EINVAL;
	}

	if ((size_t)*ppos >= data_len) {
		mutex_unlock(&dev_mutex);
		return 0; /* EOF */
	}

	available = data_len - (size_t)*ppos;
	to_copy = (count < available) ? count : available;

	if (copy_to_user(ubuf, dev_buffer + *ppos, to_copy)) {
		mutex_unlock(&dev_mutex);
		return -EFAULT;
	}

	*ppos += to_copy;
	stat_bytes_read += to_copy;
	mutex_unlock(&dev_mutex);
	return (ssize_t)to_copy;
}

static ssize_t group_write(struct file *filp, const char __user *ubuf,
			   size_t count, loff_t *ppos)
{
	size_t space_left;
	size_t to_copy;

	if (count == 0)
		return 0;

	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	if (filp->f_flags & O_APPEND)
		*ppos = (loff_t)data_len;

	if (*ppos < 0) {
		mutex_unlock(&dev_mutex);
		return -EINVAL;
	}

	if ((size_t)*ppos >= GROUP_DEV_BUF_SIZE) {
		mutex_unlock(&dev_mutex);
		return -ENOSPC;
	}

	space_left = GROUP_DEV_BUF_SIZE - (size_t)*ppos;
	to_copy = (count < space_left) ? count : space_left;

	if (copy_from_user(dev_buffer + *ppos, ubuf, to_copy)) {
		mutex_unlock(&dev_mutex);
		return -EFAULT;
	}

	*ppos += to_copy;
	if ((size_t)*ppos > data_len)
		data_len = (size_t)*ppos;

	stat_bytes_written += to_copy;
	if (waitqueue_active(&read_wq))
		stat_wakeups++;
	mutex_unlock(&dev_mutex);

	wake_up_interruptible(&read_wq);
	return (ssize_t)to_copy;
}

static loff_t group_llseek(struct file *filp, loff_t offset, int whence)
{
	loff_t new_pos;

	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	switch (whence) {
	case SEEK_SET:
		new_pos = offset;
		break;
	case SEEK_CUR:
		new_pos = filp->f_pos + offset;
		break;
	case SEEK_END:
		new_pos = (loff_t)data_len + offset;
		break;
	default:
		mutex_unlock(&dev_mutex);
		return -EINVAL;
	}

	if (new_pos < 0 || new_pos > GROUP_DEV_BUF_SIZE) {
		mutex_unlock(&dev_mutex);
		return -EINVAL;
	}

	filp->f_pos = new_pos;
	mutex_unlock(&dev_mutex);
	return new_pos;
}

/* -------------------------------------------------------------------------
 * Safe Zero-Copy mmap() — maps ONLY the single page-aligned dev_page
 * ------------------------------------------------------------------------- */
static void group_vma_open(struct vm_area_struct *vma)
{
	atomic_inc(&active_mmaps);
}

static void group_vma_close(struct vm_area_struct *vma)
{
	atomic_dec(&active_mmaps);
}

static const struct vm_operations_struct group_vm_ops = {
	.open  = group_vma_open,
	.close = group_vma_close,
};

static int group_mmap(struct file *filp, struct vm_area_struct *vma)
{
	unsigned long len = vma->vm_end - vma->vm_start;
	int ret;

	/* Prevent non-zero offsets or mappings larger than our single PAGE_SIZE buffer */
	if (vma->vm_pgoff != 0 || len == 0 || len > PAGE_SIZE)
		return -EINVAL;

	/* Enforce file descriptor write permissions */
	if ((vma->vm_flags & VM_WRITE) && !(filp->f_mode & FMODE_WRITE))
		return -EACCES;
	if ((vma->vm_flags & VM_READ) && !(filp->f_mode & FMODE_READ))
		return -EACCES;

	/* Prevent expanding mapping beyond dev_page or dumping kernel page */
	vm_flags_set(vma, VM_DONTEXPAND | VM_DONTDUMP);
	vma->vm_ops = &group_vm_ops;

	/* vm_insert_page safely takes a page refcount released automatically on munmap */
	ret = vm_insert_page(vma, vma->vm_start, dev_page);
	if (ret)
		return ret;

	if (mutex_lock_interruptible(&dev_mutex)) {
		return -ERESTARTSYS;
	}
	stat_mmap_total++;
	mutex_unlock(&dev_mutex);

	atomic_inc(&active_mmaps);
	return 0;
}

static long group_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int val;

	switch (cmd) {
	case GROUP_IOC_CLEAR:
		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		memset(dev_buffer, 0, PAGE_SIZE);
		data_len = 0;
		stat_clear_count++;
		mutex_unlock(&dev_mutex);
		return 0;

	case GROUP_IOC_GET_COUNT:
		if (!arg)
			return -EINVAL;
		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		val = (int)data_len;
		mutex_unlock(&dev_mutex);
		if (copy_to_user((int __user *)arg, &val, sizeof(val)))
			return -EFAULT;
		return 0;

	case GROUP_IOC_SET_BLOCKING:
		if (!arg)
			return -EINVAL;
		if (copy_from_user(&val, (int __user *)arg, sizeof(val)))
			return -EFAULT;
		if (val != 0 && val != 1)
			return -EINVAL;
		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		blocking_read = (val != 0);
		mutex_unlock(&dev_mutex);
		if (!blocking_read)
			wake_up_interruptible_all(&read_wq);
		return 0;

	case GROUP_IOC_SET_COUNT:
		if (!arg)
			return -EINVAL;
		if (copy_from_user(&val, (int __user *)arg, sizeof(val)))
			return -EFAULT;
		if (val < 0 || val > GROUP_DEV_BUF_SIZE)
			return -EINVAL;
		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		data_len = (size_t)val;
		mutex_unlock(&dev_mutex);
		if (val > 0)
			wake_up_interruptible(&read_wq);
		return 0;

	default:
		return -ENOTTY;
	}
}

static const struct file_operations group_fops = {
	.owner          = THIS_MODULE,
	.open           = group_open,
	.release        = group_release,
	.read           = group_read,
	.write          = group_write,
	.llseek         = group_llseek,
	.mmap           = group_mmap,
	.unlocked_ioctl = group_ioctl,
};

static int stats_show(struct seq_file *m, void *v)
{
	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	seq_puts(m, "==================================================================\n");
	seq_printf(m, "HashirOS Character Device Stats | /dev/%s (G=%u)\n",
		   GROUP_DEV_NAME, HASHIROS_GROUP_NUM);
	seq_puts(m, "==================================================================\n");
	seq_printf(m, "  Major / Minor        : %d / %d\n", MAJOR(dev_number), MINOR(dev_number));
	seq_printf(m, "  Buffer Capacity      : %u bytes (2 KB, 1 page=%lu B mmap)\n",
		   GROUP_DEV_BUF_SIZE, (unsigned long)PAGE_SIZE);
	seq_printf(m, "  Current Valid Bytes  : %zu bytes\n", data_len);
	seq_printf(m, "  Open Count           : %lu\n", stat_open_count);
	seq_printf(m, "  Total Bytes Read     : %lu\n", stat_bytes_read);
	seq_printf(m, "  Total Bytes Written  : %lu\n", stat_bytes_written);
	seq_printf(m, "  Buffer Clear Count   : %lu\n", stat_clear_count);
	seq_printf(m, "  Blocking Read Mode   : %s\n", blocking_read ? "enabled" : "disabled");
	seq_printf(m, "  Active Waiters       : %d\n", atomic_read(&active_waiters));
	seq_printf(m, "  Blocking Waits/Wakes : %lu / %lu\n", stat_blocking_waits, stat_wakeups);
	seq_printf(m, "  Active / Total mmaps : %d / %lu\n",
		   atomic_read(&active_mmaps), stat_mmap_total);
	seq_puts(m, "==================================================================\n");

	mutex_unlock(&dev_mutex);
	return 0;
}

static int stats_open(struct inode *inode, struct file *file)
{
	return single_open(file, stats_show, NULL);
}

static const struct proc_ops stats_proc_ops = {
	.proc_open    = stats_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int __init group_dev_init(void)
{
	int ret;

	dev_page = alloc_page(GFP_KERNEL | __GFP_ZERO);
	if (!dev_page)
		return -ENOMEM;
	dev_buffer = page_address(dev_page);
	unloading = false;

	ret = alloc_chrdev_region(&dev_number, 0, 1, GROUP_DEV_NAME);
	if (ret < 0) {
		pr_err("HashirOS group_dev: alloc_chrdev_region failed (%d)\n", ret);
		goto err_free_page;
	}

	cdev_init(&group_cdev, &group_fops);
	group_cdev.owner = THIS_MODULE;
	ret = cdev_add(&group_cdev, dev_number, 1);
	if (ret < 0) {
		pr_err("HashirOS group_dev: cdev_add failed (%d)\n", ret);
		goto err_unreg_region;
	}

	group_class = class_create(GROUP_DEV_CLASS);
	if (IS_ERR(group_class)) {
		ret = PTR_ERR(group_class);
		pr_err("HashirOS group_dev: class_create failed (%d)\n", ret);
		goto err_del_cdev;
	}
	group_class->devnode = group_devnode;

	group_device = device_create(group_class, NULL, dev_number, NULL, GROUP_DEV_NAME);
	if (IS_ERR(group_device)) {
		ret = PTR_ERR(group_device);
		pr_err("HashirOS group_dev: device_create failed (%d)\n", ret);
		goto err_destroy_class;
	}

	stats_proc_entry = proc_create(GROUP_DEV_STATS_PROC, 0444, NULL, &stats_proc_ops);
	if (!stats_proc_entry)
		pr_warn("HashirOS group_dev: failed to create /proc/%s\n", GROUP_DEV_STATS_PROC);

	hashiros_register_module(HASHIROS_MOD_GROUP_DEV);
	pr_info("HashirOS group_dev v2.0: registered /dev/%s (major=%d, minor=%d, buf=%u B, mmap=1 page)\n",
		GROUP_DEV_NAME, MAJOR(dev_number), MINOR(dev_number), GROUP_DEV_BUF_SIZE);
	return 0;

err_destroy_class:
	class_destroy(group_class);
err_del_cdev:
	cdev_del(&group_cdev);
err_unreg_region:
	unregister_chrdev_region(dev_number, 1);
err_free_page:
	__free_page(dev_page);
	return ret;
}

static void __exit group_dev_exit(void)
{
	unloading = true;
	wake_up_interruptible_all(&read_wq);

	hashiros_unregister_module(HASHIROS_MOD_GROUP_DEV);
	if (stats_proc_entry)
		proc_remove(stats_proc_entry);
	device_destroy(group_class, dev_number);
	class_destroy(group_class);
	cdev_del(&group_cdev);
	unregister_chrdev_region(dev_number, 1);
	if (dev_page)
		__free_page(dev_page);
	pr_info("HashirOS group_dev: unloaded (/dev/%s removed)\n", GROUP_DEV_NAME);
}

module_init(group_dev_init);
module_exit(group_dev_exit);
