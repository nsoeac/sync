#pragma once

std::vector<uint32_t> get_code_points(std::string_view string);
std::vector<uint32_t> get_code_points(std::wstring_view string);
std::wstring utf8_to_utf16(std::string_view string);
std::string utf16_to_utf8(std::wstring_view string);