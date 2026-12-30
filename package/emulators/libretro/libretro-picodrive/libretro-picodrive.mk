# PicoDrive is the libretro core with Sega 32X support.
LIBRETRO_PICODRIVE_VERSION = 1890c293
LIBRETRO_PICODRIVE_SITE = https://github.com/libretro/picodrive.git
LIBRETRO_PICODRIVE_SITE_METHOD = git
LIBRETRO_PICODRIVE_GIT_SUBMODULES = YES
LIBRETRO_PICODRIVE_LICENSE = Non-commercial
LIBRETRO_PICODRIVE_LICENSE_FILES = COPYING

# The target is RK3566 (AArch64). Disable the SH-2 dynarec here rather than
# allowing Makefile.libretro to infer the build host's x86 architecture.
# Use stdio for PicoDrive's MP3 decoder: its vendored dr_mp3 VFS adapter
# incorrectly assigns fopen64() (FILE *) to an RFILE * handle.
define LIBRETRO_PICODRIVE_BUILD_CMDS
	$(TARGET_CONFIGURE_OPTS) $(MAKE) -C $(@D) -f Makefile.libretro \
		platform=unix use_sh2drc=0 USE_LIBRETRO_VFS=0
endef

define LIBRETRO_PICODRIVE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/picodrive_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/picodrive_libretro.so
	$(INSTALL) -D -m 0644 $(@D)/COPYING \
		$(TARGET_DIR)/usr/share/licenses/libretro-picodrive/COPYING
endef

$(eval $(generic-package))
