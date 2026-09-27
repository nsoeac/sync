#pragma once

#include <span>
#include <vector>
#include <string>

std::span<const char> get_span(const char *string);
std::span<const wchar_t> get_span(const wchar_t *string);
std::vector<uint32_t> get_utf8_code_points(std::span<const char> utf8);
std::vector<uint32_t> get_utf16_code_points(std::span<const wchar_t> utf16);
std::string utf16_to_utf8(const wchar_t *utf16_string);
std::string utf16_to_utf8(std::span<const wchar_t> utf16_string);
std::wstring utf8_to_utf16(const char *utf8_string);
std::wstring utf8_to_utf16(std::span<const char> utf8_string);