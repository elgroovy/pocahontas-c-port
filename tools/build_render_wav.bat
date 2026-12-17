@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
if not exist gen\rom.bin python tools\extract_rom.py
if not exist gen\rom.bin ( echo ROM data missing - see README ^(tools\extract_rom.py^) & exit /b 1 )
if not exist build mkdir build
cl /nologo /O2 /W3 /std:c11 /D_CRT_SECURE_NO_WARNINGS /Fo:build\ /Fe:build\render_wav.exe tools\render_wav.c src\audio\audio.c src\audio\audio_driver.c src\audio\audio_synth.c
