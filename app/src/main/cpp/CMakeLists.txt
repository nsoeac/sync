cmake_minimum_required(VERSION 3.22.1)
project("sync")
add_library(${CMAKE_PROJECT_NAME} SHARED
  sync.cpp
  utility.cpp
)
target_link_libraries(${CMAKE_PROJECT_NAME}
  android
  log
)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES CMAKE_CXX_STANDARD 20)