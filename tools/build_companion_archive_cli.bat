@echo off
setlocal EnableExtensions
cd /d "%~dp0\.."

where cl.exe >nul 2>nul || (
  call tools\setup_msvc.bat || exit /b 1
)
if not exist build\companion-archive-cli mkdir build\companion-archive-cli
cl.exe /nologo /TC /MT /Od /Oi- /Gy /W4 /WX /wd4505 /I src ^
  /Fo"build\companion-archive-cli/" ^
  /Fd"build\companion-archive-cli\companion_archive_cli.pdb" ^
  /Fe"build\companion-archive-cli\companion_archive_cli.exe" ^
  tests\companion_archive_cli.c src\dlw_sha256.c src\dlw_path_security.c ^
  /link /stack:8388608 /opt:ref kernel32.lib user32.lib || exit /b 1
if "%~1"=="" (
  echo Built build\companion-archive-cli\companion_archive_cli.exe
  echo Usage: tools\build_companion_archive_cli.bat ^<absolute-pak^> ^<manifest-path^> [cue-count [bank/cue=milliseconds ...]]
  exit /b 0
)
"build\companion-archive-cli\companion_archive_cli.exe" %*
exit /b %errorlevel%
