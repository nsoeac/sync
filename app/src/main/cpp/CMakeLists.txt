cmake_minimum_required(VERSION 3.22.1)
project("notsync")
add_library(${CMAKE_PROJECT_NAME} SHARED
  notsync.cpp
  utility.cpp
  connection.cpp
)
target_link_libraries(${CMAKE_PROJECT_NAME}
  android
  mediandk
  log
)
