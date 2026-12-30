# blueMSX is the cycle-accurate Libretro core for the MSX family.
LIBRETRO_BLUEMSX_VERSION = master
LIBRETRO_BLUEMSX_SITE = https://github.com/libretro/blueMSX-libretro.git
LIBRETRO_BLUEMSX_SITE_METHOD = git
LIBRETRO_BLUEMSX_GIT_SUBMODULES = YES
LIBRETRO_BLUEMSX_LICENSE = GPL-2.0
LIBRETRO_BLUEMSX_LICENSE_FILES = license.txt

# Match the upstream Libretro build recipe; this tree provides Makefile.libretro.
define LIBRETRO_BLUEMSX_BUILD_CMDS
	$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile.libretro
endef

define LIBRETRO_BLUEMSX_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/bluemsx_libretro.so \\
		$(TARGET_DIR)/usr/lib/libretro/bluemsx_libretro.so
	$(INSTALL) -d $(TARGET_DIR)/usr/share/retroarch/system
	if [ -d $(@D)/system/bluemsx/Machines ]; then \\
		cp -a $(@D)/system/bluemsx/Machines $(TARGET_DIR)/usr/share/retroarch/system/; \\
	fi
	if [ -d $(@D)/system/bluemsx/Databases ]; then \\
		cp -a $(@D)/system/bluemsx/Databases $(TARGET_DIR)/usr/share/retroarch/system/; \\
	fi
endef

$(eval $(generic-package))
