cmake_minimum_required(VERSION 3.15)
project(RNoiseVST VERSION 1.0.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W3 /MP)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

set(VST2_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vst2sdk")
set(RNNOISE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/rnnoise")

add_library(RNoiseVST SHARED)

target_sources(RNoiseVST PRIVATE
    src/RNoisePlugin.cpp
    src/RNoisePlugin.h
    src/NoiseGate.cpp
    src/NoiseGate.h
    ${RNNOISE_DIR}/src/rnnoise.c
    ${VST2_SDK_DIR}/public.sdk/source/vst2.x/audioeffect.cpp
    ${VST2_SDK_DIR}/public.sdk/source/vst2.x/audioeffectx.cpp
)

target_include_directories(RNoiseVST PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${VST2_SDK_DIR}
    ${VST2_SDK_DIR}/public.sdk/source/vst2.x
    ${RNNOISE_DIR}/include
)

target_compile_definitions(RNoiseVST PRIVATE
    VST_FORCE_DEPRECATED=0
)

set_target_properties(RNoiseVST PROPERTIES
    OUTPUT_NAME "RNoiseVST"
    SUFFIX ".dll"
    PREFIX ""
)

if(MSVC)
    target_compile_definitions(RNoiseVST PRIVATE
        WIN32
        _WINDOWS
        _USRDLL
        RNNOISEVST_EXPORTS
    )
    
    set_target_properties(RNoiseVST PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()
