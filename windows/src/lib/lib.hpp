#pragma once

#include "win32.hpp"
#include "bitstream.hpp"

std::vector<char>::iterator find_next_line_ending(std::vector<char> &buffer, std::vector<char>::iterator it);
std::vector<std::span<const char>> read_lines(std::span<const char> buffer);
std::vector<std::byte> read_file(std::string_view filepath);
std::string_view get_extension(std::string_view path);