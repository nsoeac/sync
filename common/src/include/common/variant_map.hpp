#pragma once

#include <common/meta.hpp>

namespace lib {

template <typename K, typename... Ts>
struct variant_map {
    using iterator = std::variant<typename std::map<K, Ts>::iterator...>;
    using iterator_option = std::optional<iterator>;

    template <typename T, typename... Args>
    auto emplace(const K &key, Args &&...arguments) {
        static_assert((std::is_same_v<T, Ts> || ...));

        static constexpr size_t type_index = lib::pack_index<T, Ts...>;
        type_indices[key] = type_index;
        std::map<K, T> &map = std::get<type_index>(maps);
        auto result = map.try_emplace(key, std::forward<Args>(arguments)...);

        if (!result.second) {
            throw std::runtime_error("Failed to emplace in map");
        }

        return result.first;
    }

    template <typename T>
    auto set(const K &key, T &&object) {
        return emplace<T>(key, std::move(object));
    }

    template <typename T>
        requires std::is_default_constructible_v<T>
    auto get(const K &key, T &&overloads) -> decltype(auto) {
        if constexpr (type_count == 1) {
            return overloads(std::get<0>(maps)[key]);
        } else {
            const size_t type_index = type_indices[key];
            return lib::dispatch<decltype(do_at), T, type_count>(maps, key, type_index);
        }
    }

    auto get(const K &key, auto &&overloads) -> decltype(auto) {
        if constexpr (type_count == 1) {
            return overloads(std::get<0>(maps)[key]);
        } else {
            const size_t type_index = type_indices[key];
            return lib::dispatch<decltype(do_at), type_count>(maps, key, type_index, overloads);
        }
    }

    bool contains(const K &key) const {
        return type_indices.find(key) != type_indices.end();
    }

    iterator_option find(const K &key) {
        auto type_index_it = type_indices.find(key);
        if (type_index_it == type_indices.end()) {
            return std::nullopt;
        }

        auto do_find = []<size_t I>(auto &tuple, const K &key) -> iterator_option {
            auto &map = std::get<I>(tuple);
            auto it = map.find(key);
            return (it != map.end()) ? iterator_option{ it } : std::nullopt;
        };

        const size_t type_index = type_index_it->second;
        auto result = lib::dispatch<decltype(do_find), type_count>(maps, key, type_index);
        return result;
    }

    template <typename T>
    T &get(const K &key) {
        static_assert((std::is_same_v<T, Ts> || ...));

        auto handlers = overloads{
            [](T &value) -> T & { return value; },
            [](auto &) -> T & { throw std::runtime_error("Incorrect type or missing value"); }
        };

        if constexpr (type_count == 1) {
            return handlers(std::get<0>(maps)[key]);
        } else {
            const size_t type_index = type_indices[key];
            return lib::dispatch<decltype(do_at), decltype(handlers), type_count>(maps, key, type_index);
        }
    }

    void for_each(auto &&overloads) {
        auto for_each_iterator = [&](auto &it) { overloads(it.second); };
        auto for_each_map = [&](auto &...maps) { (std::ranges::for_each(maps, for_each_iterator), ...); };
        std::apply(for_each_map, maps);
    }

    template <typename T>
        requires(std::is_same_v<T, Ts> || ...)
    std::map<K, T>::iterator erase(std::map<K, T>::iterator it) {
        static constexpr size_t type_index = lib::pack_index<T, Ts...>;
        std::map<K, T> &map = std::get<type_index>(maps);
        auto erase_result = map.erase(it);
        return erase_result;
    }

    // Returns whether or not an element was removed.
    bool erase(const K &key) {
        static constexpr auto do_erase = []<size_t I>(auto &tuple, const K &key) -> bool {
            auto &map = std::get<I>(tuple);
            return map.erase(key) == 1;
        };

        if constexpr (type_count == 1) {
            return do_erase<0>(maps, key);
        } else {
            const size_t type_index = type_indices[key];
            return lib::dispatch<decltype(do_erase), type_count>(maps, key, type_index);
        }
    }

    void clear() {
        std::apply([](auto &...maps) { (maps.clear(), ...); }, maps);
    }

    template <typename T>
    static T &unwrap_iterator(iterator &iterator) {
        typename std::map<K, T>::iterator inner_iterator = std::get<typename std::map<K, T>::iterator>(iterator);
        return inner_iterator->second;
    }
private:
    std::map<K, size_t> type_indices; // TODO: Since maps have stable pointers, consider storing a pointer-type index pair.
    std::tuple<std::map<K, Ts>...> maps;
    static constexpr size_t type_count = lib::pack_size<Ts...>;

    static constexpr auto do_at = []<size_t I>(auto &tuple, const K &key) -> auto & {
        auto &map = std::get<I>(tuple);
        return map.at(key);
    };
};

}