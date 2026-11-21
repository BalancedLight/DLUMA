@echo off
call tools\setup_msvc.bat || exit /b 1
if not exist build\menu-tests mkdir build\menu-tests
cl /nologo /W4 /WX /std:c++17 tests\pause_derived_ledger.cpp /Fo:build\menu-tests\pause_derived_ledger.obj /Fe:build\menu-tests\pause_derived_ledger.exe || exit /b 1
build\menu-tests\pause_derived_ledger.exe
exit /b %errorlevel%
