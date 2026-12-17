# Downloads the SDL2 development files (Visual C++ build) into third_party\SDL2-2.32.8 (zlib licence, not part of the repository).
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
$dir = "third_party\SDL2-2.32.8"
if (Test-Path "$dir\include\SDL.h") { "SDL2 already present"; exit 0 }
New-Item -ItemType Directory -Force third_party\dl | Out-Null
$zip = "third_party\dl\sdl2.zip"
Invoke-WebRequest -Uri "https://github.com/libsdl-org/SDL/releases/download/release-2.32.8/SDL2-devel-2.32.8-VC.zip" -OutFile $zip -UseBasicParsing
Expand-Archive -Path $zip -DestinationPath third_party -Force
if (-not (Test-Path "$dir\include\SDL.h")) { throw "unexpected archive layout" }
"SDL2 installed in $dir"
