# Third-party parts

| Part | Where | Licence | Notes |
| --- | --- | --- | --- |
| bbhost plugin API header `bbhost_plugin.h` (plugin API version 29) | `third_party/bbhost/include/` (included, unchanged) | GPL-3.0-or-later, with bbhost's additional permission under GPL-3.0 section 7 ([third_party/bbhost/LICENSE-EXCEPTION](third_party/bbhost/LICENSE-EXCEPTION)) | Copyright the bbhost authors. From the bbhost source tree. The full GPL-3.0 text is [LICENSE](LICENSE). |
| Vulkan-Headers v1.4.357 (The Khronos Group) | not included - get it from <https://github.com/KhronosGroup/Vulkan-Headers> | Apache-2.0 OR MIT | Only `vulkan/vulkan.h` and the headers it includes, for types and constants. |
| DirectX Shader Compiler interfaces | not included | - | `src/cache/ht_dxcmemo.cpp` declares the few COM interfaces and GUIDs it needs for interoperability with `dxcompiler.dll` itself; no DXC header or library is used. |
| Microsoft C runtime and Windows SDK | not included | Visual Studio / Windows SDK terms | The DLLs link the static C runtime (`/MT`) and call `kernel32` only - system libraries in the sense of GPL-3.0 section 1. |

Everything else in this repository is Copyright (C) 2026 Aoyagarash, GPL-3.0-or-later.
