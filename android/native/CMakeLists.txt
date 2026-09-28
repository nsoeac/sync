cmake_minimum_required(VERSION 3.10)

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
)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
  PACKET_HANDLING_PLATFORM_ANDROID
)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
  src
)

target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -Wno-missing-designated-field-initializers)

find_library(LOG_LIB log)
find_library(MEDIANDK_LIB mediandk)
find_library(ANDROID_LIB android)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${ANDROID_LIB} ${LOG_LIB} ${MEDIANDK_LIB})