#define BITWISE_OPERATORS_FOR_ENUM(Enum)                                                                                     \
    static_assert(std::is_enum_v<Enum>);                                                                                     \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator|(const Enum &left, const std::underlying_type_t<Enum> &right) noexcept { \
        return static_cast<std::underlying_type_t<Enum>>(left) | right;                                                      \
    }                                                                                                                        \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator|(const Enum &left, const Enum &right) noexcept {                         \
        return static_cast<std::underlying_type_t<Enum>>(left) | static_cast<std::underlying_type_t<Enum>>(right);           \
    }                                                                                                                        \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator&(const Enum &left, const std::underlying_type_t<Enum> &right) noexcept { \
        return static_cast<std::underlying_type_t<Enum>>(left) & right;                                                      \
    }                                                                                                                        \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator&(const Enum &left, const Enum &right) noexcept {                         \
        return static_cast<std::underlying_type_t<Enum>>(left) & static_cast<std::underlying_type_t<Enum>>(right);           \
    }                                                                                                                        \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator^(const Enum &left, const std::underlying_type_t<Enum> &right) noexcept { \
        return static_cast<std::underlying_type_t<Enum>>(left) ^ right;                                                      \
    }                                                                                                                        \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator^(const Enum &left, const Enum &right) noexcept {                         \
        return static_cast<std::underlying_type_t<Enum>>(left) ^ static_cast<std::underlying_type_t<Enum>>(right);           \
    }                                                                                                                        \
                                                                                                                             \
    constexpr std::underlying_type_t<Enum> operator~(const Enum &value) noexcept {                                           \
        return ~static_cast<std::underlying_type_t<Enum>>(value);                                                            \
    }                                                                                                                        \
                                                                                                                             \
    constexpr bool operator!(const Enum &value) noexcept {                                                                   \
        return !static_cast<std::underlying_type_t<Enum>>(value);                                                            \
    }