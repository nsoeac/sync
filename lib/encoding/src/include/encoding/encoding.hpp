#pragma once

#include <vector>
#include <string>
#include <span>
#include <stdexcept>

namespace utf {

constexpr uint32_t code_point(char first, char second, char third, char fourth) {
    if ((first & 0b1000'0000) == 0) {
        return first;
    }

    if ((second & 0b1100'0000) != 0b1000'0000) {
        throw std::runtime_error("Invalid UTF-8 code units");
    }

    if ((first & 0b1110'0000) == 0b1100'0000) {
        uint32_t code_point = ((first & 0b0001'1111) << 6) | (second & 0b0011'1111);
        if (code_point < (1 << 7)) {
            throw std::runtime_error("Invalid UTF-8 code units");
        }
        return code_point;
    }

    if ((third & 0b1100'0000) != 0b1000'0000) {
        throw std::runtime_error("Invalid UTF-8 code units");
    }

    if ((first & 0b1111'0000) == 0b1110'0000) {
        uint32_t code_point = ((first & 0b0000'1111) << 12) | ((second & 0b0011'1111) << 6) | (third & 0b0011'1111);
        if ((code_point < (1 << 11)) || (((code_point >= 0xD800) && (code_point <= 0xDFFF)))) {
            throw std::runtime_error("Invalid UTF-8 code units");
        }
        return code_point;
    }

    if ((fourth & 0b1100'0000) != 0b1000'0000) {
        throw std::runtime_error("Invalid UTF-8 code units");
    }

    if ((first & 0b1111'1000) == 0b1111'0000) {
        uint32_t code_point = ((first & 0b0000'0111) << 18) | ((second & 0b0011'1111) << 12) | ((third & 0b0011'1111) << 6) | (fourth & 0b0011'1111);
        if ((code_point < (1 << 16)) || (code_point > 0x10'FFFF)) {
            throw std::runtime_error("Invalid UTF-8 code units");
        }
        return code_point;
    }

    throw std::runtime_error("Invalid UTF-8 code units");
}

constexpr uint32_t code_point(wchar_t leading, wchar_t trailing) {
    if ((leading <= 0xD7FF) || ((leading >= 0xE000) && (leading <= 0xFFFF))) {
        return leading;
    }

    if ((leading >= 0xD800) && (leading <= 0xDBFF) &&
        (trailing >= 0xDC00) && (trailing <= 0xDFFF)) {
        uint32_t high_10_bits = leading - 0xD800;
        uint32_t low_10_bits = trailing - 0xDC00;
        uint32_t subtracted = low_10_bits + (high_10_bits << 10);
        uint32_t code_point = subtracted + 0x01'0000;
        return code_point;
    }

    throw std::runtime_error("Invalid UTF-16 surrogate pair");
}

constexpr uint32_t code_point(std::string_view string, std::string_view::iterator &it) {
    auto remaining = string.end() - it;
    if (remaining <= 0) {
        throw std::runtime_error("Can't get code point at end of string");
    }

    char first = *it++;
    if ((first & 0b1000'0000) == 0) {
        return first;
    }

    if (remaining < 2) {
        throw std::runtime_error("Invalid UTF-8 string");
    }

    char second = *it++;
    if ((second & 0b1100'0000) != 0b1000'0000) {
        throw std::runtime_error("Invalid UTF-8 string");
    }

    if ((first & 0b1110'0000) == 0b1100'0000) {
        uint32_t code_point = ((first & 0b0001'1111) << 6) | (second & 0b0011'1111);
        if (code_point < (1 << 7)) {
            throw std::runtime_error("Invalid UTF-8 string");
        }
        return code_point;
    }

    if (remaining < 3) {
        throw std::runtime_error("Invalid UTF-8 string");
    }

    char third = *it++;
    if ((third & 0b1100'0000) != 0b1000'0000) {
        throw std::runtime_error("Invalid UTF-8 string");
    }

    if ((first & 0b1111'0000) == 0b1110'0000) {
        uint32_t code_point = ((first & 0b0000'1111) << 12) | ((second & 0b0011'1111) << 6) | (third & 0b0011'1111);
        if ((code_point < (1 << 11)) || (((code_point >= 0xD800) && (code_point <= 0xDFFF)))) {
            throw std::runtime_error("Invalid UTF-8 string");
        }
        return code_point;
    }

    if (remaining < 4) {
        throw std::runtime_error("Invalid UTF-8 string");
    }

    char fourth = *it++;
    if ((fourth & 0b1100'0000) != 0b1000'0000) {
        throw std::runtime_error("Invalid UTF-8 string");
    }

    if ((first & 0b1111'1000) == 0b1111'0000) {
        uint32_t code_point = ((first & 0b0000'0111) << 18) | ((second & 0b0011'1111) << 12) | ((third & 0b0011'1111) << 6) | (fourth & 0b0011'1111);
        if ((code_point < (1 << 16)) || (code_point > 0x10'FFFF)) {
            throw std::runtime_error("Invalid UTF-8 string");
        }
        return code_point;
    }

    throw std::runtime_error("Invalid UTF-8 string");
}

constexpr uint32_t code_point(std::wstring_view string, std::wstring_view::iterator &it) {
    uint32_t code_point = 0;

    auto remaining = string.end() - it;
    if (remaining <= 0) {
        throw std::runtime_error("Can't get code point at end of string");
    }

    wchar_t leading = *it++;
    if ((leading <= 0xD7FF) || ((leading >= 0xE000) && (leading <= 0xFFFF))) {
        code_point = leading;
        return code_point;
    }

    if (remaining < 2) {
        throw std::runtime_error("Invalid UTF-16 string");
    }

    wchar_t trailing = *it++;
    if ((leading >= 0xD800) && (leading <= 0xDBFF) &&
        (trailing >= 0xDC00) && (trailing <= 0xDFFF)) {
        uint32_t high_10_bits = leading - 0xD800;
        uint32_t low_10_bits = trailing - 0xDC00;
        uint32_t subtracted = low_10_bits + (high_10_bits << 10);
        code_point = subtracted + 0x01'0000;
        return code_point;
    }

    throw std::runtime_error("Invalid UTF-16 surrogate pair");
}

template <typename T>
    requires std::same_as<T, char> || std::same_as<T, wchar_t>
constexpr size_t code_point_count(std::basic_string_view<T> string) {
    size_t count = 0;
    for (auto it = string.begin(); it != string.end(); count++) {
        code_point(string, it);
    }
    return count;
}

template <typename T>
    requires std::same_as<T, char> || std::same_as<T, wchar_t> || std::same_as<T, char16_t>
constexpr std::vector<uint32_t> code_points(std::basic_string_view<T> string) {
    size_t count = code_point_count(string);
    std::vector<uint32_t> code_points;
    code_points.reserve(count);
    for (auto it = string.begin(); it != string.end();) {
        uint32_t code_point = utf::code_point(string, it);
        code_points.push_back(code_point);
    }
    return code_points;
}

std::wstring convert(std::string_view string);
std::string convert(std::wstring_view string);

}