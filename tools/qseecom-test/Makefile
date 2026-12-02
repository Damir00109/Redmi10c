obj-m += qseecom_silead_test.o
KDIR ?= ../../out/src/linux
BUILD ?= ../../out/build/linux-7.3
ARCH ?= arm64
CROSS_COMPILE ?= aarch64-linux-gnu-
all:
	$(MAKE) -C $(KDIR) O=$(abspath $(BUILD)) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules
clean:
	$(MAKE) -C $(KDIR) O=$(abspath $(BUILD)) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
