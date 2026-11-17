# DCO Model 6A as a VST3 instrument, built with the Steinberg VST3 SDK (MIT licence since 3.8).
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   ./get-sdk.sh                      # once: clones the VST3 SDK next to this folder
#   cmake -B build -G Xcode           # or: cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#
# The build links DCO Model 6A.vst3 into ~/Library/Audio/Plug-Ins/VST3 automatically.

cmake_minimum_required(VERSION 3.19)

set(VST3_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/vst3sdk" CACHE PATH "Path to the VST3 SDK (git clone --recursive)")
if(NOT EXISTS "${VST3_SDK_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "VST3 SDK not found at ${VST3_SDK_ROOT}. Run ./get-sdk.sh first, or pass -DVST3_SDK_ROOT=...")
endif()

set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "")   # current Xcode no longer supports older targets
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

# Only the plugin: skip the SDK's examples and hosting samples. VSTGUI draws the panel.
option(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES "" OFF)
option(SMTG_ENABLE_VST3_HOSTING_EXAMPLES "" OFF)
option(SMTG_ENABLE_VSTGUI_SUPPORT "" ON)
option(SMTG_ADD_VST3_UTILITIES "" ON)   # includes the validator, which runs after each build

set(vst3sdk_SOURCE_DIR "${VST3_SDK_ROOT}")
# Objective-C++ must be enabled here, at the top: the SDK's Mac files (.mm) are compiled in several
# subfolders, and a language enabled only inside one of them isn't visible to the others.
if(CMAKE_HOST_APPLE)
    set(DCO_LANGUAGES C CXX OBJC OBJCXX)
else()
    set(DCO_LANGUAGES C CXX)
endif()
project(DCOModel6A VERSION 0.1.0 LANGUAGES ${DCO_LANGUAGES})
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(${vst3sdk_SOURCE_DIR} ${PROJECT_BINARY_DIR}/vst3sdk)
smtg_enable_vst3_sdk()

set(ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Sources/SynthCore")

smtg_add_vst3plugin(DCOModel6A
    PACKAGE_NAME "DCO Model 6A"
    SOURCES_LIST
        source/ids.h
        source/state.h
        source/processor.cpp
        source/controller.cpp
        source/factory.cpp
        source/editor.h
        source/editor.cpp
        ${ENGINE_DIR}/engine/Synth.cpp
        ${ENGINE_DIR}/dcoc.cpp
)
target_include_directories(DCOModel6A PRIVATE ${ENGINE_DIR} ${ENGINE_DIR}/include)
target_link_libraries(DCOModel6A PRIVATE sdk vstgui_support)

if(SMTG_MAC)
    smtg_target_set_bundle(DCOModel6A
        BUNDLE_IDENTIFIER org.dcomodel6a.vst3
        COMPANY_NAME "DCO Model 6A")
endif()
