cmake_minimum_required(VERSION 3.13)
project("encoding_test")
add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
)
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
add_subdirectory("src/include/encoding")
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "src/include")