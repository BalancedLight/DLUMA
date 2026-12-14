@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
set "out=build\GeneralApiInspect"
call tools\build_lua54_helper_msvc.bat Release "%out%" || exit /b 1
cl.exe /nologo /TC /O2 /W4 /WX /wd4100 /D_CRT_SECURE_NO_WARNINGS /I src ^
  /Fo"%out%\inspect.obj" /Fe"%out%\inspect.exe" tests\fixtures\tracked_class_runner.c ^
  /link build\obj\lua54-msvc\Release\dluma_lua54.lib || exit /b 1
"%out%\inspect.exe" tests\fixtures\tracked_class.lua || exit /b 1
"%out%\inspect.exe" tests\fixtures\ai_inspect.lua inspect || exit /b 1
exit /b 0
