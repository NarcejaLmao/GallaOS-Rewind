# GallaOS

GallaOS is a minimal Buildroot-based Linux emulation custom firmware for retro
emulation handhelds built on the ROCKNIX kernel and device trees.

## Architecture

Xenon UI is the frontend only: it renders the launcher, handles navigation,
shows settings, and launches games. It does not build or supervise system
services, own the early userspace init, or directly drive display/LED hardware.

System functionality is split into independent Buildroot packages:

- `galla-audio`: system-wide volume-button daemon.
- `galla-display`: boot splash and display/joystick-LED daemon. Xenon UI stores
  preferences and sends screen-state requests; this daemon owns sysfs access.
- `galla-power`: physical power-button daemon and suspend-to-RAM integration.

The board rootfs overlay owns `/init`, BusyBox `inittab`, and board-specific
runtime scripts. This means power, audio, and display services start and keep
running independently of Xenon UI. Linux suspend-to-RAM freezes userspace,
including emulators, and the power daemon resumes after a supported wake event.

## Build

Use the project build script and the `gallaos_rewind_miniloong_defconfig` target
as described by the repository's build workflow.

## License

GallaOS's own code is released under the MIT License.
