cmake_minimum_required(VERSION 3.13)

include("lib/encoding/encoding.cmake")

project("sync")
add_subdirectory("windows")
add_encoding_to_project()

project("build-helper")
add_subdirectory("build-helper")
add_encoding_to_project()