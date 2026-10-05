cmake_minimum_required(VERSION 3.13)

set(CMAKE_TOOLCHAIN_FILE "$ENV{NDK}/build/cmake/android.toolchain.cmake" CACHE FILEPATH "Android toolchain file")
set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
set(ANDROID_PLATFORM "android-37" CACHE STRING "Android platform")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project("sync" CXX)

add_library(${CMAKE_PROJECT_NAME} SHARED
  src/message_manager/message_manager.cpp
  src/message_manager/utility.cpp
  src/application.cpp
  src/utility.cpp
  src/connection.cpp
  src/frame_manager.cpp
  src/serialiser/serialiser.cpp
  src/serialiser/platform.cpp
)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
  PACKET_HANDLING_PLATFORM_ANDROID
)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
  src
)

target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -Wno-missing-designated-field-initializers)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE android log mediandk)
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE src/pch.hpp)