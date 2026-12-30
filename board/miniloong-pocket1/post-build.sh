#!/bin/sh
# Enforce executable permissions on board service scripts in the target rootfs.
set -eu
TARGET_DIR=${1:?Buildroot target directory is required}
chmod 0755 \
    "$TARGET_DIR/usr/sbin/galla-suspend" \
    "$TARGET_DIR/usr/sbin/galla-performance" \
    "$TARGET_DIR/usr/sbin/galla-setdatetime" \
    "$TARGET_DIR/usr/bin/rungame" \
    "$TARGET_DIR/usr/bin/volume" \
    "$TARGET_DIR/usr/bin/mkshare" \
    "$TARGET_DIR/usr/bin/bootlog" \
    "$TARGET_DIR/usr/bin/savelogs"
