# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 jhordies
#
# Self-contained iOS build for ToneWerk Standalone (+ AUv3).
# Invoke with the Xcode generator and CMAKE_SYSTEM_NAME=iOS:
#
#   cmake -B Builds/ios -G Xcode -S ios \
#         -DCMAKE_SYSTEM_NAME=iOS \
#         -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
#         -DCMAKE_OSX_ARCHITECTURES=arm64
#
# No changes to the root CMakeLists.txt are needed or made.

cmake_minimum_required(VERSION 3.25)

set(ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(JUCE_DIR    "${ROOT_DIR}/JUCE")
set(CMAKE_DIR   "${ROOT_DIR}/cmake")
set(ENGINE_DIR  "${ROOT_DIR}/engine")
set(SOURCE_DIR  "${ROOT_DIR}/source")
set(ASSETS_DIR  "${ROOT_DIR}/assets")
set(DEMO_DIR    "${ROOT_DIR}/demo")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_DIR}")

# Version from the VERSION file — stays in sync with upstream automatically.
file(STRINGS "${ROOT_DIR}/VERSION" CURRENT_VERSION LIMIT_COUNT 1)
string(REGEX MATCH "^([0-9]+\\.[0-9]+\\.[0-9]+)" CURRENT_VERSION "${CURRENT_VERSION}")

# PamplejuceVersion does configure_file(VERSION ...) relative to CMAKE_SOURCE_DIR (ios/).
# Give it a VERSION file to find; our version is already set above so the file read is harmless.
configure_file("${ROOT_DIR}/VERSION" "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" COPYONLY)

include(PamplejuceVersion)
# PamplejuceMacOS sets CMAKE_OSX_DEPLOYMENT_TARGET; on iOS the caller sets it
# via -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 before project().
include(PamplejuceMacOS)
include(PamplejuceIOS)
include(JUCEDefaults)

set(PROJECT_NAME "ToneWerk")
set(BUNDLE_ID    "eu.geekaboo.ToneWerk")
set(COMPANY_NAME "Geekaboo")

project(${PROJECT_NAME} VERSION ${CURRENT_VERSION})

include(PamplejuceFunctions)

# Keep the iOS deployment target out of JUCE's host juceaide build.
# Pass an explicit binary directory because JUCE is outside the ios/ source tree.
pamplejuce_add_juce("${JUCE_DIR}" JUCE)

# ── iOS juce_add_plugin options ──────────────────────────────────────────────
set(IOS_OPTIONS)
pamplejuce_ios_plugin_options(IOS_OPTIONS
    IPHONE                  # target both iPhone and iPad
    EXEMPT_ENCRYPTION_ONLY
    BLUETOOTH_TEXT "ToneWerk uses Bluetooth for wireless MIDI keyboards.")

juce_add_plugin("${PROJECT_NAME}"
    ICON_BIG                    "${ROOT_DIR}/packaging/icon.png"
    COMPANY_NAME                "${COMPANY_NAME}"
    BUNDLE_ID                   "${BUNDLE_ID}"
    COPY_PLUGIN_AFTER_BUILD     FALSE
    PLUGIN_MANUFACTURER_CODE    Mi71
    PLUGIN_CODE                 TnWk
    FORMATS                     Standalone AUv3
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    PRODUCT_NAME                "${PROJECT_NAME}"
    ${IOS_OPTIONS})

pamplejuce_ios_auv3_bundle_id("${PROJECT_NAME}" "${BUNDLE_ID}.auvplugin")
pamplejuce_ios_archive_settings("${PROJECT_NAME}")

# Ensure xcodebuild archive populates ApplicationProperties in the xcarchive
# Info.plist. CMake-generated projects default to SKIP_INSTALL=YES / empty
# INSTALL_PATH, which prevents -exportArchive from enumerating distribution
# methods ("expected one {}").
# Only the Standalone app needs SKIP_INSTALL=NO; the AUv3 is embedded inside it.
if (TARGET "${PROJECT_NAME}_Standalone")
    set_target_properties("${PROJECT_NAME}_Standalone" PROPERTIES
        XCODE_ATTRIBUTE_SKIP_INSTALL "NO"
        XCODE_ATTRIBUTE_INSTALL_PATH "/Applications")
endif ()
if (TARGET "${PROJECT_NAME}_AUv3")
    set_target_properties("${PROJECT_NAME}_AUv3" PROPERTIES
        XCODE_ATTRIBUTE_SKIP_INSTALL "YES")
endif ()

# ── Sources ──────────────────────────────────────────────────────────────────
juce_add_binary_data(ToneWerkAssets SOURCES
    "${ASSETS_DIR}/background.jpg"
    "${ASSETS_DIR}/fonts/Inter-Regular.ttf"
    "${ASSETS_DIR}/fonts/Inter-Medium.ttf"
    "${ASSETS_DIR}/fonts/Inter-SemiBold.ttf"
    "${DEMO_DIR}/ToneWerk-Demo.mid"
    "${DEMO_DIR}/ToneWerk-Blues.mid")
set_target_properties(ToneWerkAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Engine static libs (tines, reeds, hybrid, modal, la, soundengines, mk8fx)
# are built by engine/CMakeLists.txt via add_subdirectory below.
# TONEWERK_EMBED_BANK_EXECUTABLE is passed at configure time so engine/
# uses the host-built tool instead of trying to build it for iOS.
add_subdirectory("${ENGINE_DIR}" engine)

file(GLOB_RECURSE TONEWERK_SOURCES "${SOURCE_DIR}/*.cpp")

target_sources("${PROJECT_NAME}" PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/IOSBridge.mm"
    ${TONEWERK_SOURCES})

target_compile_features("${PROJECT_NAME}" PRIVATE cxx_std_20)

target_compile_definitions("${PROJECT_NAME}" PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    TONEWERK_UNOFFICIAL_BUILD=1
    CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    VERSION="${CURRENT_VERSION}"
    PRODUCT_NAME_WITHOUT_VERSION="ToneWerk")

target_link_libraries("${PROJECT_NAME}" PRIVATE
    soundengines
    mk8fx
    ToneWerkAssets
    juce_audio_utils
    juce_audio_processors
    juce_dsp
    juce_gui_basics
    juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
