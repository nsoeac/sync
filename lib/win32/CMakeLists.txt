add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
)
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32)
add_win32_to_project()