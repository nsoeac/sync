#pragma once

#include "vector.hpp"

struct Fixed_Point {
    static constexpr Fixed_Point from(int32_t value) {
        Fixed_Point result;
        result.value = value;
        return result;
    }

    static constexpr Fixed_Point from(int64_t value, unsigned fraction_bits) {
        Fixed_Point result;
        int64_t multiplier = 1ll << fraction_bits;
        result.value = value * multiplier;
        return result;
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

    constexpr Fixed_Point operator/(const Fixed_Point &other) const {
        Fixed_Point result;
        result.value = divide(value, other.value);
        return result;
    }

    constexpr Fixed_Point &operator/=(const Fixed_Point &other) {
        value = divide(value, other.value);
        return *this;
    }

    constexpr float to_float() const {
        float result = static_cast<float>(integer(value)) + static_cast<float>(fraction(value)) / MULTIPLIER;
        return result;
    }
private:
    int64_t value = 0;
    static constexpr int64_t MULTIPLIER = 1ll << 32;

    static constexpr int64_t divide(int64_t first, int64_t second) {
        int64_t integers = (first / second) * MULTIPLIER;
        int64_t fractions = first / truncate_round(second, 32);
        int64_t result = integers + fractions;
        return result;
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
        int64_t multiplier = 1ll << fraction_bits;
        int64_t rounding = ((std::abs(integer) & multiplier) ? ((integer > 0) ? 1 : -1) : 0);
        int64_t result = integer / multiplier + rounding;
        return result;
    }

    static constexpr int64_t integer(int64_t fixed_point_integer) {
        int64_t result = fixed_point_integer / MULTIPLIER;
        return result;
    }

    static constexpr int64_t fraction(int64_t fixed_point_integer) {
        int64_t result = fixed_point_integer & 0x8000'0000'FFFF'FFFF;
        return result;
    }
};