cmake_minimum_required(VERSION 3.10)
project(test_wmf)
add_executable(test_wmf
  src/main.cpp
  src/lib/lib.cpp
  src/lib/encoding.cpp
  src/lib/win32.cpp
  src/lib/bitstream.cpp
  src/decoder.cpp
  src/config.cpp
  src/connection.cpp
  src/renderer.cpp
  src/window.cpp
  src/application.cpp
  src/message_manager/message_manager.cpp
  src/message_manager/utility.cpp
  src/serialiser/serialiser.cpp
)
target_compile_options(test_wmf PRIVATE /utf-8 /W4 /std:c++latest)
target_link_libraries(test_wmf PRIVATE
  dxva2 evr mf mfplat mfplay mfreadwrite mfuuid # Windows Media Foundation.
  ws2_32 # Windows Sockets 2.
  d3d12 dxguid d3dcompiler dxgi d3d11 # DirectX.
  iphlpapi
)
target_include_directories(test_wmf PRIVATE src)
target_include_directories(test_wmf SYSTEM BEFORE PRIVATE include)
target_precompile_headers(test_wmf PRIVATE
  src/pch.hpp
)
target_compile_definitions(test_wmf PRIVATE PACKET_HANDLING_PLATFORM_WINDOWS)