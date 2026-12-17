/* SPDX-License-Identifier: GPL-2.0 */
/*
 * modules/group_dev/group_dev_ioctl.h
 *
 * Shared IOCTL interface for HashirOS Character Device (/dev/group242729)
 * Student: M Hashir Hameed (Roll No: 242729)
 */

#ifndef _GROUP_DEV_IOCTL_H
#define _GROUP_DEV_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define GROUP_IOC_MAGIC        'H'

/* Clear internal device buffer and reset valid byte count to 0 */
#define GROUP_IOC_CLEAR        _IO(GROUP_IOC_MAGIC, 1)

/* Retrieve the number of valid bytes currently stored in the device buffer */
#define GROUP_IOC_GET_COUNT    _IOR(GROUP_IOC_MAGIC, 2, int)

/* Enable (1) or disable (0) wait-queue blocking read mode on empty buffer */
#define GROUP_IOC_SET_BLOCKING _IOW(GROUP_IOC_MAGIC, 3, int)

/* Synchronize logical valid byte count (0..2048) after zero-copy mmap write */
#define GROUP_IOC_SET_COUNT    _IOW(GROUP_IOC_MAGIC, 4, int)

#endif /* _GROUP_DEV_IOCTL_H */
