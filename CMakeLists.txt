function(set_desktop_compile_options)
  if (MSVC)
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
  else()
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -std=c++2c)
  endif()
endfunction()

function(set_multiplatform_compile_options)
  if (MSVC)
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++20)
  else()
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -std=c++20)
  endif()
endfunction()

function(set_android_compile_options)
  target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -std=c++20)
endfunction()

cmake_minimum_required(VERSION 3.13)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ANDROID_BUILD "Build for Android" OFF)

include("lib/common/common.cmake")

if (NOT ANDROID_BUILD)
  add_logging_as_library()
  add_encoding_as_library()
  add_common_as_library()

  include("lib/win32/win32.cmake")
  add_win32_as_library()
  
  project("sync" CXX)
  add_subdirectory("windows")

  project("build-helper")
  add_subdirectory("build-helper")
else()
  if (NOT DEFINED ENV{NDK})
    message(FATAL_ERROR "The NDK environment variable should be defined and should point to an appropriate NDK path")
  endif()

  set(CMAKE_TOOLCHAIN_FILE "$ENV{NDK}/build/cmake/android.toolchain.cmake" CACHE FILEPATH "Android toolchain file")
  set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
  set(ANDROID_PLATFORM "android-37" CACHE STRING "Android platform")

  include("lib/ndk/ndk.cmake")

  project("sync" CXX)
  add_library(${CMAKE_PROJECT_NAME} SHARED
    "android/native/src/application.cpp"
    "android/native/src/connection.cpp"
    "android/native/src/frame_manager.cpp"
    "android/native/src/serialiser.cpp"
    "android/native/src/utility.cpp"
  )
  set_android_compile_options()
  add_common_to_project()
  add_ndk_to_project()
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "android/native/src/pch.hpp")
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE android log mediandk)

  set(ANDROID_STUDIO_JNI_DIR "${CMAKE_CURRENT_LIST_DIR}/android/managed/app/libs/${ANDROID_ABI}")
  add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${ANDROID_STUDIO_JNI_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy
      $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
      "${ANDROID_STUDIO_JNI_DIR}/$<TARGET_FILE_NAME:${CMAKE_PROJECT_NAME}>"
    COMMENT "Copying Android library file..."
  )
endif()