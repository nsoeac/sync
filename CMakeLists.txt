cmake_minimum_required(VERSION 3.13)

include("lib/encoding/encoding.cmake")
include("lib/win32/win32.cmake")

project("encoding_test")
add_subdirectory("lib/encoding")

project("win32_test")
add_subdirectory("lib/win32")
add_encoding_to_project()

project("sync")
add_subdirectory("windows")
add_encoding_to_project()
add_win32_to_project()

project("build-helper")
add_subdirectory("build-helper")
add_encoding_to_project()
add_win32_to_project()