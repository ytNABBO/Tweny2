# Require CMake 3.16 or later so older versions fail during configuration.
cmake_minimum_required(VERSION 3.16)

# Set the project name, version, and language. The executable also uses the Tweny2 name.
project(Tweny2 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17) # Build with C++17.
set(CMAKE_CXX_STANDARD_REQUIRED ON) # Require compiler support for C++17.

# Find the installed SDL2 and SDL2_image packages. Configuration fails if either is missing.
find_package(SDL2 REQUIRED)
find_package(SDL2_image REQUIRED)

# List the source files that build the Tweny2 executable. Add new engine source files here.
add_executable(Tweny2
    game/main.cpp
    engine/core/Window.cpp
    engine/core/Game.cpp
    engine/graphics/Renderer.cpp
    engine/graphics/Texture.cpp
    engine/graphics/Animation.cpp
    engine/graphics/Tilemap.cpp
    engine/graphics/Camera.cpp
    engine/input/Input.cpp
    engine/physics/Collision.cpp
    engine/assets/AssetManager.cpp
)

# Make the SDL2 headers available when compiling Tweny2.
target_include_directories(Tweny2 PRIVATE ${SDL2_INCLUDE_DIRS})

# Link SDL2 and SDL2_image as private dependencies of Tweny2.
target_link_libraries(Tweny2 PRIVATE
    ${SDL2_LIBRARIES}
    SDL2_image::SDL2_image
)

# On Windows, copy SDL2.dll next to Tweny2.exe when the DLL is new or has changed.
if(WIN32)
    add_custom_command(TARGET Tweny2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL2::SDL2> # Path to the SDL2 DLL.
        $<TARGET_FILE_DIR:Tweny2> # Directory containing Tweny2.exe.
    )
endif()

# Copy the assets directory next to the executable after building it.
add_custom_command(TARGET Tweny2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/assets
    $<TARGET_FILE_DIR:Tweny2>/assets
)
