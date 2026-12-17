obj-m += group_dev.o

KDIR ?= $(HOME)/kernel-src/linux-6.6.164
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
