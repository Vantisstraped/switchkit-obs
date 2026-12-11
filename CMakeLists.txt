cmake_minimum_required(VERSION 3.24)
project(switchkit VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Filled in by build.ps1: OBS source (headers only) and import libs generated
# from the installed obs.dll / obs-frontend-api.dll.
set(OBS_SRC "${CMAKE_SOURCE_DIR}/deps/obs-studio" CACHE PATH "obs-studio source tree")
set(OBS_IMPLIB_DIR "${CMAKE_SOURCE_DIR}/deps/implib" CACHE PATH "import libs for obs.dll")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(switchkit MODULE
  src/plugin-main.cpp
  src/app-audio-dock.cpp
  src/app-audio-dock.hpp
  src/running-apps.cpp
  src/running-apps.hpp
  src/switch-guide.cpp
  src/switch-guide.hpp
  src/settings.cpp
  src/settings.hpp
)

target_include_directories(switchkit PRIVATE
  "${OBS_SRC}/libobs"
  "${OBS_SRC}/frontend/api"
  "${CMAKE_SOURCE_DIR}/deps/gen"
)

target_link_libraries(switchkit PRIVATE
  "${OBS_IMPLIB_DIR}/obs.lib"
  "${OBS_IMPLIB_DIR}/obs-frontend-api.lib"
  Qt6::Core Qt6::Gui Qt6::Widgets
  ole32 version
)

target_compile_definitions(switchkit PRIVATE UNICODE _UNICODE NOMINMAX
  SWITCHKIT_VERSION="${PROJECT_VERSION}")
target_compile_options(switchkit PRIVATE /utf-8 /Zc:__cplusplus /permissive- /W3 /MP)
