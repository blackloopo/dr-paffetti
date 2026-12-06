cmake_minimum_required(VERSION 3.22)
project(DrPaffetti VERSION 0.3.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: cartella passata da fuori (-DJUCE_DIR=...) oppure ./JUCE
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE)

option(DRP_BUILD_PLUGIN "Compila il plugin" ON)
option(DRP_BUILD_TESTS  "Compila il banco di prova (solo Linux)" OFF)

juce_add_binary_data(DRPBinary SOURCES
    Resources/Fonts/PressStart2P-Regular.ttf
    Resources/Fonts/VT323-Regular.ttf)

set(DRP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/FillGenerator.cpp
    Source/Kits.cpp
    Source/SampleScanner.cpp
    Source/PlayedFills.cpp
    Source/AudioFills.cpp)

set(DRP_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0
    DRP_VERSION="${PROJECT_VERSION}")

set(DRP_LIBS
    DRPBinary
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

if(APPLE)
    set(DRP_FORMATS VST3 AU)
else()
    set(DRP_FORMATS VST3)
endif()

if(DRP_BUILD_PLUGIN)
    juce_add_plugin(DrPaffetti
        COMPANY_NAME "Black Loops"
        COMPANY_WEBSITE "https://blackloops.bandcamp.com"
        BUNDLE_ID com.blackloops.drpaffetti
        PLUGIN_MANUFACTURER_CODE Blkl
        PLUGIN_CODE Drpf
        FORMATS ${DRP_FORMATS}
        PRODUCT_NAME "Dr Paffetti"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        VST3_CATEGORIES Instrument Drum)
    target_sources(DrPaffetti PRIVATE ${DRP_SOURCES})
    target_compile_definitions(DrPaffetti PUBLIC ${DRP_DEFS})
    target_link_libraries(DrPaffetti PRIVATE ${DRP_LIBS})
endif()

if(DRP_BUILD_TESTS)
    juce_add_console_app(DRPTest PRODUCT_NAME "DRPTest")
    target_sources(DRPTest PRIVATE ${DRP_SOURCES} Tests/TestMain.cpp)
    target_compile_definitions(DRPTest PRIVATE ${DRP_DEFS} JUCE_ALSA=0 JUCE_JACK=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Dr Paffetti" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1
        JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_VersionString="0.3.0")
    target_link_libraries(DRPTest PRIVATE ${DRP_LIBS})
endif()

if(DRP_BUILD_TESTS)
    juce_add_console_app(DRPDemo PRODUCT_NAME "DRPDemo")
    target_sources(DRPDemo PRIVATE Tests/DemoFills.cpp Source/Kits.cpp Source/FillGenerator.cpp Source/PlayedFills.cpp)
    target_compile_definitions(DRPDemo PRIVATE ${DRP_DEFS} JUCE_ALSA=0 JUCE_JACK=0 JucePlugin_VersionString="demo")
    target_link_libraries(DRPDemo PRIVATE juce::juce_audio_formats juce::juce_audio_basics juce::juce_dsp juce::juce_recommended_config_flags)
endif()

if(DRP_BUILD_TESTS)
    juce_add_console_app(DRPUiTest PRODUCT_NAME "DRPUiTest")
    target_sources(DRPUiTest PRIVATE Tests/UiClickTest.cpp ${DRP_SOURCES})
    target_compile_definitions(DRPUiTest PRIVATE ${DRP_DEFS} JUCE_ALSA=0 JUCE_JACK=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Dr Paffetti" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1
        JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_VersionString="0.3.0")
    target_link_libraries(DRPUiTest PRIVATE ${DRP_LIBS})
endif()
