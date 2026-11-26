add_executable(${CMAKE_PROJECT_NAME}
  "src/main.cpp"
  "src/lib/lib.cpp"
  "src/lib/win32.cpp"
  "src/decoder.cpp"
  "src/renderer/renderer.cpp"
  "src/window.cpp"
  "src/font/font.cpp"
  "src/font/rasterisation.cpp"
  "src/renderer/pipelines.cpp"
  "src/renderer/text.cpp"
  "src/application/application.cpp"
  "src/application/text_field.cpp"
  "src/application/layout/base.cpp"
  "src/application/layout/layout.cpp"
  "src/renderer/nv12.cpp"
  "src/renderer/maths.cpp"
  "src/renderer/render.cpp"
  "src/timing.cpp"
)
set_desktop_compile_options(${CMAKE_PROJECT_NAME})
add_common_as_library(${CMAKE_PROJECT_NAME})
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE
  dxva2 evr mf mfplat mfplay mfreadwrite mfuuid # Windows Media Foundation.
  ws2_32 # Windows Sockets 2.
  d3d12 dxguid d3dcompiler dxgi d3d11 # DirectX.
  iphlpapi
)
target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM BEFORE PRIVATE include)
target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE "src/pch.hpp")
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
  "DISABLE_FIXED_POINT_FORMATTER"
  "WIN32_LEAN_AND_MEAN"
  "NOMINMAX"
  "UNICODE"
)
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
  "${CMAKE_CURRENT_LIST_DIR}/src/shader"
  $<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>
)