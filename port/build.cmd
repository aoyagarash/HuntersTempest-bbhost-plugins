@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Copyright (C) 2026 Aoyagarash
rem
rem Builds the Hunter's Tempest port DLL:
rem   version.dll  (release build; the one in the Hunter's Tempest 2.0.0 BBPort beta package)
rem The same source also holds the shadPS4 v0.21.0 and Lantern Engine modes. The version.dll of the Hunter's Tempest 2.0.0
rem shadPS4 and Lantern Engine packages is built from commit 7a3cd78 of this folder.
rem
rem Run it from an "x64 Native Tools Command Prompt for VS 2022" (or newer); cl, link and rc must be on PATH.
rem   build.cmd <Vulkan-Headers include folder> [output folder]
rem The Vulkan-Headers include folder is the "include" folder of https://github.com/KhronosGroup/Vulkan-Headers
rem (tag v1.4.357); it must contain vulkan\vulkan.h. The output folder defaults to "out" next to this file;
rem objects go to <output folder>\obj.
rem The compiler, linker and rc options, the source lists and the link order are those of the released build;
rem keep them as they are if the output has to match the released version.dll byte for byte.
setlocal
if "%~1"=="" (echo usage: build.cmd ^<Vulkan-Headers include folder^> [output folder] & exit /b 9)
if not exist "%~1\vulkan\vulkan.h" (echo not found: %~1\vulkan\vulkan.h & exit /b 9)
where cl >nul 2>&1 || (echo cl.exe not found: run this from an x64 Native Tools Command Prompt & exit /b 1)
set VK=%~f1
set OUT=%~f2
if "%~2"=="" set OUT=%~dp0out
set O=%OUT%\obj
pushd "%~dp0"
for %%D in ("%OUT%" "%O%\ht" "%O%\ew" "%O%\prod") do if not exist %%D mkdir %%D
set C=src\core
set HSRC=src\ht\ht_gw_auto.c src\ht\ht_gw_extra.c src\ht\ht_gw_ib.c src\ht\ht_gw_puddle.c src\ht\ht_gw_rain.c src\ht\ht_gw_ramp.c src\ht\ht_gw_seam.c src\ht\ht_gw_sheen.c src\ht\ht_gw_shelter.c src\ht\ht_gw_wall.c src\ht\ht_gw_warp.c src\ht\ht_gw_wb.c
set ESRC=src\ew\ht_ew_area.c src\ew\ht_ew_dry.c src\ew\ht_ew_player.c src\ew\ht_ew_seam.c
set CSRC=%C%\htwet_top.c %C%\htwet_stats.c %C%\htwet_spv.c %C%\htwet_log.c %C%\htwet_game.c %C%\htwet_patch.c %C%\htwet_wet.c %C%\htwet_ui.c %C%\htwet_shelter.c %C%\htwet_epatch.c %C%\htwet_enemy.c %C%\htwet_h1.c %C%\htwet_ib.c %C%\htwet_pcache.c %C%\htwet_pcopy.c %C%\htwet_async.c %C%\htwet_notice.c %C%\htwet_wload.c %C%\htwet_vmark.c %C%\htwet_dry.c %C%\htwet_chr.c %C%\htwet_lantern.c %C%\htwet_rainsw.c %C%\htw_geometry.c %C%\htw_controls.c %C%\ht20_b2.c %C%\ht20_frame.c %C%\htwet_cbofs.c %C%\htwet_interp.c %C%\htwet_prew.c %C%\htwet_slkind.c %C%\htwet_pomrev.c %C%\htwet_cldist.c %C%\htwet_toast.c %C%\htwet_bbp.c
set COMMON=/nologo /Brepro /O2 /W3 /MT /utf-8 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS
set CF=/nologo /Brepro /O2 /W4 /WX /MT /utf-8 /DNDEBUG /DHT20_RELEASE /I"%VK%" /I"%C%"
cl %COMMON% /c %HSRC% /Fo"%O%\ht\\" || (popd & exit /b 2)
cl %COMMON% /c %ESRC% /Fo"%O%\ew\\" || (popd & exit /b 2)
cl %CF% /c %CSRC% src\proxy\version_proxy.c /Fo"%O%\prod\\" || (popd & exit /b 2)
cl %CF% /EHsc /std:c++17 /wd4351 /wd4100 /c %C%\ht_disk.cpp /Fo"%O%\prod\ht_disk.obj" || (popd & exit /b 2)
rc /nologo /dHT20_RELEASE /I"%C%" /fo"%O%\prod\version.res" resource\htwet_version.rc || (popd & exit /b 5)
rem Link order: the objects of src\core and src\proxy, then src\ht, then src\ew, each group in NTFS name order.
set P=prod\ht20_b2.obj prod\ht20_frame.obj prod\htwet_async.obj prod\htwet_bbp.obj prod\htwet_cbofs.obj prod\htwet_chr.obj prod\htwet_cldist.obj prod\htwet_dry.obj prod\htwet_enemy.obj prod\htwet_epatch.obj prod\htwet_game.obj prod\htwet_h1.obj prod\htwet_ib.obj prod\htwet_interp.obj prod\htwet_lantern.obj prod\htwet_log.obj prod\htwet_notice.obj prod\htwet_patch.obj prod\htwet_pcache.obj prod\htwet_pcopy.obj prod\htwet_pomrev.obj prod\htwet_prew.obj prod\htwet_rainsw.obj prod\htwet_shelter.obj prod\htwet_slkind.obj prod\htwet_spv.obj prod\htwet_stats.obj prod\htwet_toast.obj prod\htwet_top.obj prod\htwet_ui.obj prod\htwet_vmark.obj prod\htwet_wet.obj prod\htwet_wload.obj prod\htw_controls.obj prod\htw_geometry.obj prod\ht_disk.obj prod\version_proxy.obj
set H=ht\ht_gw_auto.obj ht\ht_gw_extra.obj ht\ht_gw_ib.obj ht\ht_gw_puddle.obj ht\ht_gw_rain.obj ht\ht_gw_ramp.obj ht\ht_gw_seam.obj ht\ht_gw_sheen.obj ht\ht_gw_shelter.obj ht\ht_gw_wall.obj ht\ht_gw_warp.obj ht\ht_gw_wb.obj
set E=ew\ht_ew_area.obj ew\ht_ew_dry.obj ew\ht_ew_player.obj ew\ht_ew_seam.obj
pushd "%O%"
link /nologo /Brepro /DLL /INCREMENTAL:NO /OPT:REF /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT kernel32.lib %P% %H% %E% prod\version.res /OUT:"%OUT%\version.dll" /IMPLIB:prod\version.lib || (popd & popd & exit /b 3)
popd
popd
echo built: %OUT%\version.dll
exit /b 0
