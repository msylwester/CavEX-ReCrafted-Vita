# PS Vita build (experimental)

The Vita build uses the PC code paths with a small platform layer in
`source/platform/vita/`. OpenGL calls go to
[vitaGL](https://github.com/Rinnegatamante/vitaGL).

**Status:** in the Vita3K emulator, with drawing switched off, it starts,
creates a world, walks around in it and saves. Its graphics and speed have not
been confirmed, and neither has a run on a console.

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
- **View distance:** the Wii's 5 chunks, not the PC's 10.
- **Vertices** are padded so that every float is 4-byte aligned.
- **Shaders** are Cg copies in `source/platform/vita/shaders.h`. Change them
  together with `resources/*.shader`.
- **Not there yet:** analog walking speed, the untinted colour of the holiday
  leaf lights, and any performance tuning. Multiplayer is untested.
