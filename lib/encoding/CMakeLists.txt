add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
)
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
add_encoding_to_project()