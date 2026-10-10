function(add_win32_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/win32/win32.cpp"
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32)
endfunction()