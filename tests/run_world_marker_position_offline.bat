@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
set "out=build\GeneralApiMarker"
call tools\build_lua54_helper_msvc.bat Release "%out%" || exit /b 1
cl.exe /nologo /TC /O2 /W4 /WX /wd4100 /D_CRT_SECURE_NO_WARNINGS /I src ^
  /Fo"%out%\marker.obj" /Fe"%out%\marker.exe" tests\fixtures\world_marker_position_runner.c ^
  /link build\obj\lua54-msvc\Release\dluma_lua54.lib || exit /b 1
"%out%\marker.exe" tests\fixtures\world_marker_position.lua || exit /b 1
call tools\build_native_gameplay_fake_tests.bat || exit /b 1
build\native-fake\native_gameplay_fake_harness.exe || exit /b 1
exit /b 0
