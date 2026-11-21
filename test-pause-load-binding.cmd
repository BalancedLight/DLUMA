@echo off
call tools\setup_msvc.bat || exit /b 1
if not exist build\menu-tests mkdir build\menu-tests
cl /nologo /W4 /WX /std:c++17 tests\pause_load_binding.cpp /Fo:build\menu-tests\pause_load_binding.obj /Fe:build\menu-tests\pause_load_binding.exe || exit /b 1
build\menu-tests\pause_load_binding.exe
exit /b %errorlevel%
