#pragma once

#include <stdexcept>
#include <memory>

namespace lib {

template <typename T>
    requires std::same_as<T, std::remove_cvref_t<T>>
struct vector_view {
    using value_type = T;
    using iterator = T *;
    using const_iterator = const T *;
    using reference = T &;
    using const_reference = const T &;

    constexpr vector_view(size_t *size, iterator begin, iterator end_of_storage) noexcept :
        size_{ *size },
        begin_{ begin },
        end_of_storage_{ end_of_storage } {}

    template <typename T_>
    constexpr void push_back(T_ &&item) {
        auto location = end();
        if (location >= end_of_storage_) {
            throw std::length_error("vector_view end_of_storage_ exceeded in push_back");
        }

        ++size_;
        std::construct_at(location, item);
    }

    constexpr void pop_back() {
        if (empty()) {
            throw std::length_error("vector_view pop_back called while empty");
        }

        --size_;
        std::destroy_at(end());
    }

    template <typename... Ts>
    constexpr void emplace_back(Ts &&...args) {
        auto location = end();
        if (location >= end_of_storage_) {
            throw std::length_error("vector_view end_of_storage_ exceeded in emplace_back");
        }

        ++size_;
        std::construct_at(location, args...);
    }

    template <typename T_>
    constexpr iterator insert(const_iterator position, T_ &&item) {
        if (position > cend()) {
            throw std::out_of_range("vector_view end exceeded in insert");
        }

        if (position >= end_of_storage_) {
            throw std::out_of_range("vector_view end_of_storage_ exceeded in insert");
        }

        auto destination = const_cast<iterator>(position);
        std::move_backward(destination, end(), end() + 1);

        ++size_;
        std::construct_at(destination, item);
        return destination;
    }

    constexpr iterator erase(const_iterator position) {
        if (position >= cend()) {
            throw std::out_of_range("vector_view end exceeded in erase");
        }

        auto result = const_cast<iterator>(position);
        std::move(result + 1, end(), result);

        --size_;
        return result;
    }

    constexpr iterator erase(const_iterator begin_it, const_iterator end_it) {
        if (begin_it > end_it) {
            throw std::invalid_argument("vector_view can't erase transposed iterators");
        }

        if (begin_it >= cend()) {
            throw std::out_of_range("vector_view end exceeded in erase");
        }

        if (end_it <= cbegin()) {
            throw std::out_of_range("vector_view begin exceeded in erase");
        }

        auto result = const_cast<iterator>(begin_it);
        size_t count = end_it - begin_it;
        std::move(const_cast<iterator>(end_it), end(), result);
        std::destroy_n(const_cast<iterator>(end_it), count);

        size_ -= count;
        return result;
    }

    constexpr const_reference operator[](size_t index) const {
        auto location = cbegin() + index;
        if (location >= cend()) {
            throw std::out_of_range("vector_view end_of_storage_ exceeded in operator[]");
        }

        return *location;
    }

    constexpr const_reference front() const {
        if (empty()) {
            throw std::length_error("vector_view front called while empty");
        }

        return *begin_;
    }

    constexpr const_reference back() const {
        if (empty()) {
            throw std::length_error("vector_view back called while empty");
        }

        return *(begin_ + size_ - 1);
    }

    constexpr const_iterator cbegin() const {
        return begin_;
    }

    constexpr const_iterator cend() const {
        return begin_ + size_;
    }

    constexpr reference operator[](size_t index) {
        return const_cast<reference>(std::as_const(*this).operator[](index));
    }

    constexpr reference front() {
        return const_cast<reference>(std::as_const(*this).front());
    }

    constexpr reference back() {
        return const_cast<reference>(std::as_const(*this).back());
    }

    constexpr iterator begin() {
        return const_cast<iterator>(std::as_const(*this).cbegin());
    }

    constexpr iterator end() {
        return const_cast<iterator>(std::as_const(*this).cend());
    }

    constexpr bool empty() const {
        return size_ == 0;
    }

    constexpr size_t size() const {
        return size_;
    }

    constexpr size_t capacity() const {
        return end_of_storage_ - begin_;
    }
private:
    size_t &size_;
    iterator begin_;
    iterator end_of_storage_;
};

}