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
    Rect<T> result{
        rect.left + static_cast<T>(x),
        rect.right + static_cast<T>(x),
        rect.top + static_cast<T>(y),
        rect.bottom + static_cast<T>(y),
    };
    return result;
}

template <typename T, typename U>
constexpr [[nodiscard]] Rect<T> resize(Rect<T> rect, U x, U y) {
    Rect<T> result{
        rect.left,
        rect.top,
        rect.left + static_cast<T>(x),
        rect.top + static_cast<T>(y),
    };
    return result;
}

template <typename U, typename T>
constexpr [[nodiscard]] Rect<U> cast(Rect<T> rect) {
    Rect<U> result{
        static_cast<U>(rect.left),
        static_cast<U>(rect.top),
        static_cast<U>(rect.right),
        static_cast<U>(rect.bottom),
    };
    return result;
}

template <typename T, typename U>
    requires std::same_as<T, U> || std::same_as<T, std::make_signed_t<U>>
constexpr [[nodiscard]] Rect<T> expand(Rect<T> rect, U magnitude) {
    Rect<T> result{
        static_cast<T>(rect.left - magnitude),
        static_cast<T>(rect.top - magnitude),
        static_cast<T>(rect.right + magnitude),
        static_cast<T>(rect.bottom + magnitude),
    };
    return result;
}