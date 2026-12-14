@echo off
call tools\setup_msvc.bat || exit /b 1
cl /nologo /W4 /WX /TC tests\popup_admission.c /Fo:build\menu-tests\popup_admission.obj /Fe:build\menu-tests\popup_admission.exe || exit /b 1
build\menu-tests\popup_admission.exe
exit /b %errorlevel%
