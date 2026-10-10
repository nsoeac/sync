function(add_common_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/message_manager.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/utility.cpp"
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/pch.hpp")
endfunction()