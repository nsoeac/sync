add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
  "src/misc.cpp"
  "src/config.cpp"
  "src/tracker.cpp"
  "src/win32.cpp"
)
set_desktop_compile_options()
add_win32_to_project()
add_common_to_project()
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "src/pch.hpp")