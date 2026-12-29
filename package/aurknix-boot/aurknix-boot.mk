AURKNIX_BOOT_VERSION = 20261125
AURKNIX_BOOT_SOURCE = AURKNIX-RK3566.aarch64-$(AURKNIX_BOOT_VERSION)-Specific.img.gz
AURKNIX_BOOT_SITE = https://github.com/AveyondFly/distribution_rocknix/releases/download/$(AURKNIX_BOOT_VERSION)
AURKNIX_BOOT_LICENSE = GPL-2.0 (kernel, module, U-Boot), Rockchip boot blobs
AURKNIX_BOOT_REDISTRIBUTE = NO
AURKNIX_BOOT_DEPENDENCIES = host-mtools host-squashfs
AURKNIX_BOOT_INSTALL_IMAGES = YES

# Must match the kernel inside the release above.
AURKNIX_BOOT_MODULE = usr/lib/kernel-overlays/base/lib/modules/6.18.21/rocknix-joypad/rocknix-joypad.ko
# Awinic chip behind the joystick LEDs
AURKNIX_BOOT_LED_MODULE = usr/lib/kernel-overlays/base/lib/modules/6.18.21/kernel/drivers/leds/leds-aw200xx.ko

# Image layout: loader in sectors 64-32767, then a 2 GiB FAT boot partition.
define AURKNIX_BOOT_EXTRACT_CMDS
	(gzip -dc $(AURKNIX_BOOT_DL_DIR)/$(AURKNIX_BOOT_SOURCE) || true) | \
		head -c 2064M > $(@D)/aurknix.img
	dd if=$(@D)/aurknix.img of=$(@D)/loader.bin bs=512 skip=64 count=32704
	MTOOLS_SKIP_CHECK=1 $(HOST_DIR)/bin/mcopy -i $(@D)/aurknix.img@@16M \
		::KERNEL ::SYSTEM ::device_trees/rk3566-miniloong.dtb $(@D)/
	$(HOST_DIR)/bin/unsquashfs -d $(@D)/system $(@D)/SYSTEM \
		$(AURKNIX_BOOT_MODULE) $(AURKNIX_BOOT_LED_MODULE)
	cp $(@D)/system/$(AURKNIX_BOOT_MODULE) $(@D)/system/$(AURKNIX_BOOT_LED_MODULE) $(@D)/
	rm -rf $(@D)/aurknix.img $(@D)/SYSTEM $(@D)/system
endef

define AURKNIX_BOOT_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/rocknix-joypad.ko $(TARGET_DIR)/lib/modules/rocknix-joypad.ko
	$(INSTALL) -D -m 0644 $(@D)/leds-aw200xx.ko $(TARGET_DIR)/lib/modules/leds-aw200xx.ko
endef

define AURKNIX_BOOT_INSTALL_IMAGES_CMDS
	# The initramfs built into this kernel has no /root, which is where the
	# kernel mounts the system partition. This extra one only adds that folder.
	rm -rf $(@D)/initrd && mkdir -p $(@D)/initrd/root
	cd $(@D)/initrd && echo root | cpio -o -H newc -R 0:0 >$(BINARIES_DIR)/initrd.img
	cp $(@D)/loader.bin $(@D)/KERNEL $(@D)/rk3566-miniloong.dtb $(BINARIES_DIR)/
	cp $(BR2_EXTERNAL_GALLAOS_REWIND_PATH)/board/miniloong-pocket1/extlinux.conf $(BINARIES_DIR)/
endef

$(eval $(generic-package))
