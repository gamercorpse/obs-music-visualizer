cmake_minimum_required(VERSION 3.16)

project(obs-music-visualizer VERSION 1.0.0)

# ---------------------------------------------------------------------------
# OBS Music Visualizer
#   * Captures now-playing track / album metadata from any app that exposes
#     the Windows SMTC (System Media Control / Transport Controls) contract:
#     Spotify, Apple Music, Amazon Music, Windows Media Player, etc.
#   * Provides an audio-reactive FFT visualizer filter for any OBS source.
#   * Provides a "Music Now Playing" browser-less overlay source.
# ---------------------------------------------------------------------------

if(NOT DEFINED LIBOBS_API_DIR)
  set(LIBOBS_API_DIR "" CACHE PATH "Path to libobs headers")
endif()

find_package(libobs REQUIRED)

option(BUILD_UI "Build UI helpers" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD 11)

include_directories(
  ${LIBOBS_INCLUDE_DIR}
  ${LIBOBS_INCLUDE_DIR}/../UI/frontend-utils
  src)

if(MSVC)
  add_compile_options(/utf-8 /W3 /MP)
  add_definitions(-DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS)
  set(OBS_DEPS libobs obs)
else()
  add_compile_options(-Wall -Wextra -fPIC -fvisibility=hidden)
  set(OBS_DEPS obs)
endif()

file(GLOB PLUGIN_SOURCES
  src/plugin-main.cpp
  src/smtc-monitor.cpp
  src/music-text-source.c
  src/visualizer-filter.c)

file(GLOB PLUGIN_HEADERS
  src/smtc-monitor.h
  src/music-text-source.h
  src/visualizer-filter.h)

add_library(obs-music-visualizer MODULE ${PLUGIN_SOURCES} ${PLUGIN_HEADERS})

target_link_libraries(obs-music-visualizer
  ${OBS_DEPS}
  mfplat mfuuid ksuser winmm ole32 dmoguids msdmo)

if(MSVC)
  target_precompile_headers(obs-music-visualizer PRIVATE <windows.h>)
  set_target_properties(obs-music-visualizer PROPERTIES
    PREFIX ""
    SUFFIX ".dll")
else()
  set_target_properties(obs-music-visualizer PROPERTIES
    PREFIX ""
    SUFFIX ".so")
  target_link_libraries(obs-music-visualizer pthread)
endif()

install_target()

set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}")
