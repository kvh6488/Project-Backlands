cmake_minimum_required(VERSION 3.14)
project(ProjectBacklands CXX)

# Fix for CMake 3.30+ crashing on raylib 5.0's older cmake_minimum_required(2.8)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE INTERNAL "")

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ------------------------------------------------------------------------------
# Options
# ------------------------------------------------------------------------------
option(BACKLANDS_DEV_TOOLS "Build dev/: the debug panel, the headless harness, the tests" ON)
option(BACKLANDS_WERROR "Treat warnings in our own code as errors" ON)
option(BACKLANDS_SANITIZE "AddressSanitizer + UBSan (Linux only: MinGW has neither)" OFF)

include(FetchContent)

# 1. Fetch Raylib
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.0.tar.gz
)
FetchContent_MakeAvailable(raylib)

# ImGui is only the debug panel's, so a shipping build does not fetch it.
if(BACKLANDS_DEV_TOOLS)
    # 2. Fetch ImGui (ImGui does not have a CMakeLists.txt, so we populate it manually)
    # Pinned to a commit of the docking branch (1.93.0 WIP). A branch name here
    # would mean two configures a week apart build two different libraries.
    FetchContent_Declare(
        imgui
        URL https://github.com/ocornut/imgui/archive/0f4b927e819823006a878bcb7fe93be129fd8d3f.zip
    )
    FetchContent_GetProperties(imgui)
    if(NOT imgui_POPULATED)
        FetchContent_Populate(imgui)
    endif()

    # 3. Fetch rlImGui (Bridge between Raylib and ImGui)
    FetchContent_Declare(
        rlimhui
        GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
        GIT_TAG 1550009359ad975927f7f0e4a3f47e3f27123ea9 # main, 2026-08-24
    )
    FetchContent_GetProperties(rlimhui)
    if(NOT rlimhui_POPULATED)
        FetchContent_Populate(rlimhui)
    endif()
endif()

# Copy assets to the build directory so the executable can find them
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/assets DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

# ------------------------------------------------------------------------------
# Compiler flags
# ------------------------------------------------------------------------------
# How OUR code is compiled. Linked PRIVATE by each of our targets, so raylib,
# ImGui and googletest are built with their own flags.
add_library(backlands_options INTERFACE)
target_compile_options(backlands_options INTERFACE -Wall -Wextra)
if(BACKLANDS_WERROR)
    target_compile_options(backlands_options INTERFACE -Werror)
endif()
if(BACKLANDS_SANITIZE)
    target_compile_options(backlands_options INTERFACE
        -fsanitize=address,undefined -fno-sanitize-recover=undefined
        -fno-omit-frame-pointer)
    target_link_options(backlands_options INTERFACE -fsanitize=address,undefined)
endif()

# ------------------------------------------------------------------------------
# The game, as a library
# ------------------------------------------------------------------------------
# Both executables are the same game with a different entry point (main.cpp, or
# gtest_main for the tests), so the game is compiled once and linked twice.
#
# It does not link ImGui, and that is the point: a header from dev/ creeping
# into states/ or core/ fails to compile here instead of quietly shipping.
set(BACKLANDS_GAME_SOURCES
    src/core/application.cpp
    src/audio/sound_player.cpp
    src/audio/music_player.cpp
    src/world/maze.cpp
    src/world/underworld.cpp
    src/world/entrances.cpp
    src/world/landmarks.cpp
    src/world/item_spawner.cpp
    src/world/generators/bsp_generator.cpp
    src/world/generators/loop_generator.cpp
    src/world/generators/prims_generator.cpp
    src/world/generators/tunnel_borer.cpp
    src/world/generators/generator_utils.cpp
    src/world/generators/island_generator.cpp
    src/world/generators/poisson.cpp
    src/world/island.cpp
    src/world/climate.cpp
    src/world/overworld.cpp
    src/entities/body.cpp
    src/entities/mobs.cpp
    src/entities/player.cpp
    src/items/item_database.cpp
    src/items/crafting_system.cpp
    src/render/maze_renderer.cpp
    src/render/player_renderer.cpp
    src/render/item_renderer.cpp
    src/render/mob_renderer.cpp
    src/render/hit_effects.cpp
    src/render/overworld_renderer.cpp
    src/render/step_effects.cpp
    src/render/entrance_renderer.cpp
    src/render/weather_renderer.cpp
    src/render/landmark_renderer.cpp
    src/states/state_common.cpp
    src/states/death_state.cpp
    src/states/maze_state.cpp
    src/states/overworld_state.cpp
    src/ui/ui_manager.cpp
)

add_library(backlands_core STATIC ${BACKLANDS_GAME_SOURCES})
target_include_directories(backlands_core PUBLIC src)
target_link_libraries(backlands_core PUBLIC raylib PRIVATE backlands_options)

add_executable(Backlands src/core/main.cpp)
target_link_libraries(Backlands PRIVATE backlands_core backlands_options)

# A shipping build stops here: no panel, no harness, no command line, no tests.
if(NOT BACKLANDS_DEV_TOOLS)
    return()
endif()

# ------------------------------------------------------------------------------
# Developer tooling
# ------------------------------------------------------------------------------
# ImGui and rlImGui ship no CMake target of their own.
add_library(backlands_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${rlimhui_SOURCE_DIR}/rlImGui.cpp
)
# SYSTEM: our warning flags must not reach into their headers.
target_include_directories(backlands_imgui SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${rlimhui_SOURCE_DIR}
)
target_link_libraries(backlands_imgui PUBLIC raylib)
# Raylib renamed IsTextureReady to IsTextureValid after 5.0, and rlImGui calls
# it by the new name. Do not remove this while raylib stays at 5.0.
target_compile_definitions(backlands_imgui PRIVATE IsTextureValid=IsTextureReady)

add_library(backlands_dev STATIC src/dev/debug_overlay.cpp)
target_link_libraries(backlands_dev
    PUBLIC backlands_core backlands_imgui
    PRIVATE backlands_options)

target_link_libraries(Backlands PRIVATE backlands_dev)
target_compile_definitions(Backlands PRIVATE BACKLANDS_DEV_TOOLS)

# ==============================================================================
# Tests (Google Test)
# ==============================================================================
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/03597a01ee50ed33e9dfd640b249b4be3799d395.zip
)
# For Windows: Prevent GTest from overriding the parent project's MSVC runtime
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Enable testing globally so VS Code's "Testing" sidebar works
enable_testing()

# No main.cpp here: gtest_main provides its own main().
add_executable(BacklandsTests
    tests/test_maze.cpp
    tests/test_magic_book.cpp
    tests/test_inventory.cpp
    tests/test_harness.cpp
    tests/test_overworld.cpp
    tests/test_seasons.cpp
    tests/test_run.cpp
    tests/test_entrances.cpp
    tests/test_weather.cpp
    tests/test_mobs.cpp
)
target_link_libraries(BacklandsTests PRIVATE
    gtest_main
    backlands_dev
    backlands_options
)

# Register the executable with CTest so VS Code can magically discover it
include(GoogleTest)
gtest_discover_tests(BacklandsTests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
