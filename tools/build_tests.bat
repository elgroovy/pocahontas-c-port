@echo off
rem Builds and runs the C unit tests against the ROM-derived reference data (needs gen\ from tools\extract_rom.py)
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
if not exist build mkdir build
set CL_OPTS=/nologo /O2 /W4 /std:c11 /D_CRT_SECURE_NO_WARNINGS /Isrc\game /Fo:build\
cl %CL_OPTS% /Fe:build\test_bhc3.exe tests\test_bhc3.c src\game\assets\bhc3.c || exit /b 1
cl %CL_OPTS% /Fe:build\test_core.exe tests\test_core.c src\game\core\random.c src\game\core\dlist.c src\game\core\pool.c src\game\core\heap.c src\game\core\frame_task.c || exit /b 1
cl %CL_OPTS% /Fe:build\test_gfx.exe tests\test_gfx.c src\game\core\state.c src\game\gfx\palette.c src\game\gfx\vram.c src\game\gfx\dma.c || exit /b 1
cl %CL_OPTS% /Fe:build\test_object.exe tests\test_object.c src\game\object\object.c src\game\core\pool.c src\game\core\heap.c src\game\core\state.c || exit /b 1
cl %CL_OPTS% /Fe:build\test_sprite.exe tests\test_sprite.c src\game\core\state.c src\game\core\pool.c src\game\core\heap.c src\game\gfx\palette.c src\game\gfx\vram.c src\game\gfx\dma.c src\game\gfx\sprite.c src\game\object\object.c src\game\object\anim.c src\game\object\types\sprite_actor.c src\game\object\world.c src\game\core\frame_task.c src\game\core\dlist.c src\game\collision\terrain_segment.c src\game\collision\surface.c src\game\collision\dynamic_box.c src\game\object\actor_group.c src\game\object\script.c || exit /b 1
cl %CL_OPTS% /Fe:build\test_types.exe tests\test_types.c src\game\object\object.c src\game\object\types\timer_trigger.c src\game\object\types\view_region_gate.c src\game\object\types\spawn_group.c src\game\object\types\moving_surface.c src\game\object\types\pad_input_source.c src\game\input\pad.c src\game\object\types\dynamic_box_object.c src\game\collision\surface.c src\game\collision\dynamic_box.c src\game\collision\terrain_segment.c src\game\core\dlist.c src\game\object\actor_group.c src\game\object\script.c src\game\gfx\sprite.c src\game\gfx\dma.c src\game\core\random.c src\game\core\pool.c src\game\core\heap.c src\game\core\state.c || exit /b 1
call tools\game_sources.bat
cl %CL_OPTS% /Fe:build\test_boot.exe tests\test_boot.c %GAME_SRC% || exit /b 1
build\test_bhc3.exe && build\test_core.exe && build\test_gfx.exe && build\test_object.exe && build\test_sprite.exe && build\test_types.exe && build\test_boot.exe
