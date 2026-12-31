# VICE is the Libretro core for the Commodore 64.
# Pin to an upstream commit so Buildroot uses the reproducible Git source.
LIBRETRO_VICE_VERSION = 6cbc44add8b0a03791b343712dc63dc1edad2675
LIBRETRO_VICE_SITE = https://github.com/libretro/vice-libretro.git
LIBRETRO_VICE_SITE_METHOD = git
LIBRETRO_VICE_LICENSE = GPL-2.0
LIBRETRO_VICE_LICENSE_FILES = vice/COPYING

# The tools are passed in the environment, so the core's Makefile can still
# add its own include paths to CFLAGS and CXXFLAGS.
define LIBRETRO_VICE_BUILD_CMDS
	$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile platform=unix EMUTYPE=x64
endef

define LIBRETRO_VICE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/vice_x64_libretro.so $(TARGET_DIR)/usr/lib/libretro/vice_x64_libretro.so
endef

$(eval $(generic-package))
