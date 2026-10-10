cmake_minimum_required(VERSION 3.13)

include("lib/encoding/encoding.cmake")
include("lib/common/common.cmake")

if (CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
  include("lib/win32/win32.cmake")

  project("encoding_test")
  add_subdirectory("lib/encoding")

  project("win32_test")
  add_subdirectory("lib/win32")
  add_encoding_to_project()

  project("sync")
  add_subdirectory("windows")
  add_encoding_to_project()
  add_win32_to_project()
  add_common_to_project()

  project("build-helper")
  add_subdirectory("build-helper")
  add_encoding_to_project()
  add_win32_to_project()
else()
  include("lib/ndk/ndk.cmake")

  set(CMAKE_TOOLCHAIN_FILE "$ENV{NDK}/build/cmake/android.toolchain.cmake" CACHE FILEPATH "Android toolchain file")
  set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
  set(ANDROID_PLATFORM "android-37" CACHE STRING "Android platform")

  project("sync")
  add_subdirectory("android/native")

  add_library(${CMAKE_PROJECT_NAME} SHARED)
  target_sources(${CMAKE_PROJECT_NAME}
    "android/native/src/application.cpp"
    "android/native/src/utility.cpp"
    "android/native/src/connection.cpp"
    "android/native/src/frame_manager.cpp"
    "android/native/src/serialiser/platform.cpp"
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "android/native/src")

  target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -Wno-missing-designated-field-initializers -std=c++20)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE android log mediandk)
  add_common_to_project()
  add_ndk_to_project()
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "android/native/src/pch.hpp")
endif()