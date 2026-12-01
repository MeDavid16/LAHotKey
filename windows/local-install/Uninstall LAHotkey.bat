@echo off
rem Double-click to remove the locally installed LAHotkey (your saved passwords are kept).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Uninstall-LAHotkey.ps1"
echo.
pause
