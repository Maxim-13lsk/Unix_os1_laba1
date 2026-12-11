obj-m += zeroblk.o

KDIR ?= /lib/modules/$(shell uname -r)/build
SHELL := /bin/bash
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

load: all
	sudo insmod zeroblk.ko

unload:
	sudo rmmod zeroblk

test:
	sudo dd if=/dev/zeroblk bs=1M count=16 status=none | cmp - <(head -c 16M /dev/zero) && echo "OK: прочитаны только нули"

.PHONY: all clean load unload test
