set(TARGET_NAME Ember)

juce_add_gui_app(${TARGET_NAME}
    BUNDLE_ID "com.ember.daw"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Audio recording"
    REQUIRES_FULL_SCREEN FALSE
    PLUGINHOST_AU FALSE
)

juce_generate_juce_header(${TARGET_NAME})

juce_add_binary_data(EmberAssets
    HEADER_NAME EmberAssets.h
    NAMESPACE EmberAssets
    SOURCES
        ../assets/fonts/AtkinsonHyperlegible-Regular.ttf
        ../assets/fonts/AtkinsonHyperlegible-Bold.ttf
        ../assets/fonts/IBMPlexMono-Regular.ttf
        ../assets/icons/play.svg
        ../assets/icons/square.svg
        ../assets/icons/circle.svg
        ../assets/icons/repeat-2.svg
        ../assets/icons/undo-2.svg
        ../assets/icons/redo-2.svg
        ../assets/icons/panel-left.svg
        ../assets/icons/panel-right.svg
        ../assets/icons/panel-bottom.svg
        ../assets/icons/maximize-2.svg
        ../assets/icons/search.svg
        ../assets/icons/audio-waveform.svg
        ../assets/icons/sliders-horizontal.svg
        ../assets/icons/magnet.svg
)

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
        UI/AudioEditorComponent.h
        UI/AudioEditorComponent.cpp
        UI/AudioPartEditorComponent.h
        UI/AudioPartEditorComponent.cpp
        UI/LowerZoneComponent.h
        UI/LowerZoneComponent.cpp
        UI/MixerComponent.h
        UI/MixerComponent.cpp
        UI/StatusBarComponent.h
        UI/StatusBarComponent.cpp
        UI/EmberCommands.h
        UI/ExportDialogComponent.h
        UI/ExportDialogComponent.cpp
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
    EmberAssets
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
