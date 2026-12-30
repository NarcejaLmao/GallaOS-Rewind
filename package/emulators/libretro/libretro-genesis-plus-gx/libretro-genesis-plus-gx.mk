LIBRETRO_GENESIS_PLUS_GX_VERSION = 27426f00aa68f9f358c86919e8a40985326fa05b
LIBRETRO_GENESIS_PLUS_GX_SITE = $(call github,ekeeke,Genesis-Plus-GX,$(LIBRETRO_GENESIS_PLUS_GX_VERSION))
LIBRETRO_GENESIS_PLUS_GX_LICENSE = Non-commercial
LIBRETRO_GENESIS_PLUS_GX_LICENSE_FILES = LICENSE.txt
LIBRETRO_GENESIS_PLUS_GX_DEPENDENCIES = zlib

# Build only the libretro shared core for the target architecture.
define LIBRETRO_GENESIS_PLUS_GX_BUILD_CMDS
	$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile.libretro platform=unix
endef

define LIBRETRO_GENESIS_PLUS_GX_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/genesis_plus_gx_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/genesis_plus_gx_libretro.so
endef

$(eval $(generic-package))
