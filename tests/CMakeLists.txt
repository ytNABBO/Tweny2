add_executable(Tweny2TilemapTests TilemapTests.cpp)
target_link_libraries(Tweny2TilemapTests PRIVATE Tweny2::Engine)

if(WIN32)
    add_custom_command(TARGET Tweny2TilemapTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:SDL2::SDL2>"
        "$<TARGET_FILE_DIR:Tweny2TilemapTests>"
        VERBATIM
    )
endif()

set(tilemap_fixtures "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/TilemapFixtures")
file(MAKE_DIRECTORY "${tilemap_fixtures}")
file(WRITE "${tilemap_fixtures}/valid.csv" " 0 , +2 , 0 \r\n\t\r\n 3, 2, 0\r\n 2, 0, 0")
file(WRITE "${tilemap_fixtures}/replacement.csv" "3,2")
file(WRITE "${tilemap_fixtures}/empty.csv" " \t\r\n\n")
file(WRITE "${tilemap_fixtures}/ragged.csv" "0,2\n3")
file(WRITE "${tilemap_fixtures}/empty-cell.csv" "0,,2")
file(WRITE "${tilemap_fixtures}/trailing-comma.csv" "0,2,")
file(WRITE "${tilemap_fixtures}/invalid-token.csv" "0,2junk")
file(WRITE "${tilemap_fixtures}/negative-id.csv" "0,-1")
file(WRITE "${tilemap_fixtures}/overflow.csv" "0,999999999999999999999999999999999999")

add_test(NAME Tweny2.Tilemap COMMAND Tweny2TilemapTests
    WORKING_DIRECTORY "${tilemap_fixtures}"
)

add_executable(Tweny2Scene2DTests
    Scene2DTests.cpp
    ../tools/scene-editor/SceneDocument.cpp
    ../tools/scene-editor/SceneHierarchy.cpp
    ../tools/scene-editor/ScenePlaytest.cpp
    ../tools/scene-editor/SceneViewport.cpp
    ../tools/editor/Playtest.cpp
)
target_link_libraries(Tweny2Scene2DTests PRIVATE Tweny2::Engine)
if(WIN32)
    add_custom_command(TARGET Tweny2Scene2DTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:SDL2::SDL2>"
        "$<TARGET_FILE:SDL2_image::SDL2_image>"
        "$<TARGET_FILE_DIR:Tweny2Scene2DTests>"
        VERBATIM
    )
endif()

set(scene_fixtures "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/SceneFixtures")
file(MAKE_DIRECTORY "${scene_fixtures}")
add_test(NAME Tweny2.Scene2D COMMAND Tweny2Scene2DTests WORKING_DIRECTORY "${scene_fixtures}")

add_subdirectory(Startup)
