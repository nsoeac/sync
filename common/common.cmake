function(set_win32_options target)
  target_compile_definitions(${target} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE)
  target_link_libraries(${target} PRIVATE ws2_32)
endfunction()

function(add_common_as_library target)
  add_library("common" STATIC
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
  target_precompile_headers("common" PUBLIC "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/pch.hpp")
  if(ANDROID_BUILD)
    set_multiplatform_compile_options("common")
    target_sources("common" PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/log/ndk.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/ndk/ndk.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser/ndk.cpp"
    )
  else()
    set_multiplatform_compile_options("common")
    set_win32_options("common")
    target_sources("common" PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/log/win32.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/win32/win32.cpp"
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include/common/serialiser/win32.cpp"
    )
  endif()
  target_include_directories("common" PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/include")
  target_link_libraries(${target} PRIVATE "common")
endfunction()