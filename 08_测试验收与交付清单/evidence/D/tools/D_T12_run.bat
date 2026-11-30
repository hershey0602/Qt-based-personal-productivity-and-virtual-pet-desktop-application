@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
echo ================================================
echo  D-T12 cross-machine evidence collector
echo ================================================
echo Folder: %~dp0
echo.
if exist "%~dp0FocusGarden.exe" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0D_T12_collect.ps1" -AppDir "%~dp0"
) else (
    echo FocusGarden.exe is NOT in this folder.
    echo Put this .bat and D_T12_collect.ps1 into the deploy-output folder
    echo \(the one that contains FocusGarden.exe\), then double click again.
    echo.
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0D_T12_collect.ps1"
)
echo.
pause
