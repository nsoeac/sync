#pragma once

namespace utf {

namespace detail {

constexpr size_t utf8_code_unit_count(uint32_t code_point) {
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

constexpr size_t utf16_code_unit_count(uint32_t code_point) {
    if ((code_point <= 0xD7FF) || ((code_point >= 0xE000) && (code_point <= 0xFFFF))) {
        return 1;
    } else if ((code_point >= 0x1'0000) && (code_point <= 0x10'FFFF)) {
        return 2;
    } else {
        throw std::runtime_error("Invalid UTF code point");
    }
}

constexpr size_t utf8_code_unit_count(const std::vector<uint32_t> &code_points) {
    size_t count = 0;
    for (uint32_t code_point : code_points) {
        count += utf8_code_unit_count(code_point);
    }
    return count;
}

constexpr size_t utf16_code_unit_count(const std::vector<uint32_t> &code_points) {
    size_t count = 0;
    for (uint32_t code_point : code_points) {
        count += utf16_code_unit_count(code_point);
    }
    return count;
}

constexpr void put(std::string &string, std::string::iterator &it, uint32_t code_point) {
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

constexpr void put(std::wstring &string, std::wstring::iterator &it, uint32_t code_point) {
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

constexpr std::string utf8(const std::vector<uint32_t> &code_points) {
    size_t code_unit_count = utf8_code_unit_count(code_points);
    std::string string;
    string.resize(code_unit_count);
    auto it = string.begin();
    for (uint32_t code_point : code_points) {
        put(string, it, code_point);
    }
    return string;
}

constexpr std::wstring utf16(const std::vector<uint32_t> &code_points) {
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

using namespace detail;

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

constexpr std::wstring convert(std::string_view string) {
    std::vector<uint32_t> code_points = utf::code_points(string);
    std::wstring converted = utf16(code_points);
    return converted;
}

constexpr std::string convert(std::wstring_view string) {
    std::vector<uint32_t> code_points = utf::code_points(string);
    std::string converted = utf8(code_points);
    return converted;
}

}