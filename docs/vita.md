# PS Vita build (experimental)

The Vita build uses the PC code paths with a small platform layer in
`source/platform/vita/`. OpenGL calls go to
[vitaGL](https://github.com/Rinnegatamante/vitaGL).

**Status:** it runs and is playable in the Vita3K emulator. It has not been run
on a console, so its real speed is not known.

## Install
1. Use a Vita or PS TV that runs homebrew, with unsafe homebrew enabled in
   HENkaku Settings.
2. Make sure `ur0:data/libshacccg.suprx` exists. ShaRKBR33D installs it. The
   game shows a message and stops when it is missing.
3. Copy `CavEX-ReCrafted.vpk` to the console and install it with VitaShell.
4. Start the game. The first start copies about 6 MB to
   `ux0:data/cavex-recrafted/`. Worlds, settings and logs live there too, and
   removing the app does not remove them.

If something goes wrong, `cavex.log` in that folder describes the last start.
After a crash, the newest `psp2core-*` file in
`ux0:data/` helps as well.

## Controls
| Action | Vita |
|---|---|
| Walk | left stick |
| Look | right stick |
| Jump | Cross |
| Sneak (hold) | Circle |
| Break / attack | R |
| Place / use | L |
| Inventory | Triangle |
| Hotbar | D-pad left / right |
| Drop item | D-pad down |
| Chat (online) | D-pad up |
| Pause | Start |
| Debug overlay | Select |

In menus: D-pad or left stick moves, Cross selects, Circle goes back, Square
splits a stack, Select changes tab. Touching a button also selects it.
The buttons are set in `config_vita.json` with the codes from
`source/platform/vita/vita_keys.h`.

## Credits
The button icons on screen are by Nicolae (Xelu) Berbece (@xelubest, Those
Awesome Guys), from "Xelu's FREE Controller & Keyboard Prompts",
<https://thoseawesomeguys.com/prompts/>, CC0 1.0. The boot credits name the
author too. All other credits are in `NOTICE`, which is in the VPK.

## Build
Install [VitaSDK](https://vitasdk.org) with vitaGL and set `VITASDK`, then:

```
cmake -S vita -B build-vita
cmake --build build-vita -j
```

The result is `build-vita/CavEX-ReCrafted.vpk`.

## Test in Vita3K
[Vita3K](https://vita3k.org) runs the VPK. It also needs `libshacccg.suprx`,
in `ur0/data/` of its emulated file system. The game's data folder is
`ux0/data/cavex-recrafted/` there. Speed in the emulator says nothing about the
console.

## How it differs from the PC build
- **Cores:** the main and rendering thread runs on core 0, the world tick on
  core 1, and meshing, disk work and audio on core 2. The fourth core is
  reserved for the system.
- **Render distance:** 8 chunks, which is Beta's Normal. Options > Display has
  4, 6, 8 and 10 (config `render.distance`). A world opens when the nearest 5
  chunks are there.
- **Graphics:** fancy by default, also in Options > Display (config
  `render.fancy_graphics`). Leaves 4 or more chunks away use Beta's solid leaf
  texture and only their outer faces. From there the difference is hard to
  see, and it takes almost half of the triangles out of a forest.
- **Chunk meshes** have 16-byte vertices with integer positions, and all lists
  of a chunk share one buffer, so the visible sides go out in one to three
  draw calls. `DISPLAYLIST_COMPACT` turns this on; a PC build with
  `-DDISPLAYLIST_COMPACT` draws the same way, for comparing pictures.
- **Shaders** are Cg copies in `source/platform/vita/shaders.h`. Change them
  together with `resources/*.shader`.
- **Button icons and words:** `VITA_UI` (`source/console_words.h`) picks the Vita
  button pictures and says "Vita" and "memory card" where the Wii build says
  "Wii" and "SD card". It also hides the hand pointer; the touched or selected
  button lights up. A PC build with `-DVITA_UI` shows the same, for pictures
  of the menus. Files in `vita/assets/` replace those of the same name in
  `assets/`. `vita/button-icons/build_sheet.py` makes the sheet of buttons.
- **Not there yet:** analog walking speed, the untinted colour of the holiday
  leaf lights (the leaves stay plain). Multiplayer is untested.

## Measure speed
Every ten seconds the log has a line like this:

```
[frames] 59.9 fps, 0 pictures shown twice, 3 of 600 late, cpu 7.1 ms (max 15.2), 310 chunk draws, ...
```

`late` counts frames that missed 60 FPS. `cpu` is the main thread's work per
frame, without the wait for the screen. When it is well under 16 ms and frames
are still late, the GPU is the limit: lower the render distance or use fast
graphics.

"Pictures shown twice" are the hitches one can see. A late frame often still
makes its refresh, because a finished one is waiting. The `[slowest]` line splits
the longest frame of those ten seconds.

The `[time]` line after it splits a frame of the main thread by step, in
milliseconds. `wait for gpu` is the time until the screen can be updated again.

`[gpu]` is how long the graphics chip needs for one frame, measured once in 90
frames. Most things are drawn with shaders that give the same picture as the
general one with less work. With `debug.compare_shaders` set to 1 in
`config_vita.json` every other ten seconds use the general shader, to compare.
With 2 they draw leaves and plants chunk by chunk, not after everything solid.

`[stall]` means that the main thread sent no new picture for six seconds, and
names the step it was in. Standby and the home screen do not cause it.

Three things that only help the Wii's single core are off on the Vita: the main
thread's pacing sleeps (`experimental.g9_main_pacing_int`, default 0 here), the
holder records around each lock, and offering more chunks than the mesher can
take. Setting that key to 1 brings back the sleeps and the lock records, to
compare.
