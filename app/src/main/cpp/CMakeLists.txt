cmake_minimum_required(VERSION 3.22.1)
project("sync_native")
add_library(${CMAKE_PROJECT_NAME} SHARED
  sync.cpp
  utility.cpp
  connection.cpp
  connection_message.cpp
  message_manager/message_manager.cpp
  message_manager/utility.cpp
)
target_link_libraries(${CMAKE_PROJECT_NAME}
  android
  mediandk
  log
)
