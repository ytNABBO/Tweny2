# Require CMake 3.16 or later so older versions fail during configuration.
cmake_minimum_required(VERSION 3.16)

# Set the project name, version, and language. The executable also uses the Tweny2 name.
project(Tweny2 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17) # Build with C++17.
set(CMAKE_CXX_STANDARD_REQUIRED ON) # Require compiler support for C++17.

# Find the installed SDL2 and SDL2_image packages. Configuration fails if either is missing.
find_package(SDL2 REQUIRED)
find_package(SDL2_image REQUIRED)

add_library(Tweny2Engine STATIC
    engine/core/Window.cpp
    engine/core/Game.cpp
    engine/core/Node2D.cpp
    engine/graphics/Renderer.cpp
    engine/graphics/Texture.cpp
    engine/graphics/Sprite2D.cpp
    engine/graphics/Animation.cpp
    engine/graphics/Tilemap.cpp
    engine/graphics/Tilemap2D.cpp
    engine/graphics/TilemapAsset.cpp
    engine/graphics/TilemapData.cpp
    engine/graphics/Camera.cpp
    engine/input/Input.cpp
    engine/physics/Collision.cpp
    engine/assets/AssetFile.cpp
    engine/assets/AssetManager.cpp
    engine/assets/Scene2DAsset.cpp
    engine/assets/Scene2DInstance.cpp
)
add_library(Tweny2::Engine ALIAS Tweny2Engine)

target_compile_features(Tweny2Engine PUBLIC cxx_std_17)
target_include_directories(Tweny2Engine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/engine"
    ${SDL2_INCLUDE_DIRS}
)

target_link_libraries(Tweny2Engine PUBLIC
    SDL2::SDL2
    SDL2_image::SDL2_image
)

add_library(Tweny2App INTERFACE)
add_library(Tweny2::App ALIAS Tweny2App)
if(WIN32 AND TARGET SDL2::SDL2main)
    target_link_libraries(Tweny2App INTERFACE SDL2::SDL2main)
endif()
target_link_libraries(Tweny2App INTERFACE Tweny2::Engine)

set(tweny2_top_level OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(tweny2_top_level ON)
endif()
option(TWENY2_BUILD_DEMO "Build the Tweny2 example game" ${tweny2_top_level})
option(TWENY2_BUILD_EDITOR "Build the Tweny2 desktop editors and scene preview" ${tweny2_top_level})

if(TWENY2_BUILD_DEMO)
    add_executable(Tweny2 game/main.cpp)
    target_link_libraries(Tweny2 PRIVATE Tweny2::App)

    # On Windows, copy SDL2.dll next to Tweny2.exe when the DLL is new or has changed.
    if(WIN32)
        add_custom_command(TARGET Tweny2 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL2::SDL2> # Path to the SDL2 DLL.
            $<TARGET_FILE_DIR:Tweny2> # Directory containing Tweny2.exe.
            VERBATIM
        )
    endif()

    # Copy the assets directory next to the executable after building it.
    add_custom_command(TARGET Tweny2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:Tweny2>/assets"
        VERBATIM
    )
endif()

if(TWENY2_BUILD_EDITOR)
    add_executable(Tweny2Editor
        tools/editor/main.cpp
        tools/editor/EditorDialog.cpp
        tools/editor/EditorView.cpp
        tools/editor/MapDocument.cpp
        tools/editor/Playtest.cpp
    )
    target_link_libraries(Tweny2Editor PRIVATE Tweny2::App)

    add_executable(Tweny2SceneEditor
        tools/scene-editor/main.cpp
        tools/scene-editor/SceneDocument.cpp
        tools/scene-editor/SceneHierarchy.cpp
        tools/scene-editor/ScenePlaytest.cpp
        tools/scene-editor/SceneView.cpp
        tools/scene-editor/SceneViewport.cpp
        tools/editor/EditorDialog.cpp
        tools/editor/EditorView.cpp
        tools/editor/Playtest.cpp
    )
    target_link_libraries(Tweny2SceneEditor PRIVATE Tweny2::App)

    add_executable(Tweny2ScenePreview tools/scene-preview/main.cpp)
    target_link_libraries(Tweny2ScenePreview PRIVATE Tweny2::App)
endif()

if(tweny2_top_level)
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
endif()
