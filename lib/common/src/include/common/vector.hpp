#pragma once

template <typename T>
struct Vector_2D {
    T x;
    T y;

    constexpr Vector_2D operator+(const Vector_2D &other) const {
        Vector_2D result;
        result.x = x + other.x;
        result.y = y + other.y;
        return result;
    }

    constexpr Vector_2D &operator+=(const Vector_2D &other) {
        x += other.x;
        y += other.y;
        return *this;
    }

    constexpr Vector_2D operator-() const {
        Vector_2D result;
        result.x = -x;
        result.y = -y;
        return result;
    }

    constexpr Vector_2D operator-(const Vector_2D &other) const {
        Vector_2D result;
        result.x = x - other.x;
        result.y = y - other.y;
        return result;
    }

    constexpr Vector_2D &operator-=(const Vector_2D &other) {
        x -= other.x;
        y -= other.y;
        return *this;
    }

    friend constexpr Vector_2D operator*(const Vector_2D &vector, T scalar) {
        Vector_2D result;
        result.x = vector.x * scalar;
        result.y = vector.y * scalar;
        return result;
    }

    friend constexpr Vector_2D &operator*=(Vector_2D &vector, T scalar) {
        vector.x *= scalar;
        vector.y *= scalar;
        return vector;
    }

    friend constexpr Vector_2D operator/(const Vector_2D &vector, T scalar) {
        Vector_2D result;
        result.x = vector.x / scalar;
        result.y = vector.y / scalar;
        return result;
    }

    friend constexpr Vector_2D &operator/=(Vector_2D &vector, T scalar) {
        vector.x /= scalar;
        vector.y /= scalar;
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

    constexpr Vector_3D operator+(const Vector_3D &other) const {
        Vector_3D result;
        result.x = x + other.x;
        result.y = y + other.y;
        result.z = z + other.z;
        return result;
    }

    constexpr Vector_3D &operator+=(const Vector_3D &other) {
        x += other.x;
        y += other.y;
        z += other.z;
        return *this;
    }

    constexpr Vector_3D operator-() const {
        Vector_3D result;
        result.x = -x;
        result.y = -y;
        result.z = -z;
        return result;
    }

    constexpr Vector_3D operator-(const Vector_3D &other) const {
        Vector_3D result;
        result.x = x - other.x;
        result.y = y - other.y;
        result.z = z - other.z;
        return result;
    }

    constexpr Vector_3D &operator-=(const Vector_3D &other) {
        x -= other.x;
        y -= other.y;
        z -= other.z;
        return *this;
    }

    friend constexpr Vector_3D operator*(const Vector_3D &vector, T scalar) {
        Vector_3D result;
        result.x = vector.x * scalar;
        result.y = vector.y * scalar;
        result.z = vector.z * scalar;
        return result;
    }

    friend constexpr Vector_3D &operator*=(Vector_3D &vector, T scalar) {
        vector.x *= scalar;
        vector.y *= scalar;
        vector.z *= scalar;
        return vector;
    }

    friend constexpr Vector_3D operator/(const Vector_3D &vector, T scalar) {
        Vector_3D result;
        result.x = vector.x / scalar;
        result.y = vector.y / scalar;
        result.z = vector.z / scalar;
        return result;
    }

    friend constexpr Vector_3D &operator/=(Vector_3D &vector, T scalar) {
        vector.x /= scalar;
        vector.y /= scalar;
        vector.z /= scalar;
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

    constexpr Vector_4D operator+(const Vector_4D &other) const {
        Vector_4D result;
        result.x = x + other.x;
        result.y = y + other.y;
        result.z = z + other.z;
        result.w = w + other.w;
        return result;
    }

    constexpr Vector_4D &operator+=(const Vector_4D &other) {
        x += other.x;
        y += other.y;
        z += other.z;
        w += other.w;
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

    constexpr Vector_4D operator-(const Vector_4D &other) const {
        Vector_4D result;
        result.x = x - other.x;
        result.y = y - other.y;
        result.z = z - other.z;
        result.w = w - other.w;
        return result;
    }

    constexpr Vector_4D &operator-=(const Vector_4D &other) {
        x -= other.x;
        y -= other.y;
        z -= other.z;
        w -= other.w;
        return *this;
    }

    friend constexpr Vector_4D operator*(const Vector_4D &vector, T scalar) {
        Vector_4D result;
        result.x = vector.x * scalar;
        result.y = vector.y * scalar;
        result.z = vector.z * scalar;
        result.w = vector.w * scalar;
        return result;
    }

    friend constexpr Vector_4D &operator*=(Vector_4D &vector, T scalar) {
        vector.x *= scalar;
        vector.y *= scalar;
        vector.z *= scalar;
        vector.w *= scalar;
        return vector;
    }

    friend constexpr Vector_4D operator/(const Vector_4D &vector, T scalar) {
        Vector_4D result;
        result.x = vector.x / scalar;
        result.y = vector.y / scalar;
        result.z = vector.z / scalar;
        result.w = vector.w / scalar;
        return result;
    }

    friend constexpr Vector_4D &operator/=(Vector_4D &vector, T scalar) {
        vector.x /= scalar;
        vector.y /= scalar;
        vector.z /= scalar;
        vector.w /= scalar;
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