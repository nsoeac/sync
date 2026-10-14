#include "encoding.hpp"

namespace utf {

namespace {

size_t utf8_code_unit_count(uint32_t code_point) {
    if ((code_point >= 0x00) && (code_point <= 0x7F)) {
        return 1;
    } else if ((code_point >= 0x0080) && (code_point <= 0x07FF)) {
        return 2;
    } else if (((code_point >= 0x0800) && (code_point <= 0xD7FF)) ||
               ((code_point >= 0xE000) && (code_point <= 0xFFFF))) {
        return 3;
    } else if ((code_point >= 0x01'0000) && (code_point <= 0x10'FFFF)) {
        return 4;
    } else {
        throw std::runtime_error("Invalid UTF code point");
    }
}

size_t utf16_code_unit_count(uint32_t code_point) {
    if ((code_point <= 0xD7FF) || ((code_point >= 0xE000) && (code_point <= 0xFFFF))) {
        return 1;
    } else if ((code_point >= 0x1'0000) && (code_point <= 0x10'FFFF)) {
        return 2;
    } else {
        throw std::runtime_error("Invalid UTF code point");
    }
}

size_t utf8_code_unit_count(const std::vector<uint32_t> &code_points) {
    size_t count = 0;
    for (uint32_t code_point : code_points) {
        count += utf8_code_unit_count(code_point);
    }
    return count;
}

size_t utf16_code_unit_count(const std::vector<uint32_t> &code_points) {
    size_t count = 0;
    for (uint32_t code_point : code_points) {
        count += utf16_code_unit_count(code_point);
    }
    return count;
}

void put(std::string &string, std::string::iterator &it, uint32_t code_point) {
    auto remaining = string.end() - it;
    if (remaining <= 0) {
        throw std::runtime_error("Not enough space for UTF-8 code units");
    }

    size_t code_unit_count = utf8_code_unit_count(code_point);
    if (code_unit_count == 1) {
        *it++ = (char)code_point;
        return;
    }

    if (remaining < 2) {
        throw std::runtime_error("Not enough space for UTF-8 code units");
    }

    if (code_unit_count == 2) {
        char first = 0b1100'0000 | ((code_point >> 6) & 0b0001'1111);
        char second = 0b1000'0000 | (code_point & 0b0011'1111);

        *it++ = first;
        *it++ = second;
        return;
    }

    if (remaining < 3) {
        throw std::runtime_error("Not enough space for UTF-8 code units");
    }

    if (code_unit_count == 3) {
        char first = 0b1110'0000 | ((code_point >> 12) & 0b0000'1111);
        char second = 0b1000'0000 | ((code_point >> 6) & 0b0011'1111);
        char third = 0b1000'0000 | (code_point & 0b0011'1111);

        *it++ = first;
        *it++ = second;
        *it++ = third;
        return;
    }

    if (remaining < 4) {
        throw std::runtime_error("Not enough space for UTF-8 code units");
    }

    char first = 0b1111'0000 | ((code_point >> 18) & 0b0000'0111);
    char second = 0b1000'0000 | ((code_point >> 12) & 0b0011'1111);
    char third = 0b1000'0000 | ((code_point >> 6) & 0b0011'1111);
    char fourth = 0b1000'0000 | (code_point & 0b0011'1111);

    *it++ = first;
    *it++ = second;
    *it++ = third;
    *it++ = fourth;
}

void put(std::wstring &string, std::wstring::iterator &it, uint32_t code_point) {
    auto remaining = string.end() - it;
    if (remaining <= 0) {
        throw std::runtime_error("Not enough space for UTF-16 code units");
    }

    size_t code_unit_count = utf16_code_unit_count(code_point);
    if (code_unit_count == 1) {
        *it++ = (wchar_t)code_point;
        return;
    }

    if (remaining < 2) {
        throw std::runtime_error("Not enough space for UTF-16 code units");
    }

    uint32_t subtracted = code_point - 0x10000;
    uint32_t high_10_bits = (subtracted & 0x0F'FC00) >> 10;
    uint32_t low_10_bits = subtracted & 0x03FF;
    wchar_t leading = (wchar_t)(0xD800 + high_10_bits);
    wchar_t trailing = (wchar_t)(0xDC00 + low_10_bits);
    *it++ = leading;
    *it++ = trailing;
}

std::string utf8(const std::vector<uint32_t> &code_points) {
    size_t code_unit_count = utf8_code_unit_count(code_points);
    std::string string;
    string.resize(code_unit_count);
    auto it = string.begin();
    for (uint32_t code_point : code_points) {
        put(string, it, code_point);
    }
    return string;
}

std::wstring utf16(const std::vector<uint32_t> &code_points) {
    size_t code_unit_count = utf16_code_unit_count(code_points);
    std::wstring string;
    string.resize(code_unit_count);
    auto it = string.begin();
    for (uint32_t code_point : code_points) {
        put(string, it, code_point);
    }
    return string;
}

}

std::wstring convert(std::string_view string) {
    std::vector<uint32_t> code_points = utf::code_points(string);
    std::wstring converted = utf16(code_points);
    return converted;
}

std::string convert(std::wstring_view string) {
    std::vector<uint32_t> code_points = utf::code_points(string);
    std::string converted = utf8(code_points);
    return converted;
}

}