set(TEST_TARGET EmberTests)

juce_add_console_app(${TEST_TARGET}
    PRODUCT_NAME "Ember Tests"
)

juce_generate_juce_header(${TEST_TARGET})

target_sources(${TEST_TARGET}
    PRIVATE
        EmberTests.cpp
        ../src/Engine/EmberEngine.h
        ../src/Engine/EmberEngine.cpp
        ../src/Engine/EditHolder.h
        ../src/Engine/EditHolder.cpp
        ../src/Plugins/EmberEffects.h
        ../src/Plugins/EmberEffects.cpp
        ../src/Content/StarterContent.h
        ../src/Content/StarterContent.cpp
)

target_compile_definitions(${TEST_TARGET} PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_MODAL_LOOPS_PERMITTED=1
)

target_include_directories(${TEST_TARGET} PRIVATE ../src)

target_link_libraries(${TEST_TARGET} PRIVATE
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_recommended_warning_flags
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(${TEST_TARGET} PRIVATE "-latomic")
    if(NOT ${CMAKE_HOST_SYSTEM_PROCESSOR} MATCHES "aarch64")
        target_link_options(${TEST_TARGET} PRIVATE "-m64")
    endif()
endif()

add_test(NAME EmberTests COMMAND ${TEST_TARGET})
