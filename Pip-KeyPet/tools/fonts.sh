#!/bin/bash
# Regenerates the theme fonts from assets/fonts (Fontsource woff subsets, OFL) with lv_font_conv.
set -e
cd "$(dirname "$0")/.."
F=assets/fonts
FA=third_party/lvgl/scripts/built_in_font/FontAwesome5-Solid+Brands+Regular.woff
ICONS=0xf04b,0xf04c,0xf021,0xf067,0xf068,0xf00c,0xf00d,0xf004
LATIN=0x20-0x7E,0xA0-0xFF,0x2010-0x2027,0x2030-0x203A,0x20AC,0x2122,0x2191,0x2193,0x2212
CYR=0x400-0x45F,0x490-0x491,0x2116
conv() { npx -y lv_font_conv@1.5.3 --no-compress --no-prefilter --bpp 4 --format lvgl --lv-include lvgl.h "$@"; }
text() {
  conv --size $2 --font $F/$3-latin-$4.woff -r $LATIN --font $F/$3-cyrillic-$4.woff -r $CYR --font $FA -r $ICONS \
       --lv-font-name $1 -o ui/fonts/$1.c
}
title() { conv --size $2 --font $F/$3-latin-$4.woff -r 0x20-0x5F,0xAB,0xBB,0x2013,0x2014,0x2026 --font $F/$3-cyrillic-$4.woff -r 0x401,0x410-0x42F --lv-font-name $1 -o ui/fonts/$1.c; }
text font_instr_20 20 jetbrains-mono 400
text font_instr_28 28 jetbrains-mono 700
title font_instr_40 40 jetbrains-mono 700
