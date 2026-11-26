function(set_desktop_compile_options target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /utf-8 /W4 /std:c++latest)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -std=c++2c)
  endif()
endfunction()

function(set_multiplatform_compile_options target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /utf-8 /W4 /std:c++latest)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -std=c++20)
  endif()
endfunction()

cmake_minimum_required(VERSION 4.5.1 FATAL_ERROR)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ANDROID_BUILD "Build for Android" OFF)

if (ANDROID_BUILD)
  if (NOT DEFINED ENV{NDK})
    message(FATAL_ERROR "The NDK environment variable should be defined and should point to an appropriate NDK path")
  endif()

  set(CMAKE_TOOLCHAIN_FILE "$ENV{NDK}/build/cmake/android.toolchain.cmake" CACHE FILEPATH "Android toolchain file")
  set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
  set(ANDROID_PLATFORM "android-37" CACHE STRING "Android platform")

  set(ANDROID_STUDIO_JNI_DIR "${CMAKE_CURRENT_LIST_DIR}/android/managed/app/libs/${ANDROID_ABI}")
endif()

include("common/common.cmake")
project("sync" CXX)

if (NOT ANDROID_BUILD)
  add_subdirectory("windows")
else()
  add_subdirectory("android/native")
endif()