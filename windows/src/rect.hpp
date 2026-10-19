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

template <typename T, typename U>
constexpr [[nodiscard]] Rect<T> translate(Rect<T> rect, U x, U y) {
    Rect<T> result;
    result.left = rect.left + static_cast<T>(x);
    result.right = rect.right + static_cast<T>(x);
    result.top = rect.top + static_cast<T>(y);
    result.bottom = rect.bottom + static_cast<T>(y);
    return result;
}

template <typename T, typename U>
constexpr [[nodiscard]] Rect<T> resize(Rect<T> rect, U x, U y) {
    Rect<T> result;
    result.right = rect.left + static_cast<T>(x);
    result.bottom = rect.top + static_cast<T>(y);
    return result;
}