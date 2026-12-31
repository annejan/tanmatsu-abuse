#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Quick presses in the menu, old presses at the title, and the volume in the
# settings, on the PC:
#   host/test_taps.sh <folder with abhost and abhost_usb> <data folder> <scratch folder>
# The presses go through the badge's own USB code, in one moment, and must do
# what slow ones do. The menu's second button is the difficulty: each press
# takes the next one, and hardness.lsp says which. About half a minute.
set -u
bin=$1 data=$2 out=$3
failed=0
mkdir -p "$out" || exit 2

result() {  # name, what came out, what should
    if [ "$2" = "$3" ]; then echo "ok      $1: $2"; else echo "FAILED  $1: '$2', not '$3'"; failed=1; fi
}

# Escape ends the title. A pad's first report, with nothing down, comes before the test.
menu() {  # name, device, lines
    { printf '1000 key 41\n1000 plug %s\n8000 pad 0\n' "$2"; printf '%b' "$3"; echo '13500 end'; } | sort -s -n > "$out/$1.txt"
    rm -rf "${out:?}/$1"
    "$bin/abhost_usb" "$data" "$out/$1" 30 "$out/$1.txt" > "$out/$1.log" 2>&1
}
burst() { for line in "$@"; do printf '10000 %s\\n' "$line"; done; }
D='pad 2048' A='pad 1' U='pad 0'  # down, the bottom button, nothing
menu none stadia '' &
menu one stadia "10000 $D\n10300 $U\n10600 $A\n10900 $U\n" &
menu slow stadia "10000 $D\n10300 $U\n10600 $A\n10900 $U\n11200 $A\n11500 $U\n" &
menu quick stadia "$(burst "$D" "$U" "$A" "$U" "$A" "$U")" &
menu quick_ds4 ds4 "$(burst "$D" "$U" "$A" "$U" "$A" "$U")" &
menu quick_stick stadia "$(burst 'stick 0 127' 'stick 0 0' "$A" "$U" "$A" "$U")" &
menu quick_keys stadia '10000 down 81\n10000 up 81\n10000 down 40\n10000 up 40\n10000 down 40\n10000 up 40\n' &
menu quick_click stadia "4000 plug mouse\n9000 mouse 0 1\n10000 $D\n10300 $U\n11000 mouse 1 0\n11000 mouse 0 0\n" &
wait
of() { sed -n "s/.*'\([a-z]*\)).*/\1/p" "$out/$1/hardness.lsp" 2> /dev/null; }
result 'no press' "$(of none)" ''
result 'one press' "$(of one)" medium
result 'two slow presses' "$(of slow)" hard
for name in quick quick_ds4 quick_stick quick_keys; do result "$name" "$(of $name)" hard; done
result quick_click "$(of quick_click)" medium

# The title's text goes on at any button. One that was pressed in the fade
# before it, half a second and more ago, must not end it.
title() {  # name, lines
    { printf '%b' "$2"; printf '6000 shot\n7000 end\n'; } > "$out/$1.txt"
    rm -rf "${out:?}/$1"
    ABHOST_FAST=1 "$bin/abhost" "$data" "$out/$1" 30 "$out/$1.txt" > "$out/$1.log" 2>&1
}
title title ''
title title_old '500 pad 1\n560 pad 0\n'
title title_now '5000 pad 1\n5060 pad 0\n'
same() { cmp -s "$out/title/shot000.ppm" "$out/$1/shot000.ppm" && echo stays || echo ends; }
result 'an old press at the title' "$(same title_old)" stays
result 'a press at the title' "$(same title_now)" ends

# settings.txt before, what a script does, the volume of the start (-1: the
# launcher's, 70 on the PC) and settings.txt after the run and one more start.
settings() {  # name, file, lines, volume of the first start, volume of the second, file
    rm -rf "${out:?}/settings" && mkdir "$out/settings"
    [ -z "$2" ] || printf '%b' "$2" > "$out/settings/settings.txt"
    printf '%b9000 end\n' "$3" > "$out/settings.txt"
    printf '1000 end\n' > "$out/again.txt"
    local first second
    first=$(ABHOST_FAST=1 "$bin/abhost" "$data" "$out/settings" 30 "$out/settings.txt" 2>&1 | sed -n 's/^host: volume //p')
    second=$(ABHOST_FAST=1 "$bin/abhost" "$data" "$out/settings" 30 "$out/again.txt" 2>&1 | sed -n 's/^host: volume //p')
    result "volume, $1" "$first $second $(cat "$out/settings/settings.txt" 2> /dev/null | tr "\n" " ")" "$4 $5 $6"
}
old='aim_keys=1\nlarger_view=0\n' f4='6000 key 61\n'
settings 'no file' '' '' -1 -1 ''
settings 'the file of 0.1.0' "$old" "1000 key 41\n$f4" -1 -1 'aim_keys=1 larger_view=1 '
settings 'a volume key' "$old" '3000 volume -5\n' -1 65 'aim_keys=1 larger_view=0 volume=65 '
settings 'a volume key at the very end' "$old" '8900 volume -5\n' -1 65 'aim_keys=1 larger_view=0 volume=65 '
settings 'set in the game' "${old}volume=55\n" "1000 key 41\n$f4" 55 55 'aim_keys=1 larger_view=1 volume=55 '
settings 'silence' "${old}volume=0\n" '' 0 0 'aim_keys=1 larger_view=0 volume=0 '
settings 'the loudest' "${old}volume=95\n" '3000 volume 5\n4000 volume 5\n' 95 100 'aim_keys=1 larger_view=0 volume=100 '
settings 'nonsense' "${old}volume=900\n" '' -1 -1 'aim_keys=1 larger_view=0 volume=900 '
echo "$([ $failed = 0 ] && echo 'all ok' || echo FAILED): $out"
exit $failed
