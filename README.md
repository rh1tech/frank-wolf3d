<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# FRANK Wolf3D

Wolfenstein 3D and Spear of Destiny for the Raspberry Pi Pico 2 (RP2350), with HDMI, VGA or composite output, SD card, PS/2 or USB keyboard and mouse, gamepads and OPL music.

A welcome screen (WOLF3D over a walk through a castle), then a 640x480 list of the games on the card, each with its own title screen read from its files. Settings (F12, or the pad's Back) and a menu over the paused game are in the same look.

## Screenshots

| Welcome screen | Game list | Paused game |
|:---:|:---:|:---:|
| ![Welcome screen](screenshots/welcome.png) | ![Game list](screenshots/games.png) | ![Paused game](screenshots/paused.png) |
| **In the game** | **Settings** | |
| ![In the game](screenshots/game.png) | ![Settings](screenshots/settings.png) | |

## Supported Games

One image plays all of them; what is on the card is found by its files.

| Game | Files |
|------|-------|
| **Wolfenstein 3D**, full, 1.1 to 1.4 (Apogee, GT, id, Activision) | `.WL6` |
| **Wolfenstein 3D**, three episodes | `.WL3` |
| **Wolfenstein 3D**, shareware, 1.0 to 1.4 | `.WL1` |
| **Spear of Destiny** | `.SOD` or `.SD1` |
| **Return to Danger**, **Ultimate Challenge** (mission disks 2 and 3) | `.SD2`, `.SD3` |
| **Spear of Destiny**, demo | `.SDM` |

Tested so far: the full Wolfenstein 3D 1.1, on the FRANK M2 with HDMI. The other games use the engine's own support for them, and the other boards' firmwares are built, not tried.

## Supported Boards

The firmware is built on [frank-sdk](https://github.com/rh1tech/frank-sdk), and runs on every board it supports that has a picture output:

| ID | Board | Video | Sound | Keyboard / mouse / pad |
|----|-------|-------|-------|------------------------|
| M1 | Murmulator 1.x pinout (FRANK M1, M1P2) | HDMI (PIO), VGA (PIO) | I2S DAC, PWM, HDMI | USB, PS/2 |
| M2 | [FRANK](https://rh1.tech/projects/frank?area=about) M2 / [Murmulator](https://murmulator.ru) 2.0 pinout | HDMI, VGA (HSTX or PIO), composite | I2S DAC, PWM, HDMI | USB, PS/2, NES/SNES |
| NA | FRANK Next rev A (1.xx) | HDMI | TLV320 codec, HDMI | USB (on-board hub) |
| NB | FRANK Next rev B (2.xx), not tested | HDMI | TLV320 codec, HDMI | USB (on-board hub) |
| FZ | FRANK Z0 | HDMI | TLV320 codec (speaker or jack), PCM5122 HAT, HDMI | USB (PIO-USB) |
| FN | FRANK Nano | HDMI | HDMI | USB (PIO-USB) |
| Z0 | [Waveshare RP2350-PiZero](https://www.waveshare.com/rp2350-pizero.htm) | HDMI (PIO) | I2S DAC module, PCM5122 HAT, PWM, HDMI | USB (PIO-USB socket), PS/2, NES/SNES |
| OP | [Olimex PICO-PC](https://www.olimex.com/Products/MicroPython/PICO/PICO-PC/) with a Pico 2 | HDMI, VGA (HSTX or PIO) | PWM, HDMI | USB, PS/2, NES/SNES |
| AF | [Adafruit Fruit Jam](https://www.adafruit.com/product/6200) | HDMI | TLV320 codec, HDMI | USB (PIO-USB) |
| OL | [Olimex RP2350pc](https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/) | HDMI | ES8311 codec, HDMI | USB (on-board hub) |
| PB | FRANK PGA rev B (2.00): a PGA2350 on the M2 pinout | HDMI, VGA (HSTX or PIO), one-pin composite (NTSC) | I2S DAC | USB, PS/2 |

The pins of each board are in frank-sdk's board pages: [docs/boards](https://github.com/rh1tech/frank-sdk/tree/main/docs/boards).

The Core 2 (C2) is an experimental board and is not supported.

## Features

- The engine is [intenseflow](https://github.com/fabiangreffrath/intenseflow), a current Wolf4SDL, with its drawing rewritten for the RP2350: the picture, the drawing code and the textures in use are in SRAM ([what changed](src/wolf3d/PATCHES.md))
- 60 frames a second, the display's limit, at 504 and at 378 MHz: a frame takes about 1 ms (1.5 to 1.8 ms at 378)
- 320x200 in the middle of a 640x480 signal, or stretched over the full height as a VGA monitor showed it
- Digitized sounds (8 at once), AdLib and PC speaker effects, and the OPL2 music, mixed on the second core
- Sound through HDMI, an I2S DAC, PWM, the board's codec or a PCM5122 DAC HAT, switchable while a game runs
- USB gamepads (XInput, DualShock 4, DualSense, generic HID) with analog sticks, NES and SNES pads
- Keys, mouse and pad buttons can all be changed in F12
- CRT effect (scanlines or an aperture grille) on the HSTX HDMI boards
- A clock that fails to start goes back to the safe ones by itself

## Hardware Requirements

- One of the boards above, or a Raspberry Pi Pico 2 (RP2350) wired as one of them
- **8MB QSPI PSRAM** (mandatory)
- **SD card**
- **PS/2 or USB keyboard**, or a gamepad

### PSRAM Options

FRANK Wolf3D requires 8MB PSRAM to run. You can obtain PSRAM-equipped hardware in several ways:

1. **Solder a PSRAM chip** on top of the Flash chip on a Pico 2 clone (SOP-8 flash chips are only available on clones, not the original Pico 2)
2. **Build a [Nyx 2](https://rh1.tech/projects/nyx?area=nyx2)** -- a DIY RP2350 board with integrated PSRAM
3. **Purchase a [Pimoroni Pico Plus 2](https://shop.pimoroni.com/products/pimoroni-pico-plus-2?variant=42092668289107)** -- a ready-made Pico 2 with 8MB PSRAM
4. **Use a board with PSRAM on it**: FRANK Next, Z0 and Nano, Waveshare RP2350-PiZero, Fruit Jam, Olimex RP2350pc

On M1 and M2 the PSRAM chip-select pin is found from the chip package: GPIO47 on an RP2350B, GPIO19 (M1) or GPIO8 (M2) on an RP2350A.

## Firmware Files

`<board>_frank-wolf3d_<version>.uf2` is the board's default output (HDMI), `<board>_frank-wolf3d-<output>_<version>.uf2` another one: `vga` (HSTX: M2, PB, OP), `vgapio` (PIO: M1, M2, PB, OP), `composite` (M2), `cvbs` (one pin: PB).

The HDMI image is plain DVI until Settings > Sound > Output is HDMI. Del held at power-on goes back to DVI and the default clocks.

### Clocks

504 / 126 / 126 MHz (CPU / PSRAM / flash) by default; 378 MHz can be chosen in Settings > System. HDMI through PIO (M1, Z0) and composite are 504 only (`cvbs`: 501). The image starts at the safe clocks (378 / 66 / 66, or 504 / 66 / 66 where 378 has no picture) and comes back to them when a start hangs.

## SD Card Setup

1. Format an SD card as FAT32
2. Copy the game's files (`VSWAP`, `GAMEMAPS`, `MAPHEAD`, `VGAGRAPH`, `VGAHEAD`, `VGADICT`, `AUDIOT`, `AUDIOHED`) into a `wolf3d` folder. Different games can share it. `/sod` and `/spear` are searched too

Saves, high scores and each game's settings are in `/wolf3d` (`savegam?.*`, `frank.*`). The board's settings are in `/frank-wolf3d.ini`:

| Key | Values | Meaning |
|-----|--------|---------|
| `cpu_mhz` | 378, 504 (default) | CPU clock |
| `psram_mhz`, `flash_mhz` | 66, 84, 100, 126 (default), 168 | Memory clocks at most (the board's top) |
| `shift_x`, `shift_y` | -32..32 | Picture shift |
| `stretch` | 0, 1 | The game over the full height |
| `show_fps` | 0, 1 | Frames a second |
| `keyboard` | 0 US, 1 UK, 2 German, 3 French | Keyboard layout |
| `autostart` | `wl6`, `wl1`, `sod` ..., or empty | Game to start at boot |
| `audio` | `auto`, `hdmi`, `speaker`, `headphones`, `hat` | Sound output |
| `fx_volume`, `music_volume` | 0..10 | Volumes |
| `tv` | `pal`, `ntsc` | Composite TV system |
| `crt`, `crt_strength` | `off`, `scanlines`, `grille`; 0..10 | The CRT effect |
| `dead_zone`, `swap_sticks` | 0..50 (%); 0, 1 | The pad's sticks |
| `welcome` | 0, 1 | The welcome screen at boot |

## Controls

| Key | Action |
|-----|--------|
| Arrows, W / S | Move, turn |
| , / . | Strafe left / right |
| Ctrl | Fire |
| Space | Open |
| Left Shift | Run |
| Alt | Strafe on |
| 1-4, [ / ] | Weapons |
| Esc | Game menu |
| F2, F3 / F8, F9 | Save, load / quick save, quick load |
| Pause | Pause |
| **F12** | Menu over the game, Settings |

- Mouse: turns and walks; left button fires, right strafes, middle opens
- USB pad: left stick moves and strafes, right stick turns, D-pad moves; RT fire, A open, LT run, X strafe, LB / RB weapons, Start menu, Back Settings
- NES / SNES pad: D-pad moves; Start menu, Select Settings

## Building

Needs the [Pico SDK](https://github.com/raspberrypi/pico-sdk) (2.0+, `PICO_SDK_PATH`) and the ARM GCC toolchain.

```bash
git clone --recursive https://github.com/rh1tech/frank-wolf3d.git
cd frank-wolf3d
./build.sh M2                              # HDMI, into ./build
./build.sh M2 -DFRANK_VIDEO_OUT=vga        # another output
./release.sh 2.00                          # every board and output, into release/
```

| Option | Description |
|--------|-------------|
| `-DFRANK_BOARD=M2` | M1 M2 NA NB FZ FN Z0 OP AF OL PB |
| `-DFRANK_VIDEO_OUT=hdmi` | `hdmi`, `vga`, `composite` or `cvbs`, where the board has it |
| `-DFRANK_VGA_BACKEND=hstx` | VGA through `hstx` or `pio` |
| `-DFRANK_CONSOLE=usb` | Development: the native USB is a serial console (`~BOOT~` reboots into BOOTSEL) |
| `-DWOLF_BENCH=1` | Development: frames a second and the time each takes, on the console |

`tools/host_render.sh` draws the menus and `tools/host_game.sh` runs the game on the desktop, both to PNGs.

Flashing: hold BOOTSEL while powering up, then copy the UF2 to the `RP2350` drive or `picotool load -v -x FILE.uf2`.

## License

GNU General Public License v2 or later. See [LICENSE](LICENSE).

- Wolfenstein 3D by id Software (John Carmack, John Romero, Tom Hall, Adrian Carmack and others)
- [intenseflow](https://github.com/fabiangreffrath/intenseflow) by Fabian Greffrath, from Wolf4SDL by Moritz Kroll and its contributors: `src/wolf3d`, under the GPL or id's licence
- [EMU8950](https://github.com/digital-sound-antiques/emu8950) by Mitsutaka Okazaki (MIT), with Graham Sanderson's changes from [rp2040-doom](https://github.com/kilograham/rp2040-doom)
- [frank-sdk](https://github.com/rh1tech/frank-sdk) (MIT): board support, video, audio, input and storage, with their own credits
- [Inter](https://rsms.me/inter/) by Rasmus Andersson (OFL, `fonts/OFL.txt`)

The games' data files are not included.

## Author

Mikhail Matveev <xtreme@rh1.tech>
