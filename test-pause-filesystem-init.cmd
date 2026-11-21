@echo off
call tools\setup_msvc.bat || exit /b 1
python tests\generate_pause_filesystem_init.py || exit /b 1
cl /nologo /W4 /WX /std:c++17 /EHsc build\menu-tests\pause_filesystem_init.cpp /Fo:build\menu-tests\pause_filesystem_init.obj /Fe:build\menu-tests\pause_filesystem_init.exe || exit /b 1
build\menu-tests\pause_filesystem_init.exe
exit /b %errorlevel%
