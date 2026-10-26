function(set_win32_options)
  add_encoding_to_project()
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/win32/pch.hpp")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32)
endfunction()

function(add_win32_as_library)
  project("win32")
  add_library(${CMAKE_PROJECT_NAME}
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/win32/win32.cpp"
  )
  set_desktop_compile_options()
  set_win32_options()
endfunction()

function(add_win32_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/win32/win32.cpp"
  )
  set_win32_options()
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()