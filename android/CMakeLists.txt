# The Android app's native code (built by Gradle: android/app/build.gradle). The desktop build
# never reads this file, and this file builds nothing of the desktop's app or its Tracktion engine.
cmake_minimum_required(VERSION 3.25)

project(TracksmithAndroid VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(TS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

add_subdirectory(${TS_ROOT}/libs/tracktion_engine/modules/juce ${CMAKE_BINARY_DIR}/juce)

# ---- Libraries shared with the desktop build (same sources, built for the phone) ----
add_library(ts_ebur128 STATIC ${TS_ROOT}/libs/libebur128/ebur128/ebur128.c)
target_include_directories(ts_ebur128 PUBLIC ${TS_ROOT}/libs/libebur128/ebur128)
set_target_properties(ts_ebur128 PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)

file(GLOB TS_LAME_SOURCES ${TS_ROOT}/libs/lame/libmp3lame/*.c)
list(FILTER TS_LAME_SOURCES EXCLUDE REGEX "mpglib_interface\\.c$")
add_library(ts_lame STATIC ${TS_LAME_SOURCES})
target_include_directories(ts_lame PUBLIC ${TS_ROOT}/libs/lame/include
    PRIVATE ${TS_ROOT}/cmake/lame ${TS_ROOT}/libs/lame/libmp3lame)
target_compile_definitions(ts_lame PRIVATE HAVE_CONFIG_H)
target_compile_options(ts_lame PRIVATE -w)
set_target_properties(ts_lame PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)

# ONNX Runtime's Android build (tools/fetch-android.sh), packaged into the APK by Gradle.
set(TS_ORT_DIR ${TS_ROOT}/third_party/onnxruntime/android)
if(NOT EXISTS ${TS_ORT_DIR}/jni/${ANDROID_ABI}/libonnxruntime.so)
    message(FATAL_ERROR "Run tools/fetch-android.sh first (ONNX Runtime for Android)")
endif()
add_library(ts_onnxruntime SHARED IMPORTED)
set_target_properties(ts_onnxruntime PROPERTIES
    IMPORTED_LOCATION ${TS_ORT_DIR}/jni/${ANDROID_ABI}/libonnxruntime.so
    INTERFACE_INCLUDE_DIRECTORIES ${TS_ORT_DIR}/include)

# ---- The app ----
juce_add_gui_app(TracksmithAndroid
    PRODUCT_NAME "Tracksmith"
    COMPANY_NAME "Tracksmith"
    BUNDLE_ID "com.tracksmith.app"
    VERSION ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED TRUE
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE)

# JUCE's Java side loads the native code by this name.
set_target_properties(TracksmithAndroid PROPERTIES OUTPUT_NAME juce_jni)

juce_add_binary_data(TracksmithAndroidAssets
    HEADER_NAME TracksmithAssets.h
    NAMESPACE TracksmithAssets
    SOURCES
        ${TS_ROOT}/assets/logo-256.png
        ${TS_ROOT}/assets/fonts/Inter-Regular.ttf
        ${TS_ROOT}/assets/fonts/Inter-Medium.ttf
        ${TS_ROOT}/assets/fonts/Inter-SemiBold.ttf
        ${TS_ROOT}/assets/fonts/Inter-Bold.ttf
        ${TS_ROOT}/assets/fonts/JetBrainsMono-Medium.ttf
        ${TS_ROOT}/assets/fonts/JetBrainsMono-SemiBold.ttf)

file(GLOB TS_MOBILE_SOURCES CONFIGURE_DEPENDS ${TS_ROOT}/src/mobile/*.cpp)

target_sources(TracksmithAndroid PRIVATE
    ${TS_MOBILE_SOURCES}
    # From the desktop: the built-in effects' sound, karaoke's lyrics, letters, vocal model and
    # voice matching, loudness measurement, take repair and the palette and fonts.
    ${TS_ROOT}/src/effects/Registry.cpp
    ${TS_ROOT}/src/effects/CoreEffects.cpp
    ${TS_ROOT}/src/effects/MoreEffects.cpp
    ${TS_ROOT}/src/effects/dsp/CoreProcessors.cpp
    ${TS_ROOT}/src/effects/dsp/MoreProcessors.cpp
    ${TS_ROOT}/src/karaoke/Lyrics.cpp
    ${TS_ROOT}/src/karaoke/Transliterate.cpp
    ${TS_ROOT}/src/karaoke/VocalSeparator.cpp
    ${TS_ROOT}/src/karaoke/VocalMatch.cpp
    ${TS_ROOT}/src/core/Loudness.cpp
    ${TS_ROOT}/src/core/WavRepair.cpp
    ${TS_ROOT}/src/ui/Theme.cpp)

# src/mobile first, so its JuceHeader.h (JUCE alone, no Tracktion) is the one found.
target_include_directories(TracksmithAndroid PRIVATE
    ${TS_ROOT}/src/mobile
    ${TS_ROOT}/src
    ${TS_ROOT}/libs/signalsmith-stretch/include
    ${TS_ROOT}/libs/signalsmith-linear/include)

target_compile_definitions(TracksmithAndroid PRIVATE
    JUCE_USE_ANDROID_OBOE=1
    JUCE_USE_ANDROID_OPENSLES=0
    JUCE_CONTENT_SHARING=1
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PUSH_NOTIFICATIONS=0
    TS_HAVE_ONNXRUNTIME=1
    TS_KARAOKE_MODEL_PATH="htdemucs_ft_vocals_fp16weights.onnx")

target_link_libraries(TracksmithAndroid PRIVATE
    TracksmithAndroidAssets
    ts_ebur128
    ts_lame
    ts_onnxruntime
    mediandk
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags)
