@echo off
setlocal
set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%P in (`%VSWHERE% -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%P
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>nul || exit /b 1
cd /d "%~dp0"
if not exist build\objects mkdir build\objects
if not exist dist mkdir dist
set FLAGS=/nologo /MP /std:c++20 /O2 /W4 /WX /EHsc /MT /permissive- /DUNICODE /D_UNICODE /DNOMINMAX /Fobuild\objects\
set NAMES=race_pack building_images code_patch crash_guard local_slot_fix building_hook view_hook click_hook unit_hook sound_hook race_choice race_menu_hook statistics_hook saved_races game_data_hook extra_building_hook goods_hook spell_hook priest_spell_hook building_rules_hook combat_hook defence_hook custom_races
set SOURCES=
set OBJECTS=
for %%N in (%NAMES%) do call set SOURCES=%%SOURCES%% plugin\%%N.cpp
for %%N in (%NAMES%) do call set OBJECTS=%%OBJECTS%% build\objects\%%N.obj
cl %FLAGS% /c %SOURCES% plugin\dll_main.cpp tests\hook_test.cpp || exit /b 1
link /nologo /DLL /OUT:dist\CustomRaces.asi /IMPLIB:build\CustomRaces.lib %OBJECTS% build\objects\dll_main.obj || exit /b 1
link /nologo /OUT:build\hook_test.exe %OBJECTS% build\objects\hook_test.obj || exit /b 1
