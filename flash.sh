#!/bin/bash
# flash.sh: load ./build's image (build.sh) with picotool, the board in BOOTSEL
picotool load ./build/*_wolf3d_*.uf2 -f && picotool reboot
