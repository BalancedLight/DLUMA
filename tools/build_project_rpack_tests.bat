@echo off
setlocal EnableExtensions
cd /d "%~dp0\.."
where cl.exe >nul 2>nul || call tools\setup_msvc.bat || exit /b 1
if not exist build\project-rpack-tests mkdir build\project-rpack-tests
cl.exe /nologo /TC /MT /O2 /Oi- /W4 /WX /GS /guard:cf ^
  /Fo"build\project-rpack-tests/" /Fe"build\project-rpack-tests\project_rpacks.exe" ^
  tests\project_rpacks_windows_harness.c tests\animation_refresh_runtime_test_support.c ^
  src\dlw_project_rpacks.c src\core\dlw_project_rpack_manifest.c ^
  src\dlw_project_owner_identity.c src\dlw_path_security.c /link kernel32.lib || exit /b 1
