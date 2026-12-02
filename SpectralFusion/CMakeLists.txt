cmake_minimum_required(VERSION 3.22)
project(SpectralFusion VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()

# ---------------------------------------------------------------- JUCE
# Opzione A: -DJUCE_PATH=/percorso/a/JUCE   (checkout locale, nessun download)
# Opzione B: lascia vuoto, JUCE 8 viene scaricato con FetchContent
set(JUCE_PATH "" CACHE PATH "Percorso di una copia locale di JUCE (vuoto = FetchContent)")
set(JUCE_GIT_TAG "8.0.4" CACHE STRING "Tag di JUCE da scaricare con FetchContent")
option(SF_COPY_AFTER_BUILD "Copia i plugin nelle cartelle di sistema dopo la build" ON)

if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${JUCE_GIT_TAG}
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------- Formati
set(SF_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SF_FORMATS AU)
endif()

juce_add_plugin(SpectralFusion
    COMPANY_NAME                "Personal"
    PLUGIN_MANUFACTURER_CODE    Prsn
    PLUGIN_CODE                 SpFu
    BUNDLE_ID                   com.personal.spectralfusion
    PRODUCT_NAME                "SpectralFusion"
    FORMATS                     ${SF_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     ${SF_COPY_AFTER_BUILD}
    # Categorie VST3: Ableton Live 12/13 le usa per indicizzare il plugin nel browser
    VST3_CATEGORIES             Fx Filter "Pitch Shift"
    AU_MAIN_TYPE                kAudioUnitType_Effect
    # Il plugin dichiara un bus sidechain stereo aggiuntivo (ingresso ausiliario)
    )

target_sources(SpectralFusion PRIVATE
    Source/SpectralEngine.cpp
    Source/PresetManager.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(SpectralFusion PRIVATE Source)

target_compile_definitions(SpectralFusion PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_JACK=0)

target_link_libraries(SpectralFusion
    PRIVATE
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------- Test DSP (senza JUCE)
option(SF_BUILD_TESTS "Compila il test standalone del motore DSP" OFF)
if(SF_BUILD_TESTS)
    add_executable(sf_engine_test tests/engine_test.cpp Source/SpectralEngine.cpp)
    target_include_directories(sf_engine_test PRIVATE Source)
    target_compile_features(sf_engine_test PRIVATE cxx_std_20)
endif()
