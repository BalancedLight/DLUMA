@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
set "out=build\GeneralApiProgress"
call tools\build_lua54_helper_msvc.bat Release "%out%" || exit /b 1
cl.exe /nologo /TC /O2 /W4 /WX /wd4100 /D_CRT_SECURE_NO_WARNINGS /I src ^
  /Fo"%out%\progress.obj" /Fe"%out%\progress.exe" tests\fixtures\custom_map_progress_runner.c ^
  /link build\obj\lua54-msvc\Release\dluma_lua54.lib || exit /b 1
"%out%\progress.exe" tests\fixtures\custom_map_progress.lua examples\workshop-checkpoint\main.lua || exit /b 1
exit /b 0
