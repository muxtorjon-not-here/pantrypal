@echo off
REM Builds PantryPal on Windows with g++ (MinGW). Output goes to the build\ folder.
setlocal
cd /d "%~dp0"

where g++ >nul 2>nul
if errorlevel 1 (
    REM g++ is not on PATH - try the MinGW that comes with CLion.
    for /d %%D in ("C:\Program Files\JetBrains\CLion*") do (
        if exist "%%D\bin\mingw\bin\g++.exe" set "PATH=%%D\bin\mingw\bin;%PATH%"
    )
)
where g++ >nul 2>nul
if errorlevel 1 (
    echo Could not find g++. Install MinGW-w64 or CLion, or add g++ to PATH.
    exit /b 1
)

if not exist build mkdir build
set FLAGS=-std=c++17 -O2 -Wall -Wextra -static
set CORE=src\core\StringUtils.cpp src\core\Ingredient.cpp src\core\Recipe.cpp src\core\UserData.cpp src\core\Matcher.cpp src\core\PantryPal.cpp src\core\Techniques.cpp src\core\Security.cpp src\core\Accounts.cpp src\core\Community.cpp src\core\Translations.cpp

echo [1/3] Building web server...
g++ %FLAGS% %CORE% src\web\Http.cpp src\web\Json.cpp src\web\Api.cpp src\web\AdminApi.cpp src\web\DataSync.cpp src\web\Outbound.cpp src\web\CommunityApi.cpp src\web\main_server.cpp -o build\pantrypal_server.exe -lws2_32
if errorlevel 1 exit /b 1

echo [2/3] Building console app...
g++ %FLAGS% %CORE% src\console\main_console.cpp -o build\pantrypal_console.exe
if errorlevel 1 exit /b 1

echo [3/3] Building tests...
g++ %FLAGS% %CORE% src\web\Http.cpp src\web\Json.cpp src\web\Api.cpp src\web\AdminApi.cpp src\web\DataSync.cpp src\web\Outbound.cpp src\web\CommunityApi.cpp tests\tests.cpp -o build\pantrypal_tests.exe -lws2_32
if errorlevel 1 exit /b 1

echo.
echo Build finished. Start the website with run.bat
endlocal
