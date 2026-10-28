#pragma once

template <typename T, typename U>
concept Same_Or_Unsigned_Helper = std::same_as<U, T> || std::same_as<U, std::make_unsigned_t<T>>;

template <typename T, typename... Us>
concept Same_Or_Unsigned = (Same_Or_Unsigned_Helper<T, Us> && ...);

template <typename T, typename U>
concept Arithmetic_Compatible = requires(T t, U u) {
    !std::is_fundamental_v<T>;
    { t + u } -> std::same_as<T>;
    { t - u } -> std::same_as<T>;
    { t * u } -> std::same_as<T>;
    { t / u } -> std::same_as<T>;
};

template <typename T>
struct Vector_2D {
    T x;
    T y;

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_2D operator+(const Vector_2D<U> &other) const {
        Vector_2D result;
        result.x = x + static_cast<T>(other.x);
        result.y = y + static_cast<T>(other.y);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_2D &operator+=(const Vector_2D<U> &other) {
        x += static_cast<T>(other.x);
        y += static_cast<T>(other.y);
        return *this;
    }

    constexpr Vector_2D operator-() const {
        Vector_2D result;
        result.x = -x;
        result.y = -y;
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_2D operator-(const Vector_2D<U> &other) const {
        Vector_2D result;
        result.x = x - static_cast<T>(other.x);
        result.y = y - static_cast<T>(other.y);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_2D &operator-=(const Vector_2D<U> &other) {
        x -= static_cast<T>(other.x);
        y -= static_cast<T>(other.y);
        return *this;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_2D operator*(const Vector_2D &vector, U scalar) {
        Vector_2D result;
        result.x = vector.x * static_cast<T>(scalar);
        result.y = vector.y * static_cast<T>(scalar);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_2D &operator*=(Vector_2D &vector, U scalar) {
        vector.x *= static_cast<T>(scalar);
        vector.y *= static_cast<T>(scalar);
        return vector;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_2D operator/(const Vector_2D &vector, U scalar) {
        Vector_2D result;
        result.x = vector.x / static_cast<T>(scalar);
        result.y = vector.y / static_cast<T>(scalar);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_2D &operator/=(Vector_2D &vector, U scalar) {
        vector.x /= static_cast<T>(scalar);
        vector.y /= static_cast<T>(scalar);
        return vector;
    }

    constexpr bool operator==(const Vector_2D &) const = default;
};

template <typename T>
struct std::formatter<Vector_2D<T>> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const Vector_2D<T> &v, auto &context) const {
        return std::format_to(context.out(), "{{ x: {}, y: {} }}", v.x, v.y);
    }
};

template <typename T>
struct Vector_3D {
    T x;
    T y;
    T z;

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_3D operator+(const Vector_3D<U> &other) const {
        Vector_3D result;
        result.x = x + static_cast<T>(other.x);
        result.y = y + static_cast<T>(other.y);
        result.z = z + static_cast<T>(other.z);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_3D &operator+=(const Vector_3D<U> &other) {
        x += static_cast<T>(other.x);
        y += static_cast<T>(other.y);
        z += static_cast<T>(other.z);
        return *this;
    }

    constexpr Vector_3D operator-() const {
        Vector_3D result;
        result.x = -x;
        result.y = -y;
        result.z = -z;
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_3D operator-(const Vector_3D<U> &other) const {
        Vector_3D result;
        result.x = x - static_cast<T>(other.x);
        result.y = y - static_cast<T>(other.y);
        result.z = z - static_cast<T>(other.z);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_3D &operator-=(const Vector_3D<U> &other) {
        x -= static_cast<T>(other.x);
        y -= static_cast<T>(other.y);
        z -= static_cast<T>(other.z);
        return *this;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_3D operator*(const Vector_3D &vector, U scalar) {
        Vector_3D result;
        result.x = vector.x * static_cast<T>(scalar);
        result.y = vector.y * static_cast<T>(scalar);
        result.z = vector.z * static_cast<T>(scalar);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_3D &operator*=(Vector_3D &vector, U scalar) {
        vector.x *= static_cast<T>(scalar);
        vector.y *= static_cast<T>(scalar);
        vector.z *= static_cast<T>(scalar);
        return vector;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_3D operator/(const Vector_3D &vector, U scalar) {
        Vector_3D result;
        result.x = vector.x / static_cast<T>(scalar);
        result.y = vector.y / static_cast<T>(scalar);
        result.z = vector.z / static_cast<T>(scalar);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_3D &operator/=(Vector_3D &vector, U scalar) {
        vector.x /= static_cast<T>(scalar);
        vector.y /= static_cast<T>(scalar);
        vector.z /= static_cast<T>(scalar);
        return vector;
    }

    constexpr bool operator==(const Vector_3D &) const = default;
};

template <typename T>
struct std::formatter<Vector_3D<T>> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const Vector_3D<T> &v, auto &context) const {
        return std::format_to(context.out(), "{{ x: {}, y: {}, z: {} }}", v.x, v.y, v.z);
    }
};

template <typename T>
struct Vector_4D {
    T x;
    T y;
    T z;
    T w;

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_4D operator+(const Vector_4D<U> &other) const {
        Vector_4D result;
        result.x = x + static_cast<T>(other.x);
        result.y = y + static_cast<T>(other.y);
        result.z = z + static_cast<T>(other.z);
        result.w = w + static_cast<T>(other.w);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_4D &operator+=(const Vector_4D<U> &other) {
        x += static_cast<T>(other.x);
        y += static_cast<T>(other.y);
        z += static_cast<T>(other.z);
        w += static_cast<T>(other.w);
        return *this;
    }

    constexpr Vector_4D operator-() const {
        Vector_4D result;
        result.x = -x;
        result.y = -y;
        result.z = -z;
        result.w = -w;
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_4D operator-(const Vector_4D<U> &other) const {
        Vector_4D result;
        result.x = x - static_cast<T>(other.x);
        result.y = y - static_cast<T>(other.y);
        result.z = z - static_cast<T>(other.z);
        result.w = w - static_cast<T>(other.w);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    constexpr Vector_4D &operator-=(const Vector_4D<U> &other) {
        x -= static_cast<T>(other.x);
        y -= static_cast<T>(other.y);
        z -= static_cast<T>(other.z);
        w -= static_cast<T>(other.w);
        return *this;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_4D operator*(const Vector_4D &vector, U scalar) {
        Vector_4D result;
        result.x = vector.x * static_cast<T>(scalar);
        result.y = vector.y * static_cast<T>(scalar);
        result.z = vector.z * static_cast<T>(scalar);
        result.w = vector.w * static_cast<T>(scalar);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_4D &operator*=(Vector_4D &vector, U scalar) {
        vector.x *= static_cast<T>(scalar);
        vector.y *= static_cast<T>(scalar);
        vector.z *= static_cast<T>(scalar);
        vector.w *= static_cast<T>(scalar);
        return vector;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_4D operator/(const Vector_4D &vector, U scalar) {
        Vector_4D result;
        result.x = vector.x / static_cast<T>(scalar);
        result.y = vector.y / static_cast<T>(scalar);
        result.z = vector.z / static_cast<T>(scalar);
        result.w = vector.w / static_cast<T>(scalar);
        return result;
    }

    template <typename U>
        requires Arithmetic_Compatible<T, U> || Same_Or_Unsigned<T, U>
    friend constexpr Vector_4D &operator/=(Vector_4D &vector, U scalar) {
        vector.x /= static_cast<T>(scalar);
        vector.y /= static_cast<T>(scalar);
        vector.z /= static_cast<T>(scalar);
        vector.w /= static_cast<T>(scalar);
        return vector;
    }

    constexpr bool operator==(const Vector_4D &) const = default;
};

template <typename T>
struct std::formatter<Vector_4D<T>> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const Vector_4D<T> &v, auto &context) const {
        return std::format_to(context.out(), "{{ x: {}, y: {}, z: {}, w: {} }}", v.x, v.y, v.z, v.w);
    }
};

template <typename T>
constexpr T dot(const Vector_2D<T> &first, const Vector_2D<T> &second) {
    T result = first.x * second.x + first.y * second.y;
    return result;
}

template <typename T>
constexpr T dot(const Vector_3D<T> &first, const Vector_3D<T> &second) {
    T result = first.x * second.x + first.y * second.y + first.z * second.z;
    return result;
}

template <typename T>
constexpr T dot(const Vector_4D<T> &first, const Vector_4D<T> &second) {
    T result = first.x * second.x + first.y * second.y + first.z * second.z + first.w * second.w;
    return result;
}

template <typename T>
    requires std::same_as<T, Vector_2D<float>> || std::same_as<T, Vector_3D<float>> || std::same_as<T, Vector_4D<float>>
constexpr T normalise(const T &vector) {
    float magnitude = sqrtf(dot(vector, vector));
    T result = vector;
    result /= magnitude;
    return result;
}

template <typename T>
constexpr Vector_3D<T> cross(const Vector_3D<T> &first, const Vector_3D<T> &second) {
    Vector_3D<T> result;
    result.x = first.y * second.z - first.z * second.y;
    result.y = first.z * second.x - first.x * second.z;
    result.z = first.x * second.y - first.y * second.x;
    return result;
}