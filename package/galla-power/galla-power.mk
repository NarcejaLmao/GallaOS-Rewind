GALLA_POWER_VERSION = 1.0
GALLA_POWER_SITE = $(BR2_EXTERNAL_GALLAOS_REWIND_PATH)/package/galla-power/src
GALLA_POWER_SITE_METHOD = local
GALLA_POWER_LICENSE = MIT

define GALLA_POWER_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu11 -Wall -Wextra $(@D)/galla-powerd.c -o $(@D)/galla-powerd $(TARGET_LDFLAGS)
endef

define GALLA_POWER_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/galla-powerd $(TARGET_DIR)/usr/sbin/galla-powerd
endef

$(eval $(generic-package))
