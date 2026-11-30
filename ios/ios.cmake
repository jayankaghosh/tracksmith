# The iPhone app. Included by the top-level CMakeLists.txt only when configuring for iOS:
#   tools/build-ios.sh            (Simulator)
#   tools/build-ios.sh device     (an iPhone, free "Personal Team" signing)
# Its runtime and models come from tools/fetch-ios.sh, into third_party/ios.

set(TS_IOS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ios)
set(TS_IOS_THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ios)

# Signing: your team ID comes from here or from TRACKSMITH_TEAM_ID, never from the repository.
set(TS_IOS_TEAM_ID "$ENV{TRACKSMITH_TEAM_ID}" CACHE STRING "Apple team ID for signing the iPhone app (Xcode > Settings > Accounts)")
# Free teams need a bundle ID nobody else has registered; change it if Xcode says it is taken.
set(TS_IOS_BUNDLE_ID "com.tracksmith.mobile" CACHE STRING "Bundle ID of the iPhone app")

# The engine's sources for the phone: no plugin hosting (iOS has no VST3/AU folders to scan), no Mac-only code.
set(TS_IOS_ENGINE_SOURCES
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
    src/core/InputLevel.cpp
    src/core/InputPeaks.cpp
    src/core/WavRepair.cpp
    src/core/Recovery.cpp
    src/core/Autosaver.cpp
    src/core/ThreadPriority.cpp
    src/drums/DrumPattern.cpp
    src/drums/DrumStyles.cpp
    src/drums/DrumKit.cpp
    src/drums/DrumKitPlugin.cpp
    src/karaoke/VocalSeparator.cpp
    src/karaoke/VocalMatch.cpp
    src/karaoke/Lyrics.cpp
    src/karaoke/SongDownload.cpp
    src/karaoke/Transcriber.cpp
    src/karaoke/KaraokeLibrary.cpp
    src/karaoke/Takes.cpp
    src/karaoke/Transliterate.cpp
    src/effects/Effect.cpp
    src/effects/Registry.cpp
    src/effects/CoreEffects.cpp
    src/effects/MoreEffects.cpp
    src/effects/dsp/CoreProcessors.cpp
    src/effects/dsp/MoreProcessors.cpp)

