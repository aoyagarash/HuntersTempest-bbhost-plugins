# Hunter's Tempest - bbhost plugins

Source code of the two bbhost plugins that are part of **Hunter's Tempest 2.0.0** by Aoyagarash,
a weather mod for Bloodborne:

| DLL | What it does |
| --- | --- |
| `hunters_tempest_wet.dll` | Wet ground: film, puddles, walls, ripples and sheen on the game's ground shaders, driven by the mod's rain. |
| `hunters_tempest_wet_enemy.dll` | Wet enemies and objects: the same wetness on character and object shaders. |

Both plugins also carry a shared shader cache (`src/cache`): it keeps the plugins' shader-data buffer
addresses stable between launches and stores the compiled modules of the plugins' own shader texts.

The `port/` folder holds the source of the mod's third DLL, `version.dll`, which brings the same wet
ground and wet enemies to **shadPS4 v0.21.0** and **Lantern Engine** (see
[Port for shadPS4 and Lantern Engine](#port-for-shadps4-and-lantern-engine)). The current `port/` also
covers **BBPort** (beta); that section lists which commit of `port/` builds which released `version.dll`.

This repository holds only the plugin and port source. The mod itself, its install instructions and the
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
port/                           version.dll for shadPS4 v0.21.0, Lantern Engine and BBPort (its own build.cmd)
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

## Port for shadPS4 and Lantern Engine

`port/` holds the source of `version.dll`, the Hunter's Tempest 2.0.0 DLL for **shadPS4 v0.21.0** and
**Lantern Engine**. It stands in for the system's `version.dll` (its 17 functions are forwarded to the
system DLL), sits at the top of the emulator's Vulkan calls and adds the wet ground and the wet enemies
and objects to the emulator's own SPIR-V shaders. It also has a small settings window and on-screen notices.

The current `port/` also has a mode for **BBPort** (beta, made for BBPort 1.9.8.6): the same DLL
recognises BBPort's `bb-probe.exe` and the SPIR-V shader forms BBPort emits, its object-motion forms
included (`port/src/core/htwet_bbp.c`, `htwet_bbp.h`, `htwet_bbpm.inc`). The shadPS4 and Lantern Engine
modes are still in that source.

Which commit of `port/` builds which released `version.dll`:

| Released `version.dll` | File description, size | Commit of `port/` |
| --- | --- | --- |
| Hunter's Tempest 2.0.0 for shadPS4 and for Lantern Engine (the same DLL in both packages) | "Hunter's Tempest for shadPS4 and Lantern", 6,920,192 bytes | `7a3cd78` ("Hunter's Tempest 2.0.0 port: source of version.dll") |
| Hunter's Tempest 2.0.0 for BBPort (beta) | "Hunter's Tempest for BBPort", 6,950,400 bytes | the commit that adds `port/src/core/htwet_bbp.c` (the first commit after `7a3cd78`) |

To build the shadPS4 / Lantern Engine DLL, check out `7a3cd78` first (`git checkout 7a3cd78`) and build
`port/` as described below.

```
port/build.cmd                  build script (MSVC)
port/src/core/                  the port: Vulkan hooks, SPIR-V patchers, game-state reads, settings window
port/src/ht/                    ground-wet code taken from the ground plugin (rain, ramps, puddles, shelter, boxes)
port/src/ew/                    enemy-wet code taken from the enemy plugin; bbhost_plugin.h there is a short
                                stand-in that declares only BbChr, not bbhost's header
port/src/common/                INI reader and writer
port/src/proxy/                 the version.dll proxy: export forwarders, DllMain
port/resource/                  version resource
```

As in the plugins, some headers and `.inc` files are generated tables (relocatable SPIR-V templates of
the wet shader code in `htwet_tmpl.h`, `htwet_tmpl_wb.h` and `htwet_etmpl.h`, hash and box lists). They
are kept as sources; the build does not regenerate them.

Building needs the same tools and Vulkan-Headers v1.4.357 as the plugins. In an **x64 Native Tools
Command Prompt for VS 2022** (or the VS 2026 one) run:

```
cd path\to\HuntersTempest-bbhost-plugins\port
.\build.cmd C:\path\to\Vulkan-Headers-1.4.357\include
```

`version.dll` is written to `port\out\` (pass a second argument for another output folder). The flags
are `/O2 /W4 /WX /MT /utf-8 /DNDEBUG /DHT20_RELEASE /Brepro` (`src/ht` and `src/ew`:
`/O2 /W3 /MT /utf-8 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /Brepro`; `ht_disk.cpp` adds `/EHsc /std:c++17`).
The DLL imports `kernel32` only; it does not link `vulkan-1.lib`.

Built with MSVC 19.51.36256 (Visual Studio 2026), the output is byte for byte the released
`version.dll` of that commit (see the table above), wherever the tree is built. `build.cmd` keeps the
released build's options, source lists and link order for that; other compiler versions build a working
DLL whose bytes differ.

To install a build, put it in place of the `version.dll` from the mod's package; the port also needs
the mod's data files from that package.

## Licence

Copyright (C) 2026 Aoyagarash.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU
General Public License as published by the Free Software Foundation, either version 3 of the License,
or (at your option) any later version. See [LICENSE](LICENSE).

The plugins are built against the bbhost plugin API, which is licensed under the GNU GPL version 3 or
later; see [THIRD_PARTY.md](THIRD_PARTY.md) for the third-party parts.

The port (`port/`) is under the same licence, GPL-3.0-or-later. Its `src/core/htwet_chr.c` and
`src/core/htwet_chr.h` are partly based on bbhost's `plugins.cpp` (GPL-3.0-or-later); see
[THIRD_PARTY.md](THIRD_PARTY.md).
