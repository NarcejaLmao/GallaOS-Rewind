# FinalBurn Neo, built as its Neo Geo only core to keep the image small.
LIBRETRO_FBNEO_NEOGEO_VERSION = 8b3b3d8b56b079116f2fed320bf9de961234c066
LIBRETRO_FBNEO_NEOGEO_SITE = $(call github,libretro,FBNeo,$(LIBRETRO_FBNEO_NEOGEO_VERSION))
LIBRETRO_FBNEO_NEOGEO_LICENSE = Non-commercial
LIBRETRO_FBNEO_NEOGEO_LICENSE_FILES = src/license.txt

LIBRETRO_FBNEO_NEOGEO_MAKE_OPTS = -C $(@D)/src/burner/libretro SUBSET=neogeo platform=unix

# The checked-in driver list names every arcade board, so it is regenerated for
# the Neo Geo subset first. That step builds and runs helpers on the build host.
define LIBRETRO_FBNEO_NEOGEO_BUILD_CMDS
	$(MAKE1) $(LIBRETRO_FBNEO_NEOGEO_MAKE_OPTS) \
		CC_SYSTEM="$(HOSTCC)" CXX_SYSTEM="$(HOSTCXX)" generate-files
	$(TARGET_CONFIGURE_OPTS) $(MAKE) $(LIBRETRO_FBNEO_NEOGEO_MAKE_OPTS)
endef

define LIBRETRO_FBNEO_NEOGEO_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/src/burner/libretro/fbneo_neogeo_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/fbneo_neogeo_libretro.so
endef

$(eval $(generic-package))
