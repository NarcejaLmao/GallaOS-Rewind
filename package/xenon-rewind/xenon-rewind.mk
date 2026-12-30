XENON_REWIND_VERSION = 1.0
XENON_REWIND_SITE = $(BR2_EXTERNAL_GALLAOS_REWIND_PATH)/package/xenon-rewind/src
XENON_REWIND_SITE_METHOD = local
XENON_REWIND_LICENSE = MIT
XENON_REWIND_DEPENDENCIES = sdl2

define XENON_REWIND_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu11 \
		-DGALLAOS_VERSION='"$(or $(GALLAOS_VERSION),dev)"' \
		-DGALLAOS_BUILD_ID='"$(or $(GALLAOS_BUILD_ID),dev)"' \
		$(@D)/xenon-ui.c -o $(@D)/xenon-ui \
		$(TARGET_LDFLAGS) `$(STAGING_DIR)/usr/bin/sdl2-config --cflags --libs` -lm
endef

define XENON_REWIND_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/xenon-ui $(TARGET_DIR)/usr/bin/xenon-ui
	mkdir -p $(TARGET_DIR)/etc
	echo '$(or $(GALLAOS_BUILD_ID),dev)' >$(TARGET_DIR)/etc/gallaos-build-id
endef

$(eval $(generic-package))