file(GLOB TS_IOS_APP_SOURCES CONFIGURE_DEPENDS ${TS_IOS_DIR}/src/*.cpp ${TS_IOS_DIR}/src/*.mm ${TS_IOS_DIR}/src/*.h)

# ---- ONNX Runtime for iOS (static xcframework, with the Core ML execution provider) ----
set(TS_IOS_ORT ${TS_IOS_THIRD_PARTY}/onnxruntime.xcframework)
set(TS_KARAOKE_MODEL ${TS_IOS_THIRD_PARTY}/models/htdemucs_ft_vocals_fp16weights.onnx)

if(EXISTS ${TS_IOS_ORT} AND EXISTS ${TS_KARAOKE_MODEL})
    set(TS_HAVE_ONNXRUNTIME 1)
    message(STATUS "iPhone: ONNX Runtime and vocals model found")
else()
    set(TS_HAVE_ONNXRUNTIME 0)
    message(STATUS "iPhone: run tools/fetch-ios.sh to enable vocal removal")
endif()

# ---- whisper.cpp on Metal ----
set(TS_WHISPER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/whisper.cpp)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_METAL ON CACHE BOOL "" FORCE)
set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
set(GGML_BLAS ON CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(${TS_WHISPER_DIR} ${CMAKE_BINARY_DIR}/whisper EXCLUDE_FROM_ALL)
set(TS_HAVE_WHISPER 1)

# ---- App ----
juce_add_gui_app(TracksmithMobile
    PRODUCT_NAME "Tracksmith"
    COMPANY_NAME "Tracksmith"
    BUNDLE_ID ${TS_IOS_BUNDLE_ID}
    VERSION ${PROJECT_VERSION}
    TARGETED_DEVICE_FAMILY 1
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait
    REQUIRES_FULL_SCREEN TRUE
    STATUS_BAR_HIDDEN FALSE
    LAUNCH_STORYBOARD_FILE ${TS_IOS_DIR}/LaunchScreen.storyboard
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Tracksmith records your singing and playing through the microphone or headset."
    BACKGROUND_AUDIO_ENABLED TRUE
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED TRUE
    PLIST_TO_MERGE [[<plist><dict>
        <key>NSAppleMusicUsageDescription</key>
        <string>Tracksmith opens songs from your music library so you can sing along to them.</string>
        <key>UIUserInterfaceStyle</key><string>Dark</string>
    </dict></plist>]]
    ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/assets/logo.png
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE)

juce_generate_juce_header(TracksmithMobile)

juce_add_binary_data(TracksmithMobileAssets
    HEADER_NAME TracksmithAssets.h
    NAMESPACE TracksmithAssets
    SOURCES
        ${CMAKE_SOURCE_DIR}/assets/logo-256.png
        ${CMAKE_SOURCE_DIR}/assets/fonts/Inter-Regular.ttf
        ${CMAKE_SOURCE_DIR}/assets/fonts/Inter-Medium.ttf
        ${CMAKE_SOURCE_DIR}/assets/fonts/Inter-SemiBold.ttf
        ${CMAKE_SOURCE_DIR}/assets/fonts/Inter-Bold.ttf
        ${CMAKE_SOURCE_DIR}/assets/fonts/JetBrainsMono-Medium.ttf
        ${CMAKE_SOURCE_DIR}/assets/fonts/JetBrainsMono-SemiBold.ttf)

target_sources(TracksmithMobile PRIVATE ${TS_IOS_APP_SOURCES} ${TS_IOS_ENGINE_SOURCES})
target_include_directories(TracksmithMobile PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${TS_IOS_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/signalsmith-stretch/include
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/signalsmith-linear/include)
target_compile_definitions(TracksmithMobile PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_VST3=0
    JUCE_CONTENT_SHARING=1
    JUCE_DISABLE_AUDIO_MIXING_WITH_OTHER_APPS=1
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
    TS_HAVE_ONNXRUNTIME=${TS_HAVE_ONNXRUNTIME}
    TS_KARAOKE_MODEL_PATH="${TS_KARAOKE_MODEL}"
    TS_HAVE_WHISPER=${TS_HAVE_WHISPER}
    TS_WHISPER_TEST_MODEL="")
target_compile_options(TracksmithMobile PRIVATE -fno-aligned-allocation)
target_link_libraries(TracksmithMobile PRIVATE
    TracksmithMobileAssets
    ts_ebur128
    ts_lame
    whisper
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
    "-framework AVFoundation"
    "-framework MediaPlayer"
    "-framework AVKit"
    "-framework CoreML"
    "-framework UniformTypeIdentifiers")

if(TS_HAVE_ONNXRUNTIME)
    # A static framework per platform: Xcode picks the Simulator or the iPhone slice for each build.
    target_link_libraries(TracksmithMobile PRIVATE "-framework onnxruntime" "-framework Network" sqlite3)
    set_target_properties(TracksmithMobile PROPERTIES
        "XCODE_ATTRIBUTE_FRAMEWORK_SEARCH_PATHS[sdk=iphoneos*]" "${TS_IOS_ORT}/ios-arm64"
        "XCODE_ATTRIBUTE_FRAMEWORK_SEARCH_PATHS[sdk=iphonesimulator*]" "${TS_IOS_ORT}/ios-arm64_x86_64-simulator")
    # The headers are the same in every slice of the framework.
    target_include_directories(TracksmithMobile PRIVATE ${TS_IOS_ORT}/ios-arm64/onnxruntime.framework/Headers)
    # The vocal model ships inside the app, so karaoke works with no network.
    target_sources(TracksmithMobile PRIVATE ${TS_KARAOKE_MODEL})
    set_source_files_properties(${TS_KARAOKE_MODEL} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_property(TARGET TracksmithMobile APPEND PROPERTY RESOURCE ${TS_KARAOKE_MODEL})
endif()

set_target_properties(TracksmithMobile PROPERTIES
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "16.0"
    XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${TS_IOS_TEAM_ID}"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
    XCODE_ATTRIBUTE_ENABLE_BITCODE NO
    XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC NO)
