add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
  "src/misc.cpp"
  "src/config.cpp"
  "src/tracker.cpp"
  "src/win32.cpp"
)
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "src/pch.hpp")