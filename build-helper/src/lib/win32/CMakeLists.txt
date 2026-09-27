target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "win32.cpp"
)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE shell32 kernel32)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
  NOMINMAX
  UNICODE
)