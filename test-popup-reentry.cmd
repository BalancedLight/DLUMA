@echo off
call tools\setup_msvc.bat || exit /b 1
if not exist build\menu-tests mkdir build\menu-tests
python tests\generate_popup_reentry.py || exit /b 1
cl /nologo /W3 /TC tests\popup_reentry_generated.c /Fo:build\menu-tests\popup_reentry.obj /Fe:build\menu-tests\popup_reentry.exe || exit /b 1
build\menu-tests\popup_reentry.exe
exit /b %errorlevel%
