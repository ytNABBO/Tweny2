cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED TWENY2_PROJECT_NAME OR NOT TWENY2_PROJECT_NAME MATCHES "^[A-Za-z0-9][A-Za-z0-9_-]*$")
    message(FATAL_ERROR "Set TWENY2_PROJECT_NAME to a name that starts with a letter or digit and uses only letters, digits, underscores, and hyphens.")
endif()
if(NOT DEFINED TWENY2_PROJECT_DIR OR TWENY2_PROJECT_DIR STREQUAL "")
    message(FATAL_ERROR "Set TWENY2_PROJECT_DIR to the destination directory for the new game.")
endif()

get_filename_component(TWENY2_ENGINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
get_filename_component(project_directory "${TWENY2_PROJECT_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
if((EXISTS "${project_directory}" OR IS_SYMLINK "${project_directory}") AND NOT IS_DIRECTORY "${project_directory}")
    message(FATAL_ERROR "Destination '${project_directory}' must be a directory.")
endif()

set(starter_files CMakeLists.txt main.cpp)
foreach(starter_file IN LISTS starter_files)
    set(output "${project_directory}/${starter_file}")
    if(EXISTS "${output}" OR IS_SYMLINK "${output}")
        message(FATAL_ERROR "The starter cannot overwrite '${output}'. Choose another destination.")
    endif()
endforeach()

file(MAKE_DIRECTORY "${project_directory}")
foreach(starter_file IN LISTS starter_files)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/starter/${starter_file}.in"
                   "${project_directory}/${starter_file}" @ONLY)
endforeach()
message(STATUS "Created ${TWENY2_PROJECT_NAME} in '${project_directory}'.")
