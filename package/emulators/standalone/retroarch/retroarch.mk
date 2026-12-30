RETROARCH_VERSION = 1.22.2
RETROARCH_SITE = $(call github,libretro,RetroArch,v$(RETROARCH_VERSION))
RETROARCH_LICENSE = GPL-3.0+
RETROARCH_LICENSE_FILES = COPYING
RETROARCH_DEPENDENCIES = alsa-lib host-pkgconf

# Our video driver; the patch in this directory only registers it.
define RETROARCH_ADD_GALLA_VIDEO
	cp $(RETROARCH_PKGDIR)/galla_gfx.c $(@D)/gfx/drivers/
endef
RETROARCH_POST_PATCH_HOOKS += RETROARCH_ADD_GALLA_VIDEO

RETROARCH_CONF_OPTS = --enable-alsa \
	--disable-x11 \
	--disable-wayland \
	--disable-kms \
	--disable-egl \
	--disable-opengl \
	--disable-opengl1 \
	--disable-opengles \
	--disable-vulkan \
	--disable-sdl \
	--disable-sdl2 \
	--disable-udev \
	--disable-pulse \
	--disable-oss \
	--disable-jack \
	--disable-pipewire \
	--disable-al \
	--disable-networking \
	--disable-ffmpeg \
	--disable-discord \
	--disable-freetype \
	--disable-qt \
	--disable-xmb \
	--disable-ozone \
	--disable-materialui \
	--disable-gfx_widgets \
	--disable-dbus \
	--disable-v4l2 \
	--disable-libusb \
	--disable-hid \
	--disable-microphone \
	--enable-rgui

# RetroArch has its own configure script, not autoconf. The -O3 comes after
# Buildroot's -O2 and so wins: our video driver scales every frame on the CPU.
define RETROARCH_CONFIGURE_CMDS
	(cd $(@D) && $(TARGET_CONFIGURE_OPTS) CFLAGS="$(TARGET_CFLAGS) -O3" CROSS_COMPILE="$(TARGET_CROSS)" \
		PKG_CONF_PATH="$(PKG_CONFIG_HOST_BINARY)" \
		./configure --host=$(GNU_TARGET_NAME) --prefix=/usr $(RETROARCH_CONF_OPTS))
endef

define RETROARCH_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)
endef

define RETROARCH_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/retroarch $(TARGET_DIR)/usr/bin/retroarch
endef

$(eval $(generic-package))
