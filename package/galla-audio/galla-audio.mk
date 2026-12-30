GALLA_AUDIO_VERSION = 1.0
GALLA_AUDIO_SITE = $(BR2_EXTERNAL_GALLAOS_REWIND_PATH)/package/galla-audio/src
GALLA_AUDIO_SITE_METHOD = local
GALLA_AUDIO_LICENSE = MIT

define GALLA_AUDIO_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu11 $(@D)/volumed.c -o $(@D)/volumed $(TARGET_LDFLAGS)
endef

define GALLA_AUDIO_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/volumed $(TARGET_DIR)/usr/bin/volumed
endef

$(eval $(generic-package))
