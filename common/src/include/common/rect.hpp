#pragma once

#include "vector.hpp"

template <typename T>
struct Rect {
    T left;
    T top;
    T right;
    T bottom;

    constexpr Rect() noexcept = default;

    template <typename U, typename V, typename W, typename X>
        requires Same_Or_Unsigned<T, U, V, W, X>
    constexpr Rect(U left, V top, W right, X bottom) noexcept :
        left(static_cast<T>(left)),
        top(static_cast<T>(top)),
        right(static_cast<T>(right)),
        bottom(static_cast<T>(bottom)) {}

    [[nodiscard]] constexpr T width() const {
        return right - left;
    }

    [[nodiscard]] constexpr T height() const {
        return bottom - top;
    }

    constexpr void translate(T x, T y) {
        left += x;
        right += x;
        top += y;
        bottom += y;
    }

    constexpr void translate_x(T x) {
        left += x;
        right += x;
    }

    constexpr void translate_y(T y) {
        top += y;
        bottom += y;
    }
};

template <typename T, typename U>
[[nodiscard]] constexpr Rect<T> translate(Rect<T> rect, U x, U y) {
    Rect<T> result{
        rect.left + static_cast<T>(x),
        rect.top + static_cast<T>(y),
        rect.right + static_cast<T>(x),
        rect.bottom + static_cast<T>(y),
    };
    return result;
}

template <typename T, typename U>
[[nodiscard]] constexpr Rect<T> resize(Rect<T> rect, U x, U y) {
    Rect<T> result{
        rect.left,
        rect.top,
        rect.left + static_cast<T>(x),
        rect.top + static_cast<T>(y),
    };
    return result;
}

template <typename U, typename T>
[[nodiscard]] constexpr Rect<U> cast(Rect<T> rect) {
    Rect<U> result{
        static_cast<U>(rect.left),
        static_cast<U>(rect.top),
        static_cast<U>(rect.right),
        static_cast<U>(rect.bottom),
    };
    return result;
}

template <typename T, typename U>
    requires Same_Or_Unsigned<T, U>
[[nodiscard]] constexpr Rect<T> expand(Rect<T> rect, U magnitude) {
    Rect<T> result{
        static_cast<T>(rect.left - magnitude),
        static_cast<T>(rect.top - magnitude),
        static_cast<T>(rect.right + magnitude),
        static_cast<T>(rect.bottom + magnitude),
    };
    return result;
}

template <typename T>
[[nodiscard]] constexpr bool contains(Rect<T> rect, Vector_2D<T> point) {
    if ((rect.left <= point.x) && (point.x < rect.right)) {
        if ((rect.top <= point.y) && (point.y < rect.bottom)) {
            return true;
        }
    }
    return false;
}

template <typename T, typename U>
    requires Same_Or_Unsigned<T, U>
[[nodiscard]] constexpr Rect<T> shrink(Rect<T> rect, U magnitude) {
    Rect<T> result;
    result.left = rect.left + static_cast<T>(magnitude);
    result.top = rect.top + static_cast<T>(magnitude);
    result.right = rect.right - static_cast<T>(magnitude);
    result.bottom = rect.bottom - static_cast<T>(magnitude);
    return result;
}

template <typename T>
struct std::formatter<Rect<T>> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Rect<T> &rect, auto &context) const {
        return std::format_to(context.out(), "{{ left: {}, top: {}, right: {}, bottom: {} }}", rect.left, rect.top, rect.right, rect.bottom);
    }
};