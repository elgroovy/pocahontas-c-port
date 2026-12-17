@echo off
rem Sets GAME_SRC to a response file listing every game module (src\game\**\*.c) except core\core.c (which only defines the ROM image globals; tests define their own).
rem A response file because the list is longer than a cmd line may be.
if not exist build mkdir build
break > build\game_sources.rsp
for /r src\game %%f in (*.c) do if /i not "%%~nxf"=="core.c" echo "%%f">> build\game_sources.rsp
set GAME_SRC=@build\game_sources.rsp
