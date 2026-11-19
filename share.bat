@echo off
REM Starts PantryPal so teammates on the same Wi-Fi can open it too.
REM If Windows Firewall asks, allow access (see README "Sharing on Wi-Fi").
cd /d "%~dp0"
if not exist "%~dp0build\pantrypal_server.exe" call "%~dp0build.bat"
if errorlevel 1 (
    pause
    exit /b 1
)
"%~dp0build\pantrypal_server.exe" --host 0.0.0.0 --open %*
pause
