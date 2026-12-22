# The engine: intenseflow, and what frank-wolf3d changes in it

`src/wolf3d` is [intenseflow](https://github.com/fabiangreffrath/intenseflow)
(a Wolf4SDL that finds the game's version by its files: Wolfenstein 3D 1.0 to
1.4, the shareware, Spear of Destiny, its demo and its mission disks), commit
93b9a74b, version 2026.12.14. Licence: `license-gpl.txt` or `license-id.txt`,
as in the original; frank-wolf3d takes it under the GPL.

Not taken over: `id_sd.cpp` (now `../wolf_sound.cpp`), `id_in.cpp`
(`../wolf_input.cpp`), the OPL and the SDL mixer. SDL itself is a header of
types and key names, `../sdl/SDL3/SDL.h`.

| File | Change |
|---|---|
| `wl_draw.cpp` | the wall and sprite columns unrolled, 8 pixels a turn, the same pixels as before (`tools/host_game.sh` compares them); a sprite's posts drawn from its column straight; the frame's code in SRAM |
| `id_pm.cpp` | `PM_GetCached`: the walls and sprites of the last frames in SRAM, 4 KB pages, the least used goes |
| `id_vl.cpp`, `id_vh.cpp` | 320x200, 8 bits, in SRAM; two more pictures there are shown in turn; the fizzle fade on 8 bits |
| `wl_game.cpp`, `wl_play.cpp` | the demos of 1.0 and 1.1: records of four bytes (the last: the tics it took), not of three. The original read them out of step and ran into the walls |
| `wl_play.cpp` | the pad's sticks are analog; more keys bound from the start; F12's changes to the view |
| `wl_main.cpp` | no command line, no SDL; `wolf_engine_run` starts a game, `Quit` goes back to the list |
| `wl_menu.cpp`, `wl_inter.cpp` | the settings and the high scores are saved at once, not on quitting |
| `id_ca.cpp` | an effect still playing is stopped before the effects are freed (loading a game) |
| `datadir.cpp` | the files in `/wolf3d`, `/sod`, `/spear` or the card's root; saves in `/wolf3d` |
| `signon.cpp`, `wl_debug.cpp`, `wl_def.h`, `id_in.h` | tables in flash, screenshots as raw files, fixed arrays instead of `std::unordered_map` |
