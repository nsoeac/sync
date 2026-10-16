cmake_minimum_required(VERSION 3.13)

include("lib/encoding/encoding.cmake")
include("lib/common/common.cmake")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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
  add_common_to_project()
else()
  include("lib/ndk/ndk.cmake")

  set(CMAKE_TOOLCHAIN_FILE "$ENV{NDK}/build/cmake/android.toolchain.cmake" CACHE FILEPATH "Android toolchain file")
  set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
  set(ANDROID_PLATFORM "android-37" CACHE STRING "Android platform")

  project("sync")
  add_subdirectory("android/native")
  add_ndk_to_project()
  add_common_to_project()
endif()