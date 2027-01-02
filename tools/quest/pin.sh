#!/bin/sh
# The headset's clocks for comparing times, over adb.
#   tools/quest/pin.sh on [gpu level] [cpu level]   held there (5, 4). Without the charging boost, which on the charger goes above a pinned level (599 to 640 MHz at 5)
#   tools/quest/pin.sh off                          as it comes
#   tools/quest/pin.sh free                         as it comes to a player on the battery: no level held, and no charging boost
#   tools/quest/pin.sh check [seconds]              how often which GPU clock was seen; fails if more than one was
case "$1" in
on) adb shell "setprop debug.crcs.disable_charging_boost 1; setprop debug.oculus.gpuLevel ${2:-5}; setprop debug.oculus.cpuLevel ${3:-4}" && sleep 3 && "$0" check 4 ;;
off) adb shell "setprop debug.crcs.disable_charging_boost 0; setprop debug.oculus.gpuLevel ''; setprop debug.oculus.cpuLevel ''" ;;
free) adb shell "setprop debug.crcs.disable_charging_boost 1; setprop debug.oculus.gpuLevel ''; setprop debug.oculus.cpuLevel ''" ;;
check) adb shell "i=0; while [ \$i -lt $(( ${2:-10} * 4 )) ]; do cat /sys/class/kgsl/kgsl-3d0/devfreq/cur_freq; sleep 0.25; i=\$((i+1)); done" < /dev/null | tr -d '\r' | sort | uniq -c | awk '{printf "GPU %d MHz: %d times\n", $2 / 1e6, $1} END {exit NR != 1}' ;;
*) sed -n '3,6p' "$0"; exit 2 ;;
esac
