#pragma once

template <typename K, typename V>
struct Map_Iterator {
    using iterator_type = std::tuple<typename std::vector<K>::iterator, typename std::vector<V>::iterator>;
    iterator_type its;

    constexpr Map_Iterator(iterator_type its) noexcept : its(its) {}

    constexpr Map_Iterator &operator++() {
        ++std::get<0>(its);
        ++std::get<1>(its);
        return *this;
    }

    constexpr auto operator*() {
        return std::tie(*std::get<0>(its), *std::get<1>(its));
    }

    constexpr bool operator==(const Map_Iterator &other) const {
        return std::get<0>(its) == std::get<0>(other.its);
    }

    constexpr operator iterator_type() const {
        return its;
    }
};

template <typename K, typename V, template <typename, typename> typename M>
struct Map_Index {
    constexpr operator V &() {
        return map.get(key);
    }

    constexpr operator const V &() const {
        return map.get(key);
    }

    template <typename V_>
    constexpr V &operator=(V_ &&value) {
        return map.set(key, std::forward<V_>(value));
    }
private:
    friend M<K, V>;

    M<K, V> &map;
    const K &key;

    constexpr Map_Index(M<K, V> &map, const K &key) noexcept : map(map), key(key) {}
};

template <typename K, typename V>
struct Map {
    constexpr Map() = default;

    constexpr Map(size_t count) {
        keys.reserve(count);
        values.reserve(count);
    }

    constexpr auto operator[](const K &key) {
        return Map_Index(*this, key);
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

    constexpr V &get(const K &key) {
        if (auto key_it = std::ranges::find(keys, key); key_it != keys.end()) {
            auto value_it = values.begin() + std::distance(keys.begin(), key_it);
            return *value_it;
        } else {
            throw std::runtime_error("No entry");
        }
    }

    // TODO: Merge with non-const code above.
    constexpr const V &get(const K &key) const {
        if (auto key_it = std::ranges::find(keys, key); key_it != keys.end()) {
            auto value_it = values.begin() + std::distance(keys.begin(), key_it);
            return *value_it;
        } else {
            throw std::runtime_error("No entry");
        }
    }

    constexpr Map_Iterator<K, V> find(const K &key) {
        auto it = std::ranges::find(keys, key);
        if (it != keys.end()) {
            auto value_it = values.begin() + std::distance(keys.begin(), it);
            return std::make_tuple(it, value_it);
        } else {
            auto value_it = values.end();
            return std::make_tuple(it, value_it);
        }
    }

    constexpr Map_Iterator<K, V> begin() {
        return std::make_tuple(keys.begin(), values.begin());
    }

    constexpr Map_Iterator<K, V> end() {
        return std::make_tuple(keys.end(), values.end());
    }

    constexpr bool contains(const K &key) const {
        return std::ranges::any_of(keys, [&key](const auto &comparator) { return key == comparator; });
    }
private:
    std::vector<K> keys;
    std::vector<V> values;
};