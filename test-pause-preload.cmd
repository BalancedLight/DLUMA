@echo off
call tools\setup_msvc.bat || exit /b 1
cl /nologo /W3 /D_CRT_SECURE_NO_WARNINGS /TC /c src\dlw_sha256.c /Fo:build\menu-tests\pause_sha256.obj || exit /b 1
cl /nologo /W4 /WX /std:c++17 /EHsc tests\pause_preload.cpp src\dlw_pause_xui.cpp src\dlw_pause_xui_preload.cpp build\menu-tests\pause_sha256.obj /Fo:build\menu-tests\ /Fe:build\menu-tests\pause_preload.exe || exit /b 1
build\menu-tests\pause_preload.exe stock-pause-source.xui
