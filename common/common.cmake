function(set_win32_options)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32)
endfunction()

function(add_common_sources)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/message_manager/message_manager.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser/serialiser.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser/base.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/encoding/encoding.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/thread.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/synchronisation.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/connection/connection.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/connection/stub.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/stream.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/application/config.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/application/request.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/application/event.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/allocator/allocator.cpp"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/networking.cpp"
  )
  if(ANDROID_BUILD)
    set_multiplatform_compile_options()
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/log/ndk.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/ndk/ndk.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser/ndk.cpp"
    )
  else()
    set_desktop_compile_options()
    set_win32_options()
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/log/win32.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/win32/win32.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser/win32.cpp"
    )
  endif()
  target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/pch.hpp")
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
endfunction()

function(add_common_as_library)
  project("common" CXX)
  add_library(${CMAKE_PROJECT_NAME} STATIC)
  add_common_sources()
endfunction()

function(add_common_to_project)
  add_common_sources()
endfunction()