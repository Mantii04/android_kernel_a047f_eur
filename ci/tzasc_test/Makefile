obj-m += tzasc_test.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=arm64 modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=arm64 clean

.PHONY: all clean
