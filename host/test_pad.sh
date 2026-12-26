#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# A gamepad through the badge's own USB code into the game, on the PC:
#   host/test_pad.sh <abhost_usb> <data folder> <scratch folder>
# In each case the pad walks to the right in a level for five seconds. The
# picture then has scrolled, against that of a game with no pad. About half a
# minute.
prog=$1 data=$2 out=$3
failed=0
mkdir -p "$out"
# Escape ends the title; Enter starts the game from the menu.
press='14000 pad 8192\n19000 pad 0\n20000 shot\n20600 end\n'

run() {  # name, devices
    printf "$2$press" | cat - "$out/start.txt" | sort -n > "$out/$1.txt"
    rm -rf "${out:?}/$1"
    "$prog" "$data" "$out/$1" 30 "$out/$1.txt" -- -f levels/level02.spe > "$out/$1.log" 2>&1 &
}
check() {  # name, yes or no: does the pad work
    got=no
    differs=$(cmp -l "$out/none/shot000.ppm" "$out/$1/shot000.ppm" | wc -l)
    [ "$differs" -gt 60000 ] && got=yes  # of 192000
    if [ $got = "$2" ]; then echo "ok      $1: pad works: $got ($differs)"; else echo "FAILED  $1: pad works: $got ($differs)"; failed=1; fi
}

printf '1000 key 41\n4000 key 40\n4500 key 40\n' > "$out/start.txt"
run none ''
run stadia_first '1000 plug stadia\n'
run stadia_later '8000 plug stadia\n'
run stadia_again '4000 plug stadia\n6000 unplug stadia\n10000 plug stadia\n'
run ds4_later '8000 plug ds4\n'
run xbox_hid_later '8000 plug xbox\n'
run xinput_later '8000 plug xinput\n'
run mouse_then_pad '4000 plug mouse\n8000 unplug mouse\n10000 plug stadia\n'
run mouse_stays '4000 plug mouse\n5000 plug stadia\n'
run mouse_leaves '4000 plug mouse\n5000 plug stadia\n12000 unplug mouse\n'
wait
for name in stadia_first stadia_later stadia_again ds4_later xbox_hid_later mouse_then_pad mouse_stays mouse_leaves; do
    check $name yes
done
check xinput_later no  # the kit's driver knows only the HID class
exit $failed
