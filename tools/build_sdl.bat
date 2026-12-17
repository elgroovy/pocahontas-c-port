@echo off
rem Builds the SDL2 front end: build\pocahontas.exe (+ SDL2.dll)
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
if not exist gen\rom.bin python tools\extract_rom.py
if not exist gen\rom.bin ( echo ROM data missing - see README ^(tools\extract_rom.py^) & exit /b 1 )
if not exist build mkdir build
set SDL=third_party\SDL2-2.32.8
call tools\game_sources.bat
set GAME=%GAME_SRC% src\game\core\core.c
cl /nologo /O2 /W3 /std:c11 /D_CRT_SECURE_NO_WARNINGS /Isrc\game /I%SDL%\include /Fo:build\ /Fe:build\pocahontas.exe src\platform\sdl_main.c %GAME% src\audio\audio.c src\audio\audio_driver.c src\audio\audio_synth.c src\vdp\vdp.c /link /LIBPATH:%SDL%\lib\x64 SDL2.lib /SUBSYSTEM:CONSOLE
copy /y %SDL%\lib\x64\SDL2.dll build\SDL2.dll >nul
