cmake_minimum_required(VERSION 3.16)

project(obs-music-visualizer VERSION 0.1.0)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(BUILD_UI "Build with Qt user interface" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# Find libobs / OBS frontends
# ---------------------------------------------------------------------------
if(ENABLE_FRONTEND)
	find_package(obs-studio REQUIRED)
else()
	find_package(Libobs REQUIRED)
endif()

# ---------------------------------------------------------------------------
# Sources
# ---------------------------------------------------------------------------
set(PLUGIN_SOURCES
	src/plugin-main.cpp
	src/smtc-monitor.cpp
	src/music-text-source.c
	src/visualizer-filter.c
)

add_library(obs-music-visualizer MODULE ${PLUGIN_SOURCES})

target_include_directories(obs-music-visualizer PRIVATE
	src
	${LIBOBS_INCLUDE_DIR}
	${LIBOBS_HEADERS_DIR}
)

# C++20 for WinRT/SMTC co_await-free usage; Windows-only plugin.
set_target_properties(obs-music-visualizer PROPERTIES
	C_STANDARD 11
	CXX_STANDARD 20
	CXX_STANDARD_REQUIRED ON
	POSITION_INDEPENDENT_CODE ON
	PREFIX ""
)

target_compile_definitions(obs-music-visualizer PRIVATE
	UNICODE
	_UNICODE
	WIN32
	_WIN32_WINNT=0x0A00
	NOMINMAX
)

target_link_libraries(obs-music-visualizer PRIVATE
	libobs
)

# WinRT: the Windows SDK provides Windows.Media.Control; link the runtime
# libraries needed for C++/WinRT projections.
target_link_libraries(obs-music-visualizer PRIVATE
	windowsapp
	onecore
)

set_target_properties(obs-music-visualizer PROPERTIES
	PREFIX ""
	SUFFIX ".obs-plugin"
)

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
install(TARGETS obs-music-visualizer
	LIBRARY DESTINATION obs-plugins
)

# Locale files
install(DIRECTORY data/locale DESTINATION share/obs-music-visualizer)

# CPack for installers
set(CPACK_PACKAGE_FILE_NAME "obs-music-visualizer-${PROJECT_VERSION}-windows-x64")
include(CPack)
