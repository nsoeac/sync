#pragma once

// TODO: std::hash isn't constexpr so none of these functions get anything out of being constexpr. Add a constexpr hash function.

template <typename T>
concept Is_std_Hashable = requires(const T &value) {
    { std::hash<T>{}(value) } -> std::same_as<size_t>;
};

template <typename T, typename U>
concept Compatible_Hashes = std::same_as<U, T> || std::is_nothrow_constructible_v<U, T>;

template <typename K, typename V>
struct Map_Iterator;

template <typename K, typename V>
struct Map;

template <typename K, typename V>
    requires std::is_scalar_v<K> || Is_std_Hashable<K>
struct Map_Types {
    static constexpr bool use_key_as_hash = std::is_scalar_v<K>;
    using key = std::conditional_t<use_key_as_hash, K, decltype(std::declval<std::hash<K>>()(std::declval<K>()))>;
    using key_iterator = std::vector<key>::const_iterator;
    using value_iterator = std::vector<V>::iterator;
    using iterator = Map_Iterator<K, V>;
};

template <typename K, typename V, typename T>
concept Compatible_Key_Type = Map_Types<K, V>::use_key_as_hash || Compatible_Hashes<K, T>;

template <typename K, typename V>
struct Map_Iterator {
    using types = Map_Types<K, V>;

    constexpr Map_Iterator() = default;

    constexpr Map_Iterator(types::key_iterator key_it, types::value_iterator value_it) noexcept : key_it{ key_it }, value_it{ value_it } {}

    constexpr Map_Iterator &operator++() {
        ++key_it;
        ++value_it;
        return *this;
    }

    constexpr auto operator*() {
        return std::tie(*key_it, *value_it);
    }

    constexpr bool operator==(const Map_Iterator &other) const {
        return key_it == other.key_it;
    }

    constexpr const V &value() const {
        return *value_it;
    }

    constexpr V &value() {
        return *value_it;
    }
private:
    types::key_iterator key_it;
    types::value_iterator value_it;
};

template <typename K, typename V, template <typename, typename> typename M, typename T>
    requires Compatible_Key_Type<K, V, T>
struct Map_Index {
    using types = Map_Types<K, V>;

    constexpr operator V &() {
        return map->get(*key);
    }

    constexpr operator const V &() const {
        return map->get(*key);
    }

    template <typename V_>
    constexpr V &operator=(V_ &&value) {
        return map->set(*key, std::forward<V_>(value));
    }
private:
    friend M<K, V>;
    M<K, V> *map = nullptr;
    const T *key;

    constexpr Map_Index() = default;

    constexpr Map_Index(M<K, V> *map, const T *key) noexcept : map{ map }, key{ key } {}
};

template <typename K, typename V>
struct Map {
    using types = Map_Types<K, V>;

    constexpr Map() = default;

    constexpr Map(size_t count) {
        keys.reserve(count);
        values.reserve(count);
    }

    constexpr auto operator[](const K &key) {
        return Map_Index{ this, &key };
    }

    template <typename V_>
    constexpr V &set(const K &key, V_ &&value) {
        if (auto key_it = std::ranges::find(keys, key); key_it != keys.end()) {
            auto value_it = values.begin() + std::distance(keys.begin(), key_it);
            *value_it = std::forward<V_>(value);
            return *value_it;
        } else {
            keys.push_back(key);
            values.emplace_back(std::forward<V_>(value));
            return values.back();
        }
    }

    constexpr const V &get(const K &key) const {
        auto key_it = get_key_iterator(key);
        if (key_it != keys.end()) {
            auto value_it = std::next(values.begin(), std::distance(keys.begin(), key_it));
            return *value_it;
        } else {
            throw std::runtime_error("No entry");
        }
    }

    constexpr V &get(const K &key) {
        return const_cast<V &>(std::as_const(*this).get(key));
    }

    constexpr types::iterator find(const K &key) {
        typename std::vector<typename types::key>::const_iterator key_it = get_key_iterator(key);
        auto value_it = std::next(values.begin(), std::distance(keys.cbegin(), key_it));
        return { key_it, value_it };
    }

    constexpr types::iterator begin() {
        return { keys.begin(), values.begin() };
    }

    constexpr types::iterator end() {
        return { keys.end(), values.end() };
    }

