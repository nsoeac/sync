cmake_minimum_required(VERSION 3.13)
project("build-helper" CXX)
add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
  "src/misc.cpp"
  "src/config.cpp"
  "src/tracker.cpp"
)
add_subdirectory("src/lib/encoding")
add_subdirectory("src/lib/win32")
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
  "src"
)
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "src/pch.hpp")