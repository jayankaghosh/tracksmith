cmake_minimum_required(VERSION 3.25)

# One chip per build: Apple Silicon (arm64) and Intel (x86_64) are separate apps, each built for its own
# chip, so neither gives anything up. Without CMAKE_OSX_ARCHITECTURES a build is for this Mac's chip;
# tools/build-release.sh makes both.
if(APPLE)
    if(NOT CMAKE_OSX_ARCHITECTURES)
        execute_process(COMMAND uname -m OUTPUT_VARIABLE TS_THIS_MAC OUTPUT_STRIP_TRAILING_WHITESPACE)
        set(CMAKE_OSX_ARCHITECTURES "${TS_THIS_MAC}" CACHE STRING "arm64 or x86_64" FORCE)
    endif()
    if(NOT CMAKE_OSX_ARCHITECTURES MATCHES "^(arm64|x86_64)$")
        message(FATAL_ERROR "Build for one chip: -DCMAKE_OSX_ARCHITECTURES=arm64 or x86_64")
    endif()
    # Intel's ONNX Runtime (1.23.2) needs macOS 13.4.
    if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
        set(CMAKE_OSX_DEPLOYMENT_TARGET "13.4" CACHE STRING "Minimum macOS version")
    else()
        set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
    endif()
    set(TS_MAC_CHIP ${CMAKE_OSX_ARCHITECTURES})
endif()

project(Tracksmith VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS YES)

add_subdirectory(libs/tracktion_engine/modules/juce)
add_subdirectory(libs/tracktion_engine/modules)

# Sources shared by the app and the tests
set(TS_CORE_SOURCES
    src/core/ProjectFolder.cpp
    src/core/Session.cpp
    src/core/Format.cpp
    src/core/Selection.cpp
    src/core/Snap.cpp
    src/core/PitchDetector.cpp
    src/core/InputTap.cpp
    src/core/DirectMonitor.cpp
    src/core/Loudness.cpp
    src/core/Exporter.cpp
    src/core/LoudnessMeter.cpp
    src/core/LatencyProbe.cpp
    src/drums/DrumPattern.cpp
    src/drums/DrumStyles.cpp
    src/drums/DrumKit.cpp
    src/drums/DrumKitPlugin.cpp
    src/plugins/MachO.cpp
    src/plugins/PluginCatalogue.cpp
    src/plugins/ScanWorker.cpp
    src/karaoke/VocalSeparator.cpp
    src/karaoke/VocalMatch.cpp
    src/karaoke/Lyrics.cpp
    src/karaoke/SongDownload.cpp
    src/karaoke/Transcriber.cpp
    src/karaoke/KaraokeLibrary.cpp
    src/karaoke/Takes.cpp
    src/karaoke/Transliterate.cpp
    src/video/Ffmpeg.cpp
    src/video/VideoProject.cpp
    src/video/AudioSync.cpp
    src/video/FaceFinder.cpp
    src/video/FaceTrack.cpp
    src/video/VideoLook.cpp
    src/video/Proxy.cpp
    src/video/FrameSource.cpp
    src/video/VideoController.cpp
    src/video/VideoExport.cpp
    $<$<PLATFORM_ID:Darwin>:${CMAKE_CURRENT_SOURCE_DIR}/src/video/FaceFinder_mac.mm>
    $<$<NOT:$<PLATFORM_ID:Darwin>>:${CMAKE_CURRENT_SOURCE_DIR}/src/video/FaceFinder_ort.cpp>
    src/effects/Effect.cpp
    src/effects/Registry.cpp
    src/effects/CoreEffects.cpp
    src/effects/MoreEffects.cpp
    src/effects/dsp/CoreProcessors.cpp
    src/effects/dsp/MoreProcessors.cpp
    src/core/DeviceWatcher.cpp
    src/core/WavRepair.cpp
    src/core/InputLevel.cpp
    src/core/ActiveSong.cpp
    src/core/InputPeaks.cpp
    $<$<PLATFORM_ID:Darwin>:${CMAKE_CURRENT_SOURCE_DIR}/src/core/InputLevel_mac.cpp>
    src/core/Recovery.cpp
    src/core/ThreadPriority.cpp
    src/core/Autosaver.cpp
    src/core/Permissions_other.cpp
    $<$<PLATFORM_ID:Darwin>:${CMAKE_CURRENT_SOURCE_DIR}/src/core/Permissions_mac.mm>
    $<$<PLATFORM_ID:Linux>:${CMAKE_CURRENT_SOURCE_DIR}/src/core/LinuxAudio_linux.cpp>
)

