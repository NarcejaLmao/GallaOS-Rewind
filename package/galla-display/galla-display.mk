GALLA_DISPLAY_VERSION = 1.0
GALLA_DISPLAY_SITE = $(BR2_EXTERNAL_GALLAOS_REWIND_PATH)/package/galla-display/src
GALLA_DISPLAY_SITE_METHOD = local
GALLA_DISPLAY_LICENSE = MIT

define GALLA_DISPLAY_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu11 $(@D)/splash.c -o $(@D)/splash $(TARGET_LDFLAGS)
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu11 -Wall -Wextra $(@D)/galla-displayd.c -o $(@D)/galla-displayd $(TARGET_LDFLAGS)
endef

define GALLA_DISPLAY_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/splash $(TARGET_DIR)/usr/bin/splash
	$(INSTALL) -D -m 0755 $(@D)/galla-displayd $(TARGET_DIR)/usr/sbin/galla-displayd
endef

$(eval $(generic-package))
