#pragma once

#include <vector>
#include <string>
#include <span>
#include <stdexcept>

namespace utf {

std::wstring convert(std::string_view string);
std::string convert(std::wstring_view string);

}