    constexpr bool contains(const K &key) const {
        return get_key_iterator(key) != keys.end();
    }
private:
    friend Map_Index<K, V, Map, K>;
    friend Map_Iterator<K, V>;

    constexpr std::vector<typename types::key>::const_iterator get_key_iterator(const K &key) const {
        if constexpr (types::use_key_as_hash) {
            return std::ranges::find(keys, key);
        } else {
            return std::ranges::find(keys, std::hash<K>{}(key));
        }
    }

    std::vector<typename types::key> keys;
    std::vector<V> values;
};

// TODO: A call to contains followed by an index operation does the same search twice.

template <typename K, typename V>
struct Ordered_Map {
    using types = Map_Types<K, V>;

    struct Key_Iterator {
        types::key_iterator iterator;
        bool valid;

        Key_Iterator(types::key_iterator iterator, bool valid) : iterator{ iterator }, valid{ valid } {}
    };

    constexpr Ordered_Map() = default;

    constexpr Ordered_Map(size_t count) {
        keys.reserve(count);
        values.reserve(count);
    }

    template <typename T>
        requires Compatible_Key_Type<K, V, T>
    constexpr auto operator[](const T &key) {
        return Map_Index{ this, &key };
    }

    template <typename T, typename V_>
        requires Compatible_Key_Type<K, V, T>
    constexpr V &set(const T &key, V_ &&value) {
        auto [key_it, valid] = get_key_iterator(key);
        auto value_it = get_value_iterator(key_it);
        if (valid) {
            const_cast<V &>(*value_it) = std::forward<V_>(value);
            return const_cast<V &>(*get_value_iterator(key_it));
        } else {
            size_t index = std::distance(keys.cbegin(), key_it);
            if constexpr (types::use_key_as_hash) {
                keys.insert(std::next(keys.begin(), index), key);
            } else {
                size_t hash = std::hash<T>{}(key);
                keys.insert(std::next(keys.begin(), index), hash);
            }
            values.insert(value_it, std::forward<V_>(value));
            return values[index];
        }
    }

    template <typename T>
        requires Compatible_Key_Type<K, V, T>
    constexpr V &get(const T &key) {
        return const_cast<V &>(std::as_const(*this).get(key));
    }

    template <typename T>
        requires Compatible_Key_Type<K, V, T>
    constexpr const V &get(const T &key) const {
        auto iterator = get_key_iterator(key);
        if (iterator.valid) {
            return *get_value_iterator(iterator.iterator);
        } else {
            throw std::runtime_error("No entry");
        }
    }

    template <typename T>
        requires Compatible_Key_Type<K, V, T>
    constexpr types::iterator find(const T &key) {
        Key_Iterator key_iterator = get_key_iterator(key);
        if (key_iterator.valid) {
            return key_iterator.iterator;
        } else {
            return keys.end();
        }
    }

    constexpr types::iterator begin() {
        return { keys.begin(), values.begin() };
    }

    constexpr types::iterator end() {
        return { keys.end(), values.end() };
    }

    template <typename T>
        requires Compatible_Key_Type<K, V, T>
    constexpr bool contains(const T &key) const {
        if constexpr (types::use_key_as_hash) {
            auto it = std::ranges::lower_bound(keys, key);
            return (it != keys.cend()) && (*it == key);
        } else {
            size_t hash = std::hash<T>{}(key);
            auto it = std::ranges::lower_bound(keys, hash);
            return (it != keys.cend()) && (*it == hash);
        }
    }
private:
    constexpr Key_Iterator get_key_iterator(const auto &key) const {
        if constexpr (types::use_key_as_hash) {
            auto it = std::ranges::lower_bound(keys, key);
            return { it, (it != keys.cend()) && (*it == key) };
        } else {
            size_t hash = std::hash<std::remove_cvref_t<decltype(key)>>{}(key);
            auto it = std::ranges::lower_bound(keys, hash);
            return { it, (it != keys.cend()) && (*it == hash) };
        }
    }

    constexpr std::vector<V>::const_iterator get_value_iterator(typename std::vector<typename types::key>::const_iterator key_iterator) const {
        return std::next(values.cbegin(), std::distance(keys.cbegin(), key_iterator));
    }

    std::vector<typename types::key> keys;
    std::vector<V> values;
};