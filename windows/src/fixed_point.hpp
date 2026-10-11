#pragma once

#include "vector.hpp"

struct Fixed_Point {
    constexpr Fixed_Point() : value(0) {}

    constexpr Fixed_Point(int64_t value) : value(value * MULTIPLIER) {}

    constexpr Fixed_Point(int64_t fixed_point_value, unsigned fraction_bits) {
        int64_t multiplier = 1ll << fraction_bits;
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

    constexpr float to_float() const {
        int64_t integer_part = integer(value);
        int64_t raw_fraction = fraction(value);
        float fraction_part = static_cast<float>(raw_fraction) / MULTIPLIER;
        float result = static_cast<float>(integer_part) + fraction_part;
        return result;
    }
private:
    int64_t value;
    static constexpr int64_t MULTIPLIER = 1ll << 32;
    static constexpr int64_t FRACTION_MASK = 0x0000'0000'FFFF'FFFF;

    static constexpr int64_t divide(int64_t first, int64_t second) {
        int64_t integers = (first / second) * MULTIPLIER;
        int64_t truncated_second = truncate_round(second, 32);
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
        // The fraction parts are 32 bits each. When multiplied together, the result can occupy the sign bit of a 64-bit integer.
        // To get around this, round the second-least-significant bit and then shift the entire number right.
        // When these two numbers are multiplied together, the result has 62 significant bits.

        int64_t first_fraction = fraction(first);
        int64_t second_fraction = fraction(second);
        int64_t first_integer = integer(first);
        int64_t second_integer = integer(second);

        int64_t first_frac_by_second_int = first_fraction * second_integer;
        int64_t first_int_by_second_frac = first_integer * second_fraction;
        int64_t integers = (first_integer * second_integer) * MULTIPLIER;

        int64_t first_fraction_truncated = truncate_round(first_fraction, 1);
        int64_t second_fraction_truncated = truncate_round(second_fraction, 1);
        int64_t fractions = truncate_round(first_fraction_truncated * second_fraction_truncated, 30);
        int64_t result = first_frac_by_second_int + first_int_by_second_frac + integers + fractions;
        return result;
    }

    static constexpr int64_t truncate_round(int64_t integer, unsigned fraction_bits) {
        int64_t rounding_bit_mask = 1ll << (fraction_bits - 1);
        int64_t rounding = ((std::abs(integer) & rounding_bit_mask) ? ((integer > 0) ? 1 : -1) : 0);
        int64_t multiplier = 1ll << fraction_bits;
        int64_t result = integer / multiplier + rounding;
        return result;
    }

    static constexpr int64_t integer(int64_t fixed_point_integer) {
        int64_t unsigned_integer = std::abs(fixed_point_integer) / MULTIPLIER;
        int64_t result = unsigned_integer * ((fixed_point_integer >= 0) ? 1 : -1);
        return result;
    }

    static constexpr int64_t fraction(int64_t fixed_point_integer) {
        int64_t result = (std::abs(fixed_point_integer) & FRACTION_MASK) * ((fixed_point_integer >= 0) ? 1 : -1);
        return result;
    }
};