@echo off
setlocal EnableExtensions
cd /d "%~dp0\.."

where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
if not exist build\map-script-resolver mkdir build\map-script-resolver

cl.exe /nologo /c /TC /MT /O2 /Gy /W4 /WX /wd4505 /I src ^
  /Fo"build\map-script-resolver\owner.obj" ^
  src\dlw_project_owner_identity.c || exit /b 1
rem The resolver harness stubs out unrelated loader services with abort().
rem Compile without inlining so their callers remain testable.
cl.exe /nologo /c /TC /MT /Od /Gy /W4 /WX /wd4505 /I src ^
  /Fo"build\map-script-resolver\resolver.obj" ^
  tests\map_script_resolver_harness.c || exit /b 1
link.exe /nologo /subsystem:console /opt:ref ^
  /out:"build\map-script-resolver\map_script_resolver_harness.exe" ^
  "build\map-script-resolver\resolver.obj" ^
  "build\map-script-resolver\owner.obj" ^
  kernel32.lib libcmt.lib libvcruntime.lib || exit /b 1
"build\map-script-resolver\map_script_resolver_harness.exe" || exit /b 1
echo Built and passed: build\map-script-resolver\map_script_resolver_harness.exe
exit /b 0
