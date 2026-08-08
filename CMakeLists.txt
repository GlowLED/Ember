cmake_minimum_required(VERSION 3.20)

project(Ember
    VERSION 0.1.0
    DESCRIPTION "Linux-first DAW for calm, warm music"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(STATUS "Building for Linux")
endif()

add_subdirectory(third_party/tracktion_engine)
add_subdirectory(src)
