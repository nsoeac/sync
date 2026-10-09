function(add_message_manager_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/message-manager/message_manager.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/message-manager/utility.cpp"
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()