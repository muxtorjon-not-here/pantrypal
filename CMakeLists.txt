cmake_minimum_required(VERSION 3.14)
project(PantryPal CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
endif()

# The shared C++ core used by every program.
add_library(pantrypal_core STATIC
    src/core/StringUtils.cpp
    src/core/Ingredient.cpp
    src/core/Recipe.cpp
    src/core/UserData.cpp
    src/core/Matcher.cpp
    src/core/PantryPal.cpp
    src/core/Techniques.cpp
    src/core/Security.cpp
    src/core/Accounts.cpp
    src/core/Community.cpp
    src/core/Translations.cpp
)

# Web server (website)
add_executable(pantrypal_server
    src/web/main_server.cpp
    src/web/Http.cpp
    src/web/Json.cpp
    src/web/Api.cpp
    src/web/AdminApi.cpp
    src/web/DataSync.cpp
    src/web/Outbound.cpp
    src/web/CommunityApi.cpp
)
target_link_libraries(pantrypal_server pantrypal_core)

# Console version
add_executable(pantrypal_console src/console/main_console.cpp)
target_link_libraries(pantrypal_console pantrypal_core)

# Unit tests
add_executable(pantrypal_tests tests/tests.cpp src/web/Http.cpp src/web/Json.cpp
    src/web/Api.cpp src/web/AdminApi.cpp src/web/DataSync.cpp src/web/Outbound.cpp src/web/CommunityApi.cpp)
target_link_libraries(pantrypal_tests pantrypal_core)

find_package(Threads REQUIRED)
target_link_libraries(pantrypal_server Threads::Threads)
target_link_libraries(pantrypal_tests Threads::Threads)
if(WIN32)
    target_link_libraries(pantrypal_server ws2_32)
    target_link_libraries(pantrypal_tests ws2_32)
endif()

# Run the programs from the project folder so they find data/ and web/.
set_target_properties(pantrypal_server pantrypal_console pantrypal_tests PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
