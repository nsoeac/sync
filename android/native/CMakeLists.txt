add_library(${CMAKE_PROJECT_NAME} SHARED
  "src/application.cpp"
  "src/connection.cpp"
  "src/frame_manager.cpp"
  "src/serialiser.cpp"
  "src/utility.cpp"
)
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "src/pch.hpp")
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -Wno-missing-designated-field-initializers -std=c++20 -ferror-limit=5000)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE android log mediandk)