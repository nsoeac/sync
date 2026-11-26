add_library(${CMAKE_PROJECT_NAME} SHARED
  "${CMAKE_CURRENT_LIST_DIR}/src/application.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/src/frame_manager.cpp"
)
add_common_as_library(${CMAKE_PROJECT_NAME})
set_multiplatform_compile_options(${CMAKE_PROJECT_NAME})
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "src/pch.hpp")
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE android log mediandk)

add_custom_command(
  TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ANDROID_STUDIO_JNI_DIR}
  COMMAND ${CMAKE_COMMAND} -E copy
    $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
    "${ANDROID_STUDIO_JNI_DIR}/$<TARGET_FILE_NAME:${CMAKE_PROJECT_NAME}>"
  COMMENT "Copying Android library file..."
)