set(TS_UI_SOURCES
    src/ui/AudioSettingsPanel.cpp
    src/ui/DeviceBanner.cpp
    src/ui/Theme.cpp
    src/ui/DrumPanel.cpp
    src/ui/PluginPanel.cpp
    src/ui/KaraokeDialog.cpp
    src/ui/Commands.cpp
    src/ui/Widgets.cpp
    src/ui/MixerPanel.cpp
    src/ui/SidePanel.cpp
    src/ui/TunerView.cpp
    src/ui/CalibrationDialog.cpp
    src/ui/ExportDialog.cpp
    src/ui/EffectPanel.cpp
    src/ui/EffectsRack.cpp
    src/ui/TransportBar.cpp
    src/ui/TrackHeader.cpp
    src/ui/ArrangeView.cpp
    src/ui/MainWindow.cpp
    src/ui/SongWindows.cpp
    src/ui/AppContext.cpp
    src/ui/StartScreen.cpp
    src/ui/KaraokeView.cpp
    src/ui/Stage.cpp
    src/ui/SetupWindow.cpp
    src/ui/VideoView.cpp
    src/ui/VideoTimeline.cpp
    src/ui/VideoLookPanel.cpp
)

set(TS_DEFINITIONS
    JUCE_PLUGINHOST_VST3=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1)

if(APPLE)
    list(APPEND TS_DEFINITIONS JUCE_PLUGINHOST_AU=1)
endif()

# Windows: ASIO for the lowest latency, when Steinberg's SDK is given (it can't be redistributed):
#   cmake -B build -DASIO_SDK_DIR=C:/path/to/asiosdk
# Without it the app uses WASAPI (and DirectSound).
set(ASIO_SDK_DIR "" CACHE PATH "Steinberg ASIO SDK folder (Windows only)")
set(TS_ASIO_INCLUDE "")
if(WIN32 AND ASIO_SDK_DIR)
    if(NOT EXISTS ${ASIO_SDK_DIR}/common/iasiodrv.h)
        message(FATAL_ERROR "ASIO_SDK_DIR has no common/iasiodrv.h: ${ASIO_SDK_DIR}")
    endif()
    list(APPEND TS_DEFINITIONS JUCE_ASIO=1)
    set(TS_ASIO_INCLUDE ${ASIO_SDK_DIR}/common)
    message(STATUS "Audio: ASIO enabled")
endif()

# Loudness measurement (EBU R128 / ITU-R BS.1770), MIT licence
add_library(ts_ebur128 STATIC libs/libebur128/ebur128/ebur128.c)
target_include_directories(ts_ebur128 PUBLIC libs/libebur128/ebur128)
if(WIN32)
    target_include_directories(ts_ebur128 PRIVATE libs/libebur128/ebur128/queue)
endif()
# MSVC only declares M_PI with this.
target_compile_definitions(ts_ebur128 PRIVATE $<$<C_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)
set_target_properties(ts_ebur128 PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)

# MP3 encoder (LAME, LGPL): the encoder library only
file(GLOB TS_LAME_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/libs/lame/libmp3lame/*.c)
list(FILTER TS_LAME_SOURCES EXCLUDE REGEX "mpglib_interface\\.c$")
add_library(ts_lame STATIC ${TS_LAME_SOURCES})
target_include_directories(ts_lame PUBLIC libs/lame/include
    PRIVATE cmake/lame libs/lame/libmp3lame)
target_compile_definitions(ts_lame PRIVATE HAVE_CONFIG_H)
if(NOT MSVC)
    target_compile_options(ts_lame PRIVATE -w)
endif()
set_target_properties(ts_lame PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)

set(TS_LIBS
    ts_ebur128
    ts_lame
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# ---- iPhone: its own app and settings, in ios/ (tools/build-ios.sh). Nothing below is used for it. ----
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    include(ios/ios.cmake)
    return()
endif()

set(TS_NEEDS_CURL FALSE)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # JACK (PipeWire's JACK on current Ubuntu) for the lowest latency, ALSA as the fallback.
    # VST3 and LV2 plugins. libcurl for Setup's downloads over HTTPS. SHA-256 inside the app.
    list(REMOVE_ITEM TS_DEFINITIONS JUCE_PLUGINHOST_AU=1 JUCE_USE_CURL=0)
    list(APPEND TS_DEFINITIONS JUCE_JACK=1 JUCE_ALSA=1 JUCE_PLUGINHOST_LV2=1)
    # Tracktion's atomics wider than 16 bytes go through GCC's libatomic.
    list(APPEND TS_LIBS atomic)
    set(TS_NEEDS_CURL TRUE)
endif()

# ---- Karaoke: ONNX Runtime and the vocals model (tools/fetch-karaoke.sh puts them in third_party) ----
if(WIN32)
    set(TS_ORT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/win-x64)
else()
    set(TS_ORT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/${TS_MAC_CHIP})
endif()
set(TS_KARAOKE_MODEL ${CMAKE_CURRENT_SOURCE_DIR}/third_party/models/htdemucs_ft_vocals_fp16weights.onnx)
# Video's face finder on Windows and Linux (the Mac uses Vision); it sits beside the vocals model.
set(TS_YUNET_MODEL ${CMAKE_CURRENT_SOURCE_DIR}/third_party/models/face_detection_yunet_2023mar.onnx)

if(APPLE AND EXISTS ${TS_ORT_DIR}/lib/libonnxruntime.1.dylib AND EXISTS ${TS_KARAOKE_MODEL})
    # Each chip's own runtime, with its own headers (they must match the library's version).
    add_library(ts_onnxruntime SHARED IMPORTED)
    set_target_properties(ts_onnxruntime PROPERTIES
        IMPORTED_LOCATION ${TS_ORT_DIR}/lib/libonnxruntime.1.dylib
        INTERFACE_INCLUDE_DIRECTORIES ${TS_ORT_DIR}/include)
    set(TS_HAVE_ONNXRUNTIME 1)
    message(STATUS "Karaoke: ONNX Runtime and vocals model found")
elseif(WIN32 AND EXISTS ${TS_ORT_DIR}/lib/onnxruntime.dll AND EXISTS ${TS_KARAOKE_MODEL})
    # tools/fetch-karaoke.ps1 puts the x64 runtime here; the .dll is copied next to each exe.
    add_library(ts_onnxruntime SHARED IMPORTED)
    set_target_properties(ts_onnxruntime PROPERTIES
        IMPORTED_LOCATION ${TS_ORT_DIR}/lib/onnxruntime.dll
        IMPORTED_IMPLIB ${TS_ORT_DIR}/lib/onnxruntime.lib
        INTERFACE_INCLUDE_DIRECTORIES ${TS_ORT_DIR}/include)
    set(TS_HAVE_ONNXRUNTIME 1)
    message(STATUS "Karaoke: ONNX Runtime and vocals model found")
else()
    set(TS_HAVE_ONNXRUNTIME 0)
    if(WIN32)
        message(STATUS "Karaoke: run tools/fetch-karaoke.ps1 to enable vocal removal")
    else()
        message(STATUS "Karaoke: run tools/fetch-karaoke.sh to enable vocal removal")
    endif()
endif()

# ---- Lyrics by listening: whisper.cpp (libs/whisper.cpp): on the GPU on Apple Silicon, on the CPU on
#      Intel Macs. On Windows, Vulkan when its SDK is installed, else the CPU (AVX2).
#      The model is installed by Setup (or third_party/whisper for development). ----
set(TS_WHISPER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/whisper.cpp)

if((APPLE OR WIN32) AND EXISTS ${TS_WHISPER_DIR}/CMakeLists.txt)
    set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
    # Not tuned to the build machine; on x64 AVX2 is set below (every Windows 11 PC has it).
    set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
    if(APPLE)
        set(GGML_BLAS ON CACHE BOOL "" FORCE)

        if(TS_MAC_CHIP STREQUAL "x86_64")
            # Intel: the CPU, with AVX2 (every Intel Mac on macOS 13.4 has it) and Accelerate.
            set(GGML_METAL OFF CACHE BOOL "" FORCE)
            foreach(option GGML_AVX GGML_AVX2 GGML_FMA GGML_F16C GGML_BMI2)
                set(${option} ON CACHE BOOL "" FORCE)
            endforeach()
        else()
            # Apple Silicon: the GPU.
            set(GGML_METAL ON CACHE BOOL "" FORCE)
            set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
        endif()
    else()
        foreach(option GGML_AVX GGML_AVX2 GGML_FMA GGML_F16C)
            set(${option} ON CACHE BOOL "" FORCE)
        endforeach()
        find_package(Vulkan QUIET COMPONENTS glslc)
        if(Vulkan_FOUND AND Vulkan_GLSLC_EXECUTABLE)
            set(GGML_VULKAN ON CACHE BOOL "" FORCE)
            message(STATUS "Lyrics by listening: on the GPU (Vulkan)")
        else()
            message(STATUS "Lyrics by listening: on the CPU (install the Vulkan SDK for the GPU)")
        endif()
    endif()
    # Built into the app, not as libraries beside it (whisper.cpp's own option would make them shared).
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${TS_WHISPER_DIR} ${CMAKE_BINARY_DIR}/whisper EXCLUDE_FROM_ALL)

    set(TS_HAVE_WHISPER 1)
    message(STATUS "Lyrics by listening: whisper.cpp found")
else()
    set(TS_HAVE_WHISPER 0)
endif()

# ---- Linux x86_64: ONNX Runtime's CUDA build (tools/fetch-karaoke-linux.sh), which runs on an NVIDIA
#      card when CUDA and cuDNN are installed and on the CPU otherwise. whisper.cpp with its backends
#      loaded at run time: the best CPU variant for the machine (AVX2 and up), plus Vulkan or CUDA
#      when the machine has them, so one build runs everywhere and never needs a GPU to start. ----
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(TS_ORT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/linux-x64)
    if(EXISTS ${TS_ORT_DIR}/lib/libonnxruntime.so.1 AND EXISTS ${TS_KARAOKE_MODEL})
        add_library(ts_onnxruntime SHARED IMPORTED)
        set_target_properties(ts_onnxruntime PROPERTIES
            IMPORTED_LOCATION ${TS_ORT_DIR}/lib/libonnxruntime.so.1
            INTERFACE_INCLUDE_DIRECTORIES ${TS_ORT_DIR}/include)
        set(TS_HAVE_ONNXRUNTIME 1)
        message(STATUS "Karaoke: ONNX Runtime and vocals model found")
    else()
        message(STATUS "Karaoke: run tools/fetch-karaoke-linux.sh to enable vocal removal")
    endif()

    if(EXISTS ${TS_WHISPER_DIR}/CMakeLists.txt)
        set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
        set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
        set(GGML_BACKEND_DL ON CACHE BOOL "" FORCE)
        set(GGML_CPU_ALL_VARIANTS ON CACHE BOOL "" FORCE)
        # ggml's own thread pool, not OpenMP's: OpenMP threads spin while waiting, next to the audio thread.
        set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
        find_package(Vulkan QUIET COMPONENTS glslc)
        find_package(SPIRV-Headers QUIET CONFIG)
        if(Vulkan_FOUND AND SPIRV-Headers_FOUND)
            set(TS_VULKAN_READY ON)
        else()
            set(TS_VULKAN_READY OFF)
        endif()
        option(TS_WHISPER_VULKAN "whisper.cpp's Vulkan backend (needs libvulkan-dev, glslc and spirv-headers)" ${TS_VULKAN_READY})
        option(TS_WHISPER_CUDA "whisper.cpp's CUDA backend (needs the CUDA toolkit)" OFF)
        set(GGML_VULKAN ${TS_WHISPER_VULKAN} CACHE BOOL "" FORCE)
        set(GGML_CUDA ${TS_WHISPER_CUDA} CACHE BOOL "" FORCE)
        # Backends loaded at run time have to be shared libraries.
        set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
        add_subdirectory(${TS_WHISPER_DIR} ${CMAKE_BINARY_DIR}/whisper EXCLUDE_FROM_ALL)

        set(TS_HAVE_WHISPER 1)
        message(STATUS "Lyrics by listening: whisper.cpp found (Vulkan ${TS_WHISPER_VULKAN}, CUDA ${TS_WHISPER_CUDA})")
    endif()
endif()

set(TS_WHISPER_TEST_MODEL ${CMAKE_CURRENT_SOURCE_DIR}/third_party/whisper/ggml-base.bin)

function(ts_configure target)
    target_compile_definitions(${target} PRIVATE ${TS_DEFINITIONS})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/signalsmith-stretch/include
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/signalsmith-linear/include ${TS_ASIO_INCLUDE})
    target_link_libraries(${target} PRIVATE ${TS_LIBS})
    target_compile_definitions(${target} PRIVATE TS_HAVE_ONNXRUNTIME=${TS_HAVE_ONNXRUNTIME}
                               TS_KARAOKE_MODEL_PATH="${TS_KARAOKE_MODEL}")
    target_compile_definitions(${target} PRIVATE TS_HAVE_WHISPER=${TS_HAVE_WHISPER}
                               TS_WHISPER_TEST_MODEL="${TS_WHISPER_TEST_MODEL}")
    if(TS_HAVE_WHISPER)
        target_link_libraries(${target} PRIVATE whisper)
    endif()
    if(TS_HAVE_ONNXRUNTIME)
        target_link_libraries(${target} PRIVATE ts_onnxruntime)
        if(APPLE)
            set_target_properties(${target} PROPERTIES BUILD_RPATH "${TS_ORT_DIR}/lib;@executable_path/../Frameworks")
        elseif(WIN32)
            # Next to the exe, so it wins over the older onnxruntime.dll Windows keeps in System32.
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TS_ORT_DIR}/lib/onnxruntime.dll "$<TARGET_FILE_DIR:${target}>"
                VERBATIM)
        endif()
    endif()
    if(APPLE)
        target_compile_options(${target} PRIVATE -fno-aligned-allocation)
        target_link_libraries(${target} PRIVATE "-framework AVFoundation" "-framework Vision" "-framework CoreVideo")
    endif()
    if(MSVC)
        # Sources hold UTF-8 text (lyrics scripts, symbols).
        target_compile_options(${target} PRIVATE /utf-8)
    endif()
endfunction()

# ---- App ----
set(TS_APPLE_APP_OPTIONS "")
if(APPLE)
    # A song folder is a document: Finder shows it as one file, and double-clicking it opens Tracksmith.
    set(TS_PLIST [[<plist><dict>
    <key>CFBundleDocumentTypes</key>
    <array>
        <dict>
            <key>CFBundleTypeName</key><string>Tracksmith Song</string>
            <key>CFBundleTypeRole</key><string>Editor</string>
            <key>LSHandlerRank</key><string>Owner</string>
            <key>LSTypeIsPackage</key><true/>
            <key>LSItemContentTypes</key><array><string>com.tracksmith.song</string></array>
        </dict>
        <dict>
            <key>CFBundleTypeName</key><string>Tracksmith Song File</string>
            <key>CFBundleTypeRole</key><string>Editor</string>
            <key>LSHandlerRank</key><string>Owner</string>
            <key>LSItemContentTypes</key><array><string>com.tracksmith.songfile</string></array>
        </dict>
    </array>
    <key>UTExportedTypeDeclarations</key>
    <array>
        <dict>
            <key>UTTypeIdentifier</key><string>com.tracksmith.song</string>
            <key>UTTypeDescription</key><string>Tracksmith Song</string>
            <key>UTTypeConformsTo</key><array><string>com.apple.package</string><string>public.composite-content</string></array>
            <key>UTTypeTagSpecification</key><dict><key>public.filename-extension</key><array><string>tracksmith</string></array></dict>
        </dict>
        <dict>
            <key>UTTypeIdentifier</key><string>com.tracksmith.songfile</string>
            <key>UTTypeDescription</key><string>Tracksmith Song File</string>
            <key>UTTypeConformsTo</key><array><string>public.xml</string></array>
            <key>UTTypeTagSpecification</key><dict><key>public.filename-extension</key><array><string>tracksmithedit</string></array></dict>
        </dict>
    </array>
    </dict></plist>]])
    set(TS_APPLE_APP_OPTIONS PLUGINHOST_AU TRUE PLIST_TO_MERGE "${TS_PLIST}")
endif()

juce_add_gui_app(Tracksmith
    PRODUCT_NAME "Tracksmith"
    COMPANY_NAME "Tracksmith"
    BUNDLE_ID "com.tracksmith.app"
    VERSION ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Tracksmith needs access to your audio interface to record."
    ${TS_APPLE_APP_OPTIONS}
    ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/assets/logo.png
    NEEDS_CURL ${TS_NEEDS_CURL}
    NEEDS_WEB_BROWSER FALSE)

juce_generate_juce_header(Tracksmith)

juce_add_binary_data(TracksmithAssets
    HEADER_NAME TracksmithAssets.h
    NAMESPACE TracksmithAssets
    SOURCES
        assets/logo-256.png
        assets/fonts/Inter-Regular.ttf
        assets/fonts/Inter-Medium.ttf
        assets/fonts/Inter-SemiBold.ttf
        assets/fonts/Inter-Bold.ttf
        assets/fonts/JetBrainsMono-Medium.ttf
        assets/fonts/JetBrainsMono-SemiBold.ttf)
target_link_libraries(Tracksmith PRIVATE TracksmithAssets)
target_sources(Tracksmith PRIVATE src/Main.cpp ${TS_CORE_SOURCES} ${TS_UI_SOURCES})
ts_configure(Tracksmith)

# Local builds are signed with a stable certificate when there is one, so macOS remembers the
# microphone permission across rebuilds. Set to empty to keep ad-hoc signing.
set(TS_SIGN_IDENTITY "Tracksmith Local Signing" CACHE STRING "Code-signing certificate for local builds")

# The app carries the runtime and the model inside its bundle (before signing, which seals them).
if(APPLE AND TS_HAVE_ONNXRUNTIME)
    # The app only ever loads the runtime from inside itself, so a broken bundle can't go unnoticed.
    set_target_properties(Tracksmith PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "@executable_path/../Frameworks")
    add_custom_command(TARGET Tracksmith POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:Tracksmith>/Frameworks" "$<TARGET_BUNDLE_CONTENT_DIR:Tracksmith>/Resources/Models"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TS_ORT_DIR}/lib/libonnxruntime.1.dylib "$<TARGET_BUNDLE_CONTENT_DIR:Tracksmith>/Frameworks/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TS_KARAOKE_MODEL} "$<TARGET_BUNDLE_CONTENT_DIR:Tracksmith>/Resources/Models/"
        VERBATIM)
endif()

# On Windows the model sits in Models next to the exe (the runtime is copied by ts_configure).
if(WIN32 AND TS_HAVE_ONNXRUNTIME)
    add_custom_command(TARGET Tracksmith POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Tracksmith>/Models"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TS_KARAOKE_MODEL} "$<TARGET_FILE_DIR:Tracksmith>/Models/"
        VERBATIM)
    if(EXISTS ${TS_YUNET_MODEL})
        add_custom_command(TARGET Tracksmith POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TS_YUNET_MODEL} "$<TARGET_FILE_DIR:Tracksmith>/Models/"
            VERBATIM)
    endif()
endif()

if(APPLE AND TS_SIGN_IDENTITY)
    add_custom_command(TARGET Tracksmith POST_BUILD
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tools/sign-local.sh "${TS_SIGN_IDENTITY}" "$<TARGET_BUNDLE_DIR:Tracksmith>"
        VERBATIM)
endif()

# ---- Tests ----
juce_add_console_app(TracksmithTests PRODUCT_NAME "TracksmithTests")
juce_generate_juce_header(TracksmithTests)
file(GLOB TS_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
target_sources(TracksmithTests PRIVATE ${TS_TEST_SOURCES} ${TS_CORE_SOURCES} src/ui/Commands.cpp)
target_include_directories(TracksmithTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_compile_definitions(TracksmithTests PRIVATE TS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
ts_configure(TracksmithTests)

# ---- Snapshot tool (renders the window off-screen for visual checks) ----
juce_add_console_app(TracksmithSnapshot PRODUCT_NAME "TracksmithSnapshot")
juce_generate_juce_header(TracksmithSnapshot)
target_sources(TracksmithSnapshot PRIVATE tools/Snapshot.cpp tools/DemoSong.cpp ${TS_CORE_SOURCES} ${TS_UI_SOURCES})
target_link_libraries(TracksmithSnapshot PRIVATE TracksmithAssets)
ts_configure(TracksmithSnapshot)

# ---- Linux: where a development build finds whisper.cpp's backends (an AppImage has them beside the app) ----
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TS_HAVE_WHISPER)
    foreach(t Tracksmith TracksmithTests TracksmithSnapshot)
        target_compile_definitions(${t} PRIVATE TS_GGML_BACKEND_DIR="${CMAKE_BINARY_DIR}/bin")
    endforeach()
endif()
