cmake_minimum_required(VERSION 3.10)
project("message_manager")
add_executable(${CMAKE_PROJECT_NAME}
  src/main.cpp
  src/message_manager/utility.cpp
  src/message_manager/message_manager.cpp
  src/message_manager/utility.cpp
)
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++20) # C++20 for compatibility with Android.
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PACKET_HANDLING_PLATFORM_NONE)