# Hunter's Tempest - bbhost plugins

Source code of the two bbhost plugins that are part of **Hunter's Tempest 2.0.0** by Aoyagarash,
a weather mod for Bloodborne:

| DLL | What it does |
| --- | --- |
| `hunters_tempest_wet.dll` | Wet ground: film, puddles, walls, ripples and sheen on the game's ground shaders, driven by the mod's rain. |
| `hunters_tempest_wet_enemy.dll` | Wet enemies and objects: the same wetness on character and object shaders. |

Both plugins also carry a shared shader cache (`src/cache`): it keeps the plugins' shader-data buffer
addresses stable between launches and stores the compiled modules of the plugins' own shader texts.

This repository holds only the plugin source. The mod itself, its install instructions and the
player-facing documentation are on the mod's Nexus Mods page. No game files are included.

## Layout

```
build.cmd                       build script (MSVC)
src/ground/                     hunters_tempest_wet.dll
src/enemy/                      hunters_tempest_wet_enemy.dll
src/cache/                      shader cache, compiled into both DLLs
src/rc/                         version resources
third_party/bbhost/include/     bbhost plugin API header (GPL-3.0-or-later, unchanged)
tools/hlsl_to_inc.py            regenerates the two HLSL .inc files from their .hlsl sources
```

Some headers and `.inc` files are generated tables (shader lists, box lists, HLSL text as C string
literals). They are kept as sources; the build does not regenerate them. The HLSL text of
`ht_gw_leaf_fn.inc` and `geometry_text.inc` is edited in `ht_gw_leaf_fn.hlsl` and `geometry.hlsl`;
`python tools/hlsl_to_inc.py` writes the two `.inc` files from them.

## Building

Requirements:

- Windows x64 and Visual Studio 2022 or newer with the "Desktop development with C++" workload
  (MSVC, the Windows SDK and `rc.exe`).
- Vulkan-Headers **v1.4.357** from <https://github.com/KhronosGroup/Vulkan-Headers> (headers only; the
  plugins call Vulkan through bbhost and do not link `vulkan-1.lib`).

Open an **x64 Native Tools Command Prompt for VS 2022** (or the VS 2026 one) and run:

```
cd path\to\HuntersTempest-bbhost-plugins
.\build.cmd C:\path\to\Vulkan-Headers-1.4.357\include
```

The two DLLs are written to `out\` (pass a second argument for another output folder).
The flags are `/std:c17` (`/std:c++17` for `ht_dxcmemo.cpp`), `/O2 /W4 /WX /MT /utf-8 /DNDEBUG /Brepro`.

The released DLLs were built with MSVC 19.51.36256 (Visual Studio 2026). Other compiler versions build
working DLLs, but their bytes differ. With the same compiler the code is the same wherever the tree is
built, but a few bytes still depend on the folder: MSVC names the anonymous namespace of
`src/cache/ht_dxcmemo.cpp` after the source file's path, which shows in seven RTTI type names (and so in
the `/Brepro` hash and time stamp).

To install a build, copy the two DLLs into bbhost's `plugins` folder in place of the ones from the
mod's package; the plugins also need the mod's data files from that package.

## Licence

Copyright (C) 2026 Aoyagarash.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU
General Public License as published by the Free Software Foundation, either version 3 of the License,
or (at your option) any later version. See [LICENSE](LICENSE).

The plugins are built against the bbhost plugin API, which is licensed under the GNU GPL version 3 or
later; see [THIRD_PARTY.md](THIRD_PARTY.md) for the third-party parts.
