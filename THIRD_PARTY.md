# Third-party parts

| Part | Where | Licence | Notes |
| --- | --- | --- | --- |
| bbhost plugin API header `bbhost_plugin.h` (plugin API version 29) | `third_party/bbhost/include/` (included, unchanged) | GPL-3.0-or-later, with bbhost's additional permission under GPL-3.0 section 7 ([third_party/bbhost/LICENSE-EXCEPTION](third_party/bbhost/LICENSE-EXCEPTION)) | Copyright the bbhost authors. From the bbhost source tree. The full GPL-3.0 text is [LICENSE](LICENSE). |
| Vulkan-Headers v1.4.357 (The Khronos Group) | not included - get it from <https://github.com/KhronosGroup/Vulkan-Headers> | Apache-2.0 OR MIT | Only `vulkan/vulkan.h` and the headers it includes, for types and constants. |
| DirectX Shader Compiler interfaces | not included | - | `src/cache/ht_dxcmemo.cpp` declares the few COM interfaces and GUIDs it needs for interoperability with `dxcompiler.dll` itself; no DXC header or library is used. |
| Microsoft C runtime and Windows SDK | not included | Visual Studio / Windows SDK terms | The DLLs link the static C runtime (`/MT`) and call `kernel32` only - system libraries in the sense of GPL-3.0 section 1. |

## The port (`port/`)

| Part | Where | Licence | Notes |
| --- | --- | --- | --- |
| bbhost `plugins.cpp`: the character list (`api_chr_list` / `fill_chr`) | `port/src/core/htwet_chr.c` and `port/src/core/htwet_chr.h` (a C port of that part) | GPL-3.0-or-later | Copyright the bbhost authors. The port walks the game's character list in bbhost's order and with bbhost's checks, using its own memory reads. |
| bbhost plugin API: the `BbChr` layout | `port/src/ew/bbhost_plugin.h` (a short stand-in that declares only `BbChr`; it is not bbhost's header, which the port does not use) | GPL-3.0-or-later, with bbhost's additional permission under GPL-3.0 section 7 ([third_party/bbhost/LICENSE-EXCEPTION](third_party/bbhost/LICENSE-EXCEPTION)) | Copyright the bbhost authors. The same layout as `BbChr` in `third_party/bbhost/include/bbhost_plugin.h`, so the enemy-plugin code in `port/src/ew` builds unchanged. |
| Vulkan-Headers v1.4.357 (The Khronos Group) | not included - get it from <https://github.com/KhronosGroup/Vulkan-Headers> | Apache-2.0 OR MIT | Only `vulkan/vulkan.h` and the headers it includes, for types and constants. The port does not link `vulkan-1.lib`. |
| NVIDIA Streamline | not included | - | The port only recognises Streamline's `sl.interposer.dll` by its file name and version resource (Lantern Engine with DLSS frame generation); no Streamline code or header is used. |
| shadPS4 and Lantern Engine | not included | - | The port recognises the SPIR-V shader forms these emulators emit; its comments cite their source files for those forms. No code from either is included. |
| Microsoft C runtime and Windows SDK | not included | Visual Studio / Windows SDK terms | `version.dll` links the static C runtime (`/MT`) and imports `kernel32` only - system libraries in the sense of GPL-3.0 section 1. |

Everything else in this repository is Copyright (C) 2026 Aoyagarash, GPL-3.0-or-later.
