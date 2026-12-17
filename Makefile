# Master Makefile for HashirOS Linux Kernel Customization Project
# Project: Hashir-242729 | Group: G=242729 | Student: M Hashir Hameed (242729)
# Target Kernel: Linux 6.6.164-G242729-HashirOS

include config/project_config

KDIR          ?= $(HOME)/kernel-src/linux-6.6.164
PRISTINE_KDIR ?= $(HOME)/kernel-src/linux-6.6.164-pristine
CC            := gcc
CFLAGS        := -Wall -Wextra -O2 -pthread
NPROC         := $(shell nproc)

TEST_BINS     := tests/syscall_test tests/schedtest tests/memtest tests/devtest \
                 tests/syscall_timer_test tests/guard_watchdog_test tests/mem_guard_test \
                 tests/dev_blocking_test tests/dev_mmap_bench

.PHONY: help setup kernel-config kernel modules tests load unload run-tests verify package clean

help:
	@echo "======================================================================"
	@echo "HashirOS (G=$(GROUP_NUM)) Master Project Makefile"
	@echo "Target Kernel: $(KERNEL_RELEASE)"
	@echo "======================================================================"
	@echo "  make help           - Show this help summary"
	@echo "  make setup          - Download, verify, and extract Linux $(KERNEL_VERSION)"
	@echo "  make kernel-config  - Configure Linux $(KERNEL_VERSION) (.config + cert fix)"
	@echo "  make kernel         - Build customized Linux $(KERNEL_RELEASE) kernel"
	@echo "  make modules        - Compile all 3 custom kernel modules (.ko)"
	@echo "  make tests          - Compile all 4 userspace C test programs"
	@echo "  make load           - Load all 3 custom kernel modules (requires sudo)"
	@echo "  make unload         - Unload all 3 custom kernel modules (requires sudo)"
	@echo "  make run-tests      - Execute all 4 test suites and log to docs/test_log.txt"
	@echo "  make verify         - Run full project verification script"
	@echo "  make package        - Generate group$(GROUP_NUM).patch and $(ZIP_FILE)"
	@echo "  make clean          - Clean module objects and compiled test binaries"
	@echo "======================================================================"

setup:
	@bash scripts/setup_kernel.sh

kernel-config:
	@cd $(KDIR) && \
		./scripts/config --set-str SYSTEM_TRUSTED_KEYS "" && \
		./scripts/config --disable SYSTEM_REVOCATION_KEYS && \
		./scripts/config --set-str LOCALVERSION "" && \
		./scripts/config --disable LOCALVERSION_AUTO && \
		./scripts/config --disable DEBUG_INFO_DWARF5 && \
		./scripts/config --disable DEBUG_INFO_BTF && \
		./scripts/config --enable DEBUG_INFO_NONE && \
		$(MAKE) olddefconfig

kernel:
	@bash scripts/build_kernel.sh

modules:
	@bash scripts/build_modules.sh

tests: $(TEST_BINS)

tests/syscall_test: tests/syscall_test.c config/group_config.h
	$(CC) $(CFLAGS) -o $@ $<

tests/schedtest: tests/schedtest.c config/group_config.h
	$(CC) $(CFLAGS) -o $@ $< -lm

tests/memtest: tests/memtest.c config/group_config.h
	$(CC) $(CFLAGS) -o $@ $<

tests/devtest: tests/devtest.c config/group_config.h modules/group_dev/group_dev_ioctl.h
	$(CC) $(CFLAGS) -o $@ $<

tests/syscall_timer_test: tests/syscall_timer_test.c config/group_config.h
	$(CC) $(CFLAGS) -o $@ $<

tests/guard_watchdog_test: tests/guard_watchdog_test.c config/group_config.h
	$(CC) $(CFLAGS) -o $@ $<

tests/mem_guard_test: tests/mem_guard_test.c config/group_config.h
	$(CC) $(CFLAGS) -o $@ $<

tests/dev_blocking_test: tests/dev_blocking_test.c config/group_config.h modules/group_dev/group_dev_ioctl.h
	$(CC) $(CFLAGS) -o $@ $<

tests/dev_mmap_bench: tests/dev_mmap_bench.c config/group_config.h modules/group_dev/group_dev_ioctl.h
	$(CC) $(CFLAGS) -o $@ $<

load:
	@sudo insmod modules/schedinfo/schedinfo.ko
	@sudo insmod modules/memstat/memstat.ko
	@sudo insmod modules/group_dev/group_dev.ko
	@lsmod | grep -E "schedinfo|memstat|group_dev"

unload:
	@-sudo rmmod group_dev 2>/dev/null || true
	@-sudo rmmod memstat 2>/dev/null || true
	@-sudo rmmod schedinfo 2>/dev/null || true

run-tests:
	@bash scripts/test_all.sh

verify:
	@bash scripts/verify_project.sh

package:
	@bash scripts/package_project.sh

clean:
	@$(MAKE) -C modules/schedinfo KDIR=$(KDIR) clean || true
	@$(MAKE) -C modules/memstat KDIR=$(KDIR) clean || true
	@$(MAKE) -C modules/group_dev KDIR=$(KDIR) clean || true
	@rm -f $(TEST_BINS)
