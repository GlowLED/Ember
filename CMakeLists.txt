cmake_minimum_required(VERSION 3.20)

project(Ember
    VERSION 0.2.0
    DESCRIPTION "Linux-first DAW for calm, warm music"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(STATUS "Building for Linux")
endif()

include(CTest)
set(EMBER_BUILD_TESTING ${BUILD_TESTING})
set(BUILD_TESTING OFF)
add_subdirectory(third_party/tracktion_engine)
set(BUILD_TESTING ${EMBER_BUILD_TESTING})

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
    configure_file(cmake/CTestCustom.cmake.in ${CMAKE_BINARY_DIR}/CTestCustom.cmake @ONLY)
endif()
