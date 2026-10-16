#pragma once

template <typename T>
struct Rect {
    T left;
    T top;
    T right;
    T bottom;

    constexpr Rect() noexcept = default;

    constexpr Rect(T left, T top, T right, T bottom) noexcept : left(left), top(top), right(right), bottom(bottom) {}

    constexpr T width() const {
        return right - left;
    }

    constexpr T height() const {
        return bottom - top;
    }
};