# PUAE is the Libretro core for the Commodore Amiga.
# Pin to an upstream commit so Buildroot uses the reproducible Git source.
LIBRETRO_PUAE_VERSION = 5f08f5b3f54f30417d88485f37a9bccb2cb2201c
LIBRETRO_PUAE_SITE = https://github.com/libretro/libretro-uae.git
LIBRETRO_PUAE_SITE_METHOD = git
LIBRETRO_PUAE_LICENSE = GPL-2.0
LIBRETRO_PUAE_LICENSE_FILES = COPYING

define LIBRETRO_PUAE_BUILD_CMDS
	$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile platform=unix
endef

define LIBRETRO_PUAE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/puae_libretro.so $(TARGET_DIR)/usr/lib/libretro/puae_libretro.so
endef

$(eval $(generic-package))
