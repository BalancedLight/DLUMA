@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
set "out=build\GeneralApiPositional"
call tools\build_lua54_helper_msvc.bat Release "%out%" || exit /b 1
cl.exe /nologo /TC /O2 /W4 /WX /I src ^
  /Fo"%out%\native.obj" /Fe"%out%\native.exe" tests\positional_audio_fake_harness.c || exit /b 1
"%out%\native.exe" || exit /b 1
cl.exe /nologo /TC /O2 /W4 /WX /wd4100 /D_CRT_SECURE_NO_WARNINGS /I src ^
  /Fo"%out%\audio.obj" /Fe"%out%\audio.exe" tests\fixtures\positional_audio_bridge_runner.c ^
  /link build\obj\lua54-msvc\Release\dluma_lua54.lib || exit /b 1
"%out%\audio.exe" tests\fixtures\positional_audio_bridge.lua examples\workshop-marker-audio\main.lua || exit /b 1
exit /b 0
