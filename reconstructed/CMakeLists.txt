cmake_minimum_required(VERSION 3.16)
project(BanishedReconstructed LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    add_definitions(-DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS)
endif()

# Core I/O, compression, VFS, mods (.pkm), savegames (.sav), and asset parsers
add_library(bani_core STATIC
    src/system/compression.cpp
    src/io/compressed_stream.cpp
    src/io/package_file.cpp
    src/io/virtual_fs.cpp
    src/io/mod_manager.cpp
    src/io/banished_save.cpp
    src/io/crs_reader.cpp
    src/asset/string_table.cpp
    src/asset/localization.cpp
    src/asset/sound_buffer.cpp
    src/asset/image_buffer.cpp
    src/asset/sprite_sheet.cpp
    src/asset/font.cpp
    src/asset/material_instance.cpp
    src/asset/graphics_mesh.cpp
    src/asset/template_loader.cpp
    src/asset/animation_group.cpp
)
target_include_directories(bani_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Native Windows Direct3D 11 + XAudio2 runtime layer
add_library(bani_runtime STATIC
    src/audio/audio_engine.cpp
    src/video/d3d11_renderer.cpp
    src/video/ui_chrome.cpp
)
target_link_libraries(bani_runtime PUBLIC bani_core d3d11 dxgi d3dcompiler xaudio2 ole32)

# Game Simulation Layer (Terrain, A* Pathfinding, Village Simulation, Templates, .sav Save/Load)
add_library(bani_game_core STATIC
    src/game/terrain.cpp
    src/game/pathfinding.cpp
    src/game/simulation.cpp
)
target_link_libraries(bani_game_core PUBLIC bani_core)

# Automated Test Suites (Milestones 1..5)
add_executable(bani_tests tests/test_milestone1.cpp)
target_link_libraries(bani_tests PRIVATE bani_core)

add_executable(bani_tests2 tests/test_milestone2.cpp)
target_link_libraries(bani_tests2 PRIVATE bani_runtime)

add_executable(bani_tests3 tests/test_milestone3.cpp)
target_link_libraries(bani_tests3 PRIVATE bani_runtime)

add_executable(bani_tests4 tests/test_milestone4.cpp)
target_link_libraries(bani_tests4 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests5 tests/test_milestone5.cpp)
target_link_libraries(bani_tests5 PRIVATE bani_game_core)

add_executable(bani_tests6 tests/test_milestone6.cpp)
target_link_libraries(bani_tests6 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests7 tests/test_milestone7.cpp)
target_link_libraries(bani_tests7 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests8 tests/test_milestone8.cpp)
target_link_libraries(bani_tests8 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests9 tests/test_milestone9.cpp)
target_link_libraries(bani_tests9 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests10 tests/test_milestone10.cpp)
target_link_libraries(bani_tests10 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests11 tests/test_milestone11.cpp)
target_link_libraries(bani_tests11 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests12 tests/test_milestone12.cpp)
target_link_libraries(bani_tests12 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests13 tests/test_milestone13.cpp)
target_link_libraries(bani_tests13 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests14 tests/test_milestone14.cpp)
target_link_libraries(bani_tests14 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests15 tests/test_milestone15.cpp)
target_link_libraries(bani_tests15 PRIVATE bani_game_core bani_runtime)

add_executable(bani_tests16 tests/test_milestone16.cpp)
target_link_libraries(bani_tests16 PRIVATE bani_game_core)

add_executable(bani_tests17 tests/test_milestone17.cpp)
target_link_libraries(bani_tests17 PRIVATE bani_game_core)

add_executable(bani_tests18 tests/test_milestone18.cpp)
target_link_libraries(bani_tests18 PRIVATE bani_game_core)

add_executable(bani_tests19 tests/test_milestone19.cpp)
target_link_libraries(bani_tests19 PRIVATE bani_game_core)

add_executable(bani_tests20 tests/test_milestone20.cpp)
target_link_libraries(bani_tests20 PRIVATE bani_game_core)

# Interactive 3D Model Showcase (Milestone 3)
add_executable(bani_engine src/app/banished_preview.cpp)
target_link_libraries(bani_engine PRIVATE bani_runtime user32)

# Playable 3D Village RTS Game (Milestones 4 & 5)
add_executable(bani_game src/app/banished_game.cpp)
target_link_libraries(bani_game PRIVATE bani_game_core bani_runtime user32)
