@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
set "out=build\GeneralApiArrival"
call tools\build_lua54_helper_msvc.bat Release "%out%" || exit /b 1
cl.exe /nologo /TC /O2 /W4 /WX /wd4100 /D_CRT_SECURE_NO_WARNINGS /I src ^
  /Fo"%out%\arrival.obj" /Fe"%out%\arrival.exe" tests\fixtures\marker_distance_integration_runner.c ^
  /link build\obj\lua54-msvc\Release\dluma_lua54.lib || exit /b 1
"%out%\arrival.exe" tests\fixtures\marker_distance_integration.lua examples\marker-distance-arrival\main.lua ^
  examples\player-position\main.lua examples\named-marker-position\main.lua ^
  examples\player-control-forward\main.lua tests\fixtures\marker_arrival_attempt.lua || exit /b 1
exit /b 0
