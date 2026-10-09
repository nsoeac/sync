function(add_serialiser_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/serialiser/serialiser.cpp"
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()