#!/bin/sh
# Builds PantryPal on Linux / macOS (or Git Bash on Windows). Output goes to build/.
set -e
cd "$(dirname "$0")"
mkdir -p build

CXX=${CXX:-g++}
FLAGS="-std=c++17 -O2 -Wall -Wextra"
CORE="src/core/StringUtils.cpp src/core/Ingredient.cpp src/core/Recipe.cpp src/core/UserData.cpp src/core/Matcher.cpp src/core/PantryPal.cpp src/core/Techniques.cpp src/core/Security.cpp src/core/Accounts.cpp src/core/Community.cpp src/core/Translations.cpp"
LIBS="-pthread"
EXE=""
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) LIBS="-lws2_32 -static"; EXE=".exe" ;;
esac

echo "[1/2] Building web server..."
$CXX $FLAGS $CORE src/web/Http.cpp src/web/Json.cpp src/web/Api.cpp src/web/AdminApi.cpp src/web/DataSync.cpp src/web/Outbound.cpp src/web/CommunityApi.cpp src/web/main_server.cpp -o build/pantrypal_server$EXE $LIBS
echo "[2/2] Building tests..."
$CXX $FLAGS $CORE src/web/Http.cpp src/web/Json.cpp src/web/Api.cpp src/web/AdminApi.cpp src/web/DataSync.cpp src/web/Outbound.cpp src/web/CommunityApi.cpp tests/tests.cpp -o build/pantrypal_tests$EXE $LIBS
echo "Build finished. Start the website with: ./build/pantrypal_server$EXE --open"
