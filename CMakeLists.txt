cmake_minimum_required(VERSION 3.22)

project(Spora VERSION 0.1.0)

# Link the MSVC C/C++ runtime statically (/MT, /MTd), so Spora.exe and
# Spora.vst3 run on PCs without the Visual C++ Redistributable. Set before any
# target (JUCE included) is created. Same approach as Stolon 0.6.12.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# 日本語コメントのため、MSVC でソースを UTF-8 として読む
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_subdirectory(../JUCE JUCE)

juce_add_console_app(SporaMidiMappingTest PRODUCT_NAME "SporaMidiMappingTest")
target_sources(SporaMidiMappingTest PRIVATE Tests/MidiMappingTest.cpp)
target_include_directories(SporaMidiMappingTest PRIVATE Source)
target_compile_definitions(SporaMidiMappingTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SporaMidiMappingTest PRIVATE juce::juce_audio_basics PUBLIC juce::juce_recommended_config_flags)

juce_add_plugin(Spora
    COMPANY_NAME "Halican DSP"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Spra
    PLUGIN_CODE Spr1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Spora")

target_sources(Spora
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/PresetManager.cpp
        # Shared Electronica UI foundation, copied from VoxChord (Stolon) commit
        # 1d96141. Product-specific pieces live under Source/UI/Spora.
        Source/UI/Theme/UiColours.h
        Source/UI/Theme/UiMetrics.h
        Source/UI/Theme/UiTypography.h
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.h
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.cpp
        Source/UI/Components/SectionPanel.h
        Source/UI/Components/LevelMeter.h
        Source/UI/Components/LevelMeter.cpp
        Source/UI/Components/ParameterKnob.h
        Source/UI/Components/ParameterKnob.cpp
        Source/UI/Components/ParameterSlider.h
        Source/UI/Components/ParameterSlider.cpp
        Source/UI/Components/ParameterValueLabel.h
        Source/UI/Components/ParameterValueLabel.cpp
        Source/UI/Components/ParameterComboBox.h
        Source/UI/Components/ParameterToggle.h
        Source/UI/Spora/SporaPalette.h
        Source/UI/Spora/SporaLayout.h
        Source/UI/Spora/SporaFader.h
        Source/UI/Spora/SporaFreezeButton.h
        Source/UI/Spora/SporaGlyph.h
        Source/UI/Spora/SporaGlyph.cpp
        Source/UI/Spora/SporaDecoration.h
        Source/UI/Spora/SporaDecoration.cpp
        Source/UI/Spora/PitchIntervalSelector.h
        Source/UI/Spora/PitchIntervalSelector.cpp
        Source/engine/SporaEngine.cpp
        Source/engine/GrainEngine.cpp
        Source/engine/GrainScheduler.cpp
        Source/engine/AgeChain.cpp
        Source/engine/HazeDiffuser.cpp
        Source/engine/FreezeSlots.cpp)

target_include_directories(Spora PRIVATE Source)

target_compile_definitions(Spora_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
target_sources(Spora_Standalone PRIVATE Source/StandaloneApp.cpp Source/StandaloneMidi.cpp Source/StandaloneMidiSettings.cpp)
target_include_directories(Spora_Standalone PRIVATE Source)

target_compile_definitions(Spora
    PUBLIC
        JUCE_ASIO=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Spora
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline self-test harness: drives SporaEngine directly (PLAN §2.0 / §7)
juce_add_console_app(SporaSelfTest PRODUCT_NAME "SporaSelfTest")

target_sources(SporaSelfTest
    PRIVATE
        Tests/SelfTest.cpp
        Source/engine/SporaEngine.cpp
        Source/engine/GrainEngine.cpp
        Source/engine/GrainScheduler.cpp
        Source/engine/AgeChain.cpp
        Source/engine/HazeDiffuser.cpp
        Source/engine/FreezeSlots.cpp)

target_include_directories(SporaSelfTest PRIVATE Source)

target_compile_definitions(SporaSelfTest
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

target_link_libraries(SporaSelfTest
    PRIVATE
        juce::juce_audio_basics
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

# Beta validation harness: lifecycle, realtime C++ allocation, MIDI boundaries,
# long fuzz, and per-block CPU distribution. This is never linked into Spora.
juce_add_console_app(SporaValidationTest PRODUCT_NAME "SporaValidationTest")

target_sources(SporaValidationTest
    PRIVATE
        Tests/ValidationTest.cpp
        Source/engine/SporaEngine.cpp
        Source/engine/GrainEngine.cpp
        Source/engine/GrainScheduler.cpp
        Source/engine/AgeChain.cpp
        Source/engine/HazeDiffuser.cpp
        Source/engine/FreezeSlots.cpp)

target_include_directories(SporaValidationTest PRIVATE Source)

target_compile_definitions(SporaValidationTest
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

target_link_libraries(SporaValidationTest
    PRIVATE
        juce::juce_audio_basics
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

# Offline probe for the Freeze-after-mute issue: drives SporaEngine through
# play -> Freeze ON -> mute -> Freeze OFF -> unmute under several host behaviours.
# Observation only; never linked into Spora.
juce_add_console_app(SporaFreezeMuteProbe PRODUCT_NAME "SporaFreezeMuteProbe")
target_sources(SporaFreezeMuteProbe
    PRIVATE
        Tests/FreezeMuteProbe.cpp
        Source/engine/SporaEngine.cpp
        Source/engine/GrainEngine.cpp
        Source/engine/GrainScheduler.cpp
        Source/engine/AgeChain.cpp
        Source/engine/HazeDiffuser.cpp
        Source/engine/FreezeSlots.cpp)
target_include_directories(SporaFreezeMuteProbe PRIVATE Source)
target_compile_definitions(SporaFreezeMuteProbe
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
target_link_libraries(SporaFreezeMuteProbe
    PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Reference renders for refactoring: fixed inputs through the real processor
# (without its editor), written once and compared byte for byte afterwards.
# Built without LTO, like the other test harnesses.
juce_add_console_app(SporaGoldenRender PRODUCT_NAME "SporaGoldenRender")
target_sources(SporaGoldenRender
    PRIVATE
        Tests/GoldenRender.cpp
        Source/PluginProcessor.cpp
        Source/PresetManager.cpp
        Source/engine/SporaEngine.cpp
        Source/engine/GrainEngine.cpp
        Source/engine/GrainScheduler.cpp
        Source/engine/AgeChain.cpp
        Source/engine/HazeDiffuser.cpp
        Source/engine/FreezeSlots.cpp)
target_include_directories(SporaGoldenRender PRIVATE Source)
target_compile_definitions(SporaGoldenRender
    PRIVATE
        SPORA_HEADLESS_PROCESSOR_TEST=1
        JucePlugin_Name="SporaGoldenRender"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(SporaGoldenRender
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Processor-wrapper validation without constructing the GUI. Product builds do not
# define SPORA_HEADLESS_PROCESSOR_TEST and retain their normal editor path.
juce_add_console_app(SporaProcessorTest PRODUCT_NAME "SporaProcessorTest")

target_sources(SporaProcessorTest
    PRIVATE
        Tests/ProcessorTest.cpp
        Tests/StandaloneMidiTest.cpp
        Source/StandaloneMidi.cpp
        Source/StandaloneMidiSettings.cpp
        Source/PluginProcessor.cpp
        Source/PresetManager.cpp
        # StandaloneMidiTest builds a real MidiMappingPanel, which now styles
        # itself with the shared LookAndFeel. The editor is still excluded from
        # this target by SPORA_HEADLESS_PROCESSOR_TEST.
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.cpp
        Source/engine/SporaEngine.cpp
        Source/engine/GrainEngine.cpp
        Source/engine/GrainScheduler.cpp
        Source/engine/AgeChain.cpp
        Source/engine/HazeDiffuser.cpp
        Source/engine/FreezeSlots.cpp)

target_include_directories(SporaProcessorTest PRIVATE Source)

target_compile_definitions(SporaProcessorTest
    PRIVATE
        SPORA_HEADLESS_PROCESSOR_TEST=1
        JucePlugin_Name="SporaProcessorTest"
        JUCE_ASIO=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(SporaProcessorTest
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags)
