# VICE is the Libretro core for the Commodore 64 and 128.
# Pin to an upstream commit so Buildroot uses the reproducible Git source.
LIBRETRO_VICE_VERSION = 6cbc44add8b0a03791b343712dc63dc1edad2675
LIBRETRO_VICE_SITE = https://github.com/libretro/vice-libretro.git
LIBRETRO_VICE_SITE_METHOD = git
LIBRETRO_VICE_LICENSE = GPL-2.0
LIBRETRO_VICE_LICENSE_FILES = vice/COPYING

# x64 is the Commodore 64 and x128 the Commodore 128. Each is a core of its own.
LIBRETRO_VICE_EMUTYPES = x64 x128

# The tools are passed in the environment, so the core's Makefile can still
# add its own include paths to CFLAGS and CXXFLAGS.
# Every core is built into the same object directory with different defines, so
# the objects are removed before each one. objectclean keeps the finished cores.
define LIBRETRO_VICE_BUILD_CMDS
	for emu in $(LIBRETRO_VICE_EMUTYPES); do \
		$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile platform=unix EMUTYPE=$$emu objectclean && \
		$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile platform=unix EMUTYPE=$$emu || exit 1; \
	done
endef

define LIBRETRO_VICE_INSTALL_TARGET_CMDS
	$(foreach emu,$(LIBRETRO_VICE_EMUTYPES),\
		$(INSTALL) -D -m 0755 $(@D)/vice_$(emu)_libretro.so $(TARGET_DIR)/usr/lib/libretro/vice_$(emu)_libretro.so
	)
endef

$(eval $(generic-package))
