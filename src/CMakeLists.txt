set(TARGET_NAME Ember)

juce_add_gui_app(${TARGET_NAME}
    BUNDLE_ID "com.ember.daw"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Audio recording"
    REQUIRES_FULL_SCREEN FALSE
    PLUGINHOST_AU FALSE
)

juce_generate_juce_header(${TARGET_NAME})

target_sources(${TARGET_NAME}
    PRIVATE
        Main.cpp
        MainComponent.h
        MainComponent.cpp
        Engine/EmberEngine.h
        Engine/EmberEngine.cpp
        Engine/EditHolder.h
        Engine/EditHolder.cpp
        UI/TransportBar.h
        UI/TransportBar.cpp
        UI/TitleBarComponent.h
        UI/TitleBarComponent.cpp
        UI/TimelineComponent.h
        UI/TimelineComponent.cpp
        UI/TrackComponent.h
        UI/TrackComponent.cpp
        UI/EmberLookAndFeel.h
        UI/EmberLookAndFeel.cpp
        UI/ContentBrowser.h
        UI/ContentBrowser.cpp
        UI/InspectorComponent.h
        UI/InspectorComponent.cpp
        UI/PianoRollComponent.h
        UI/PianoRollComponent.cpp
        Plugins/SimpleSynth.h
        Plugins/EmberEffects.h
        Plugins/EmberEffects.cpp
        Content/StarterContent.h
        Content/StarterContent.cpp
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_MODAL_LOOPS_PERMITTED=1
)

target_link_libraries(${TARGET_NAME} PRIVATE
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_recommended_warning_flags
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(${TARGET_NAME} PRIVATE "-latomic")
    if(NOT ${CMAKE_HOST_SYSTEM_PROCESSOR} MATCHES "aarch64")
        target_link_options(${TARGET_NAME} PRIVATE "-m64")
    endif()
endif()
