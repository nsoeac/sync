function(add_ndk_as_library)
  project("ndk" CXX)
  add_library(${CMAKE_PROJECT_NAME} SHARED
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/ndk/ndk.cpp"
  )
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/ndk/pch.hpp")
  set_android_compile_options()
endfunction()

function(add_ndk_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/ndk/ndk.cpp"
  )
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/ndk/pch.hpp")
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()