#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sys="$tmp/sys"
mkdir -p "$sys/devices/system/cpu/cpufreq/policy0" "$sys/devices/system/cpu/cpufreq/policy4" "$sys/class/devfreq/gpu"
for p in policy0 policy4; do
    d="$sys/devices/system/cpu/cpufreq/$p"
    printf 'performance schedutil powersave\n' >"$d/scaling_available_governors"
    printf 'performance\n' >"$d/scaling_governor"
    printf 'balance_power balance_performance performance\n' >"$d/energy_performance_available_preferences"
    printf 'performance\n' >"$d/energy_performance_preference"
done
printf 'performance simple_ondemand\n' >"$sys/class/devfreq/gpu/available_governors"
printf 'performance\n' >"$sys/class/devfreq/gpu/governor"
SYSFS_ROOT="$sys" sh "$root/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-performance" game
for p in policy0 policy4; do
    d="$sys/devices/system/cpu/cpufreq/$p"
    [ "$(cat "$d/scaling_governor")" = schedutil ]
    [ "$(cat "$d/energy_performance_preference")" = performance ]
done
[ "$(cat "$sys/class/devfreq/gpu/governor")" = simple_ondemand ]
SYSFS_ROOT="$sys" sh "$root/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-performance" menu
for p in policy0 policy4; do
    [ "$(cat "$sys/devices/system/cpu/cpufreq/$p/energy_performance_preference")" = balance_power ]
done
grep -q '^GALLA_PERFORMANCE=.*galla-performance' "$root/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"
grep -q '^set_performance game$' "$root/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"
grep -q '^set_performance menu$' "$root/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"
if grep -q 'echo performance >' "$root/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"; then
    echo 'rungame still pins the CPU to performance governor' >&2
    exit 1
fi
echo 'power-efficiency: ok'
