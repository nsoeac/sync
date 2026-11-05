#pragma once

template <typename K, typename V>
struct Map_Iterator {
    using iterator_type = std::tuple<typename std::vector<K>::iterator, typename std::vector<V>::iterator>;

    constexpr Map_Iterator() = default;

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
private:
    iterator_type its;
};

template <typename K, typename V, typename M>
struct Map_Index {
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
    friend M;
    M *map = nullptr;
    const K *key = nullptr;

    constexpr Map_Index() = default;

    constexpr Map_Index(M *map, const K *key) noexcept : map{ map }, key{ key } {}
};

template <typename K, typename V>
struct Map {
    using iterator_type = Map_Iterator<K, V>;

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

    constexpr iterator_type find(const K &key) {
        auto it = std::ranges::find(keys, key);
        if (it != keys.end()) {
            auto value_it = values.begin() + std::distance(keys.begin(), it);
            return std::make_tuple(it, value_it);
        } else {
            auto value_it = values.end();
            return std::make_tuple(it, value_it);
        }
    }

    constexpr iterator_type begin() {
        return std::make_tuple(keys.begin(), values.begin());
    }

    constexpr iterator_type end() {
        return std::make_tuple(keys.end(), values.end());
    }

    constexpr bool contains(const K &key) const {
        return std::ranges::any_of(keys, [&key](const auto &comparator) { return key == comparator; });
    }
private:
    std::vector<K> keys;
    std::vector<V> values;
};

template <typename K, typename V>
struct Ordered_Map {
    using iterator_type = Map_Iterator<K, V>;

    constexpr Ordered_Map() = default;

    constexpr Ordered_Map(size_t count) {
        keys.reserve(count);
        values.reserve(count);
    }

    constexpr auto operator[](const K &key) {
        return Map_Index{ this, key };
    }

    template <typename V_>
    constexpr V &set(const K &key, V_ &&value) {
        auto key_it = std::ranges::lower_bound(keys, key);
        auto value_it = get_value_iterator(key_it);
        if (key_it != keys.end()) {
            if (*key_it == key) {
                *value_it = std::forward<V_>(value);
            } else {
                keys.insert(key_it, key);
                values.insert(value_it, std::forward<V_>(value));
            }
            return *value_it;
        } else {
            keys.insert(key_it, key);
            values.insert(value_it, std::forward<V_>(value));
            return *value_it;
        }
    }

    constexpr V &get(const K &key) {
        auto key_it = std::ranges::lower_bound(keys, key);
        if ((key_it != keys.end()) && (*key_it == key)) {
            return *get_value_iterator(key_it);
        } else {
            throw std::runtime_error("No entry");
        }
    }

    // TODO: Merge with non-const code above.
    constexpr const V &get(const K &key) const {
        auto key_it = std::ranges::lower_bound(keys, key);
        if ((key_it != keys.end()) && (*key_it == key)) {
            return *get_value_iterator(key_it);
        } else {
            throw std::runtime_error("No entry");
        }
    }

    constexpr iterator_type find(const K &key) {
        auto key_it = std::ranges::lower_bound(keys, key);
        if ((key_it != keys.end()) && (*key_it == key)) {
            auto value_it = get_value_iterator(key_it);
            return std::make_tuple(key_it, value_it);
        } else {
            return std::make_tuple(keys.end(), values.end());
        }
    }

    constexpr iterator_type begin() {
        return std::make_tuple(keys.begin(), values.begin());
    }

    constexpr iterator_type end() {
        return std::make_tuple(keys.end(), values.end());
    }

    constexpr bool contains(const K &key) const {
        auto key_it = std::ranges::lower_bound(keys, key);
        if ((key_it != keys.end()) && (*key_it == key)) {
            return true;
        } else {
            return false;
        }
    }
private:
    constexpr std::vector<V>::iterator get_value_iterator(std::vector<K>::iterator key_iterator) const {
        return std::next(values.begin(), std::distance(keys.begin(), key_iterator));
    }

    std::vector<K> keys;
    std::vector<V> values;
};