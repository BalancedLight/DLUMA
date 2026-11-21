@echo off
call tools\setup_msvc.bat || exit /b 1
cl /nologo /W4 /WX /TC tests\restart_diagnostic_budget.c /Fo:build\menu-tests\restart_diagnostic_budget.obj /Fe:build\menu-tests\restart_diagnostic_budget.exe || exit /b 1
build\menu-tests\restart_diagnostic_budget.exe
exit /b %errorlevel%
