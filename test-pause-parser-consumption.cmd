@echo off
call tools\setup_msvc.bat || exit /b 1
cl /nologo /W4 /WX /std:c++17 tests\pause_parser_consumption.cpp /Fo:build\menu-tests\pause_parser_consumption.obj /Fe:build\menu-tests\pause_parser_consumption.exe || exit /b 1
build\menu-tests\pause_parser_consumption.exe
exit /b %errorlevel%
