@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
set "out=build\reflection-tests"
call tools\build_lua54_helper_msvc.bat Release "%out%" || exit /b 1
cl.exe /nologo /TC /MT /Gy /O2 /Oi- /W4 /WX /DDLUMA_NATIVE_FAKE_TESTS /I src /I sdk\c ^
  /Fo"%out%\\" /Fe"%out%\reflection.exe" tests\public_reflection_harness.c ^
  src\game\dlw_game_backend.c src\dlw_native_gameplay.c src\core\dlw_api_runtime.c src\core\dlw_mod_owner.c ^
  src\core\dlw_capability_registry.c /link /OPT:REF kernel32.lib user32.lib ^
  build\obj\lua54-msvc\Release\dluma_lua54.lib || exit /b 1
"%out%\reflection.exe" || exit /b 1
exit /b 0
