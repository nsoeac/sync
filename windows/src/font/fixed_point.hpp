#pragma once

#include "../vector.hpp"

namespace fp {

constexpr unsigned FRACTION_BITS = 32;
constexpr int64_t MULTIPLIER = 1ll << FRACTION_BITS;
constexpr int64_t FRACTION_MASK = 0x0000'0000'FFFF'FFFF;

constexpr int64_t truncate(int64_t fixed_point_value, unsigned fraction_bits) {
    int64_t rounding_bit_mask = 1ll << (fraction_bits - 1);
    int64_t rounding = ((std::abs(fixed_point_value) & rounding_bit_mask) ? ((fixed_point_value > 0) ? 1 : -1) : 0);
    int64_t multiplier = 1ll << fraction_bits;
    int64_t result = fixed_point_value / multiplier + rounding;
    return result;
}

constexpr int64_t truncate(int64_t fixed_point_value) {
    return truncate(fixed_point_value, FRACTION_BITS);
}

constexpr int64_t integer(int64_t fixed_point_integer) {
    int64_t unsigned_integer = std::abs(fixed_point_integer) / MULTIPLIER;
    int64_t result = unsigned_integer * ((fixed_point_integer >= 0) ? 1 : -1);
    return result;
}

constexpr int64_t fraction(int64_t fixed_point_integer) {
    int64_t result = (std::abs(fixed_point_integer) & FRACTION_MASK) * ((fixed_point_integer >= 0) ? 1 : -1);
    return result;
}

struct Fixed_Point {
    int64_t value = 0;

    constexpr Fixed_Point() = default;

    constexpr Fixed_Point(int64_t value) : value(value * MULTIPLIER) {}

    constexpr Fixed_Point(int64_t fixed_point_value, unsigned fraction_bits) {
        int64_t multiplier = 1ll << (FRACTION_BITS - fraction_bits);
        value = fixed_point_value * multiplier;
    }

    constexpr Fixed_Point operator+(const Fixed_Point &other) const {
        Fixed_Point result;
        result.value = value + other.value;
        return result;
    }

    constexpr Fixed_Point &operator+=(const Fixed_Point &other) {
        value += other.value;
        return *this;
    }

    constexpr Fixed_Point operator-(const Fixed_Point &other) const {
        Fixed_Point result;
        result.value = value - other.value;
        return result;
    }

    constexpr Fixed_Point &operator-=(const Fixed_Point &other) {
        value -= other.value;
        return *this;
    }

    constexpr Fixed_Point operator*(const Fixed_Point &other) const {
        Fixed_Point result;
        result.value = multiply(value, other.value);
        return result;
    }

    constexpr Fixed_Point operator*=(const Fixed_Point &other) {
        value = multiply(value, other.value);
        return *this;
    }

    friend constexpr Fixed_Point operator*(const Fixed_Point &fp, int64_t scalar) {
        Fixed_Point result;
        result.value = fp.value * scalar;
        return result;
    }

    constexpr Fixed_Point operator/(const Fixed_Point &other) const {
        Fixed_Point result;
        result.value = divide(value, other.value);
        return result;
    }

    constexpr Fixed_Point &operator/=(const Fixed_Point &other) {
        value = divide(value, other.value);
        return *this;
    }

    constexpr Fixed_Point operator/(int64_t scalar) const {
        Fixed_Point other{ scalar };
        Fixed_Point result = *this / other;
        return result;
    }

    constexpr Fixed_Point &operator/=(int64_t scalar) {
        Fixed_Point other{ scalar };
        value = divide(value, other.value);
        return *this;
    }

    constexpr bool operator==(const Fixed_Point &) const = default;

    constexpr std::strong_ordering operator<=>(const Fixed_Point &other) const {
        if (value < other.value) {
            return std::strong_ordering::less;
        } else if (value == other.value) {
            return std::strong_ordering::equal;
        } else {
            return std::strong_ordering::greater;
        }
    }

    constexpr std::strong_ordering operator<=>(int64_t scalar) const {
        Fixed_Point other{ scalar };
        return *this <=> other;
    }
private:
    static constexpr int64_t divide(int64_t first, int64_t second) {
        int64_t integers = (first / second) * MULTIPLIER;
        int64_t truncated_second = truncate(second);
        if (truncated_second != 0) {
            int64_t fractions_product = first / truncated_second;
            int64_t fractions = (std::abs(fractions_product) & FRACTION_MASK) * ((fractions_product >= 0) ? 1 : -1);
            int64_t result = integers + fractions;
            return result;
        } else {
            return integers;
        }
    }

    static constexpr int64_t multiply(int64_t first, int64_t second) {
        int64_t first_fraction = fraction(first);
        int64_t second_fraction = fraction(second);
        int64_t first_integer = integer(first);
        int64_t second_integer = integer(second);

        int64_t first_frac_by_second_int = first_fraction * second_integer;
        int64_t first_int_by_second_frac = first_integer * second_fraction;
        int64_t integers = (first_integer * second_integer) * MULTIPLIER;

        int64_t first_fraction_truncated = truncate(first_fraction, 1);
        int64_t second_fraction_truncated = truncate(second_fraction, 1);
        int64_t fractions = truncate(first_fraction_truncated * second_fraction_truncated, FRACTION_BITS - (1 * 2));
        int64_t result = first_frac_by_second_int + first_int_by_second_frac + integers + fractions;
        return result;
    }
};

constexpr int64_t integer(Fixed_Point fixed_point) {
    return integer(fixed_point.value);
}

constexpr int64_t fraction(Fixed_Point fixed_point) {
    return fraction(fixed_point.value);
}

constexpr int64_t truncate(Fixed_Point fixed_point) {
    return truncate(fixed_point.value);
}

constexpr int64_t truncate_towards_zero(Fixed_Point fixed_point) {
    int64_t integer_part = integer(fixed_point);
    return integer_part;
}

constexpr int64_t truncate_away_from_zero(Fixed_Point fixed_point) {
    int64_t integer_part = integer(fixed_point);
    int64_t fraction_part = fraction(fixed_point);
    if (fraction_part > 0) {
        integer_part += 1;
    } else if (fraction_part < 0) {
        integer_part -= 1;
    }
    return integer_part;
}

constexpr int64_t truncate_up(Fixed_Point fixed_point) {
    int64_t integer_part = integer(fixed_point);
    int64_t fraction_part = fraction(fixed_point);
    if (fraction_part > 0) {
        integer_part += 1;
    }
    return integer_part;
}

constexpr int64_t truncate_down(Fixed_Point fixed_point) {
    int64_t integer_part = integer(fixed_point);
    int64_t fraction_part = fraction(fixed_point);
    if (fraction_part < 0) {
        integer_part -= 1;
    }
    return integer_part;
}

constexpr Fixed_Point absolute(Fixed_Point fixed_point) {
    Fixed_Point result;
    result.value = std::abs(fixed_point.value);
    return result;
}

}

using Fixed_Point = fp::Fixed_Point;