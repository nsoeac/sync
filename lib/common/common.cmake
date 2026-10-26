function(add_encoding_as_library)
  project("encoding" CXX)
  add_library(${CMAKE_PROJECT_NAME}
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/encoding/encoding.cpp"
  )
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/encoding/pch.hpp")
  set_multiplatform_compile_options()
endfunction()

function(add_encoding_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/encoding/encoding.hpp"
  )
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/encoding/pch.hpp")
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()

function(add_common_as_library)
  project("common" CXX)
  add_library(${CMAKE_PROJECT_NAME}
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/message_manager.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/utility.cpp"
  )
  if(MSVC)
    set_desktop_compile_options()
  else()
    set_multiplatform_compile_options()
  endif()
  add_logging_to_project()
  add_encoding_to_project()
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/pch.hpp")
endfunction()

function(add_common_to_project)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/message_manager.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/utility.cpp"
  )
  add_logging_to_project()
  add_encoding_to_project()
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/pch.hpp")
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()

function(add_logging_as_library)
  project("logging" CXX)
  if(MSVC)
    add_library(${CMAKE_PROJECT_NAME}
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/logging_windows.cpp"
    )
    target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/pch_windows.hpp")
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++latest)
  else()
    add_library(${CMAKE_PROJECT_NAME}
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/logging_android.cpp"
    )
    target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/pch_android.hpp")
    set_multiplatform_compile_options()
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE log)
  endif()
endfunction()

function(add_logging_to_project)
  if(MSVC)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/logging_windows.cpp"
    )
    target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/pch_windows.hpp")
  else()
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/logging_android.cpp"
    )
    target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/logging/pch_android.hpp")
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE log)
  endif()
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()