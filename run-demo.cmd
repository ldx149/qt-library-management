@echo off
setlocal
set "APP_DIR=%~dp0dist\qt-library-management"

if exist "%APP_DIR%\start-demo.cmd" (
    call "%APP_DIR%\start-demo.cmd" %*
    exit /b %errorlevel%
)

if not exist "%APP_DIR%\qt-library-management.exe" (
    echo Demo package not found.
    echo Run tools\build-windows-package.ps1 first.
    pause
    exit /b 1
)

start "" "%APP_DIR%\qt-library-management.exe" --demo %*
