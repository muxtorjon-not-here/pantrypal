@echo off
REM Builds PantryPal if needed and opens the website in your browser.
cd /d "%~dp0"
if not exist "%~dp0build\pantrypal_server.exe" call "%~dp0build.bat"
if errorlevel 1 (
    pause
    exit /b 1
)
"%~dp0build\pantrypal_server.exe" --open %*
pause
