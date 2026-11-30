@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Copyright (C) 2026 Aoyagarash
rem
rem Builds the two Hunter's Tempest bbhost plugins:
rem   hunters_tempest_wet.dll        (wet ground)
rem   hunters_tempest_wet_enemy.dll  (wet enemies and objects)
rem
rem Run it from an "x64 Native Tools Command Prompt for VS 2022" (or newer); cl, link and rc must be on PATH.
rem   build.cmd <Vulkan-Headers include folder> [output folder]
rem The Vulkan-Headers include folder is the "include" folder of https://github.com/KhronosGroup/Vulkan-Headers
rem (tag v1.4.357); it must contain vulkan\vulkan.h. The output folder defaults to "out" next to this file;
rem objects go to <output folder>\obj.
setlocal
if "%~1"=="" (echo usage: build.cmd ^<Vulkan-Headers include folder^> [output folder] & exit /b 9)
if not exist "%~1\vulkan\vulkan.h" (echo not found: %~1\vulkan\vulkan.h & exit /b 9)
where cl >nul 2>&1 || (echo cl.exe not found: run this from an x64 Native Tools Command Prompt & exit /b 1)
set VK=%~f1
pushd "%~dp0"
set OUT=%~2
if "%OUT%"=="" set OUT=out
set O=%OUT%\obj
for %%D in ("%OUT%" "%O%\g" "%O%\e" "%O%\rc" "%O%\c") do if not exist %%D mkdir %%D
set INC=third_party\bbhost\include
set G=src\ground
set E=src\enemy
set C=src\cache
set GSRC=%G%\ht_geometry_gpu.c %G%\ht_ground_wet_debug.c %G%\ht_gw_auto.c %G%\ht_gw_cover.c %G%\ht_gw_extra.c %G%\ht_gw_ib.c %G%\ht_gw_leaf.c %G%\ht_gw_patch2.c %G%\ht_gw_puddle.c %G%\ht_gw_rain.c %G%\ht_gw_ramp.c %G%\ht_gw_receiver.c %G%\ht_gw_rows.c %G%\ht_gw_seam.c %G%\ht_gw_sheen.c %G%\ht_gw_shelter.c %G%\ht_gw_wall.c %G%\ht_gw_warp.c %G%\ht_gw_wet.c %G%\m35_patch.c %G%\ht_gw_wb.c
set ESRC=%E%\ht_enemy_wet_debug.c %E%\ht_ew_patch.c %E%\ht_ew_area.c %E%\ht_gw_rain.c %E%\ht_ew_player.c %E%\ht_ew_seam.c %E%\ht_ew_ib.c %E%\ht_gw_ib.c %E%\ht_ib64.c %E%\ht_gw_warp.c %E%\ht_ew_dry.c %E%\ht_ew_sh.c %E%\ht_gw_shelter.c %E%\ht_ew_tb.c %E%\m35_patch.c %E%\ht_ew_o30gpu.c %E%\ht_gw_rows.c
set CSRC=%C%\ht_shadercache.c %C%\ht_vkpin.c %C%\ht_hostinfo.c
set CF=/nologo /std:c17 /O2 /W4 /WX /MT /utf-8 /DNDEBUG /Brepro /I"%INC%" /I"%VK%" /I"%C%"
set CXF=/nologo /std:c++17 /O2 /W4 /WX /MT /utf-8 /EHsc /DNDEBUG /Brepro /I"%C%"
set LF=/NOLOGO /INCREMENTAL:NO /OPT:REF /Brepro
rc /nologo /fo "%O%\rc\ht_ground.res" src\rc\ht_ground.rc || (popd & exit /b 5)
rc /nologo /fo "%O%\rc\ht_enemy.res" src\rc\ht_enemy.rc || (popd & exit /b 6)
cl %CXF% /c %C%\ht_dxcmemo.cpp /Fo"%O%\c\ht_dxcmemo.obj" || (popd & exit /b 7)
cl %CF% /I"%G%" /LD %GSRC% %CSRC% "%O%\c\ht_dxcmemo.obj" "%O%\rc\ht_ground.res" /Fo"%O%\g\\" /Fe"%OUT%\hunters_tempest_wet.dll" /link %LF% || (popd & exit /b 2)
cl %CF% /I"%E%" /DHT_EW_E005D /LD %ESRC% %CSRC% "%O%\c\ht_dxcmemo.obj" "%O%\rc\ht_enemy.res" /Fo"%O%\e\\" /Fe"%OUT%\hunters_tempest_wet_enemy.dll" /link %LF% || (popd & exit /b 4)
del /q "%OUT%\*.exp" "%OUT%\*.lib" 2>nul
popd
echo built: %OUT%\hunters_tempest_wet.dll %OUT%\hunters_tempest_wet_enemy.dll
exit /b 0
