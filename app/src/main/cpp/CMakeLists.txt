cmake_minimum_required(VERSION 3.22.1)
project("sync_native")
add_library(${CMAKE_PROJECT_NAME} SHARED
  message_manager/message_manager.cpp
  message_manager/utility.cpp
  application.cpp
  utility.cpp
  connection.cpp
  frame_manager.cpp
)
target_link_libraries(${CMAKE_PROJECT_NAME}
  android
  mediandk
  log
)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
  PACKET_HANDLING_PLATFORM_ANDROID
)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
  .
)
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE
  pch.hpp
  message_manager/pch.hpp
)