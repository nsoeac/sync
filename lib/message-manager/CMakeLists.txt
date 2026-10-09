add_library(${CMAKE_PROJECT_NAME})
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /utf-8 /W4 /std:c++20) # C++20 for compatibility with Android.
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PACKET_HANDLING_PLATFORM_NONE)
add_message_manager_to_project()