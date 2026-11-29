#pragma once

#include <common/base.hpp>

namespace lib {

template <typename T, size_t S>
struct buffer {
    using value_type = T;

    constexpr const T *data() const noexcept { return reinterpret_cast<const T *>(buffer_); }
    constexpr T *data() noexcept { return reinterpret_cast<T *>(buffer_); }

    constexpr T *begin() noexcept { return data(); }
    constexpr const T *cbegin() const noexcept { return data(); }
    constexpr const T *begin() const noexcept { return cbegin(); }

    constexpr T *end() noexcept { return data() + S; }
    constexpr const T *cend() const noexcept { return data() + S; }
    constexpr const T *end() const noexcept { return cend(); }

    constexpr T *rbegin() noexcept { return data() + S - 1; }
    constexpr const T *crbegin() const noexcept { return data() + S - 1; }
    constexpr const T *rbegin() const noexcept { return crbegin(); }

    constexpr T *rend() noexcept { return data() - 1; }
    constexpr const T *crend() const noexcept { return data() - 1; }
    constexpr const T *rend() const noexcept { return crend(); }

    static constexpr size_t size() noexcept { return S; }
    static constexpr size_t size_bytes() noexcept { return sizeof(T) * S; }
protected:
    alignas(T) std::byte buffer_[sizeof(T) * S];
};

template <typename T, size_t S>
struct inplace_vector : private buffer<T, S> {
    using iterator = T *;

    using base = buffer<T, S>;
    using base::data;
    using value_type = base::value_type;

    using base::begin;
    using base::cbegin;

    constexpr T *end() noexcept { return data() + size_; }
    constexpr const T *cend() const noexcept { return data() + size_; }
    constexpr const T *end() const noexcept { return cend(); }

    constexpr T *rbegin() noexcept { return data() + size_ - 1; }
    constexpr const T *crbegin() const noexcept { return data() + size_ - 1; }
    constexpr const T *rbegin() const noexcept { return crbegin(); }

    using base::rend;
    using base::crend;

    constexpr size_t size() const noexcept { return size_; }
    static constexpr size_t capacity() noexcept { return S; }

    constexpr bool empty() const noexcept {
        return size_ == 0;
    }

    constexpr const T &front() const {
        if constexpr (DEBUG) {
            throw_if_empty();
        }

        return data()[0];
    }

    constexpr const T &back() const {
        if constexpr (DEBUG) {
            throw_if_empty();
        }

        return data()[size_ - 1];
    }

    constexpr const T &at(size_t index) const {
        check_index(index);
        return data()[index];
    }

    constexpr const T &operator[](size_t index) const {
        if constexpr (DEBUG) {
            check_index(index);
        }

        return data()[index];
    }

    template <typename... Ts>
    constexpr T *emplace(const T *position, Ts &&...arguments) {
        if constexpr (DEBUG) {
            throw_if_full();
            check_iterator(position);
        }

        T *location = const_cast<T *>(position);
        std::move_backward(location, end(), end() + 1);
        std::construct_at(location, std::forward<Ts>(arguments)...);
        ++size_;
        return location;
    }

    template <typename T_>
    constexpr T *insert(const T *position, T_ &&value) {
        if constexpr (DEBUG) {
            throw_if_full();
            check_iterator(position);
        }

        T *location = const_cast<T *>(position);
        std::move_backward(location, end(), end() + 1);
        std::construct_at(location, std::forward<T_>(value));
        ++size_;
        return location;
    }

    template <typename... Ts>
    constexpr T *emplace_back(Ts &&...arguments) {
        if constexpr (DEBUG) {
            throw_if_full();
        }

        T *location = data() + size_;
        std::construct_at(location, std::forward<Ts>(arguments)...);
        ++size_;
        return location;
    }

    template <typename T_>
    constexpr T *push_back(T_ &&value) {
        if constexpr (DEBUG) {
            throw_if_full();
        }

        T *location = data() + size_;
        std::construct_at(location, std::forward<T_>(value));
        ++size_;
        return location;
    }

    constexpr void pop_back() {
        if constexpr (DEBUG) {
            throw_if_empty();
        }

        T *location = data() + size_ - 1;
        std::destroy_at(location);
    }

    constexpr T *erase(const T *position) {
        if constexpr (DEBUG) {
            check_index(std::distance(cbegin(), position));
        }

        T *result = const_cast<T *>(position);
        std::destroy_at(result);
        std::move(result + 1, end(), result);
        --size_;
        return result;
    }

    constexpr T *erase(const T *first, const T *last) {
        if constexpr (DEBUG) {
            check_iterator(first);
            check_iterator(last);

            if (first > last) {
                throw std::invalid_argument("Transposed iterators");
            }
        }

        std::destroy(first, last);
        std::move(const_cast<T *>(last), end(), const_cast<T *>(first));
        size_ -= last - first;
        return const_cast<T *>(first);
    }

    constexpr void resize(size_t new_size) {
        if constexpr (DEBUG) {
            if (new_size > capacity()) {
                throw std::invalid_argument("Size larger than capacity");
            }
        }

        if (new_size > size_) {
            std::uninitialized_default_construct(data() + size_, data() + new_size);
        } else {
            std::destroy(data() + new_size, data() + size_);
        }

        size_ = new_size;
    }

    constexpr void clear() {
        erase(begin(), end());
        size_ = 0;
    }

    template <std::ranges::range R>
    constexpr void assign_range(R &&range) {
        if constexpr (DEBUG) {
            if (range.size() > capacity()) {
                throw std::invalid_argument("Range larger than capacity");
            }
        }

        std::destroy(begin(), end());
        std::ranges::uninitialized_copy(range, *this);
        size_ = range.size();
    }

    constexpr ~inplace_vector() { erase(begin(), end()); }

    constexpr T &front() { return const_cast<T &>(std::as_const(*this).front()); }
    constexpr T &back() { return const_cast<T &>(std::as_const(*this).back()); }
    constexpr T &at(size_t index) { return const_cast<T &>(std::as_const(*this).at(index)); }
    constexpr T &operator[](size_t index) { return const_cast<T &>(std::as_const(*this)[index]); }
protected:
    constexpr void throw_if_empty() const {
        if (empty()) {
            throw std::runtime_error("Empty in-place vector");
        }
    }

    constexpr void throw_if_full() const {
        if (size() == capacity()) {
            throw std::runtime_error("Full in-place vector");
        }
    }

    constexpr void check_index(size_t index) const {
        if (index >= size_) {
            throw std::invalid_argument("Out-of-range access");
        }
    }

    constexpr void check_iterator(const T *iterator) const {
        size_t index = std::distance(data(), iterator);
        if (index > size_) {
            throw std::invalid_argument("Out-of-range pointer");
        }
    }

    size_t size_ = 0;
};

template <size_t S, typename... Ts>
struct inplace_vectors : buffer<Ts, S>... {
    struct iterator {
    private:
        inplace_vectors<S, Ts...> *container = nullptr;
        ptrdiff_t index = 0;
    public:
        using difference_type = ptrdiff_t;
        using value_type = std::tuple<Ts &...>;

        constexpr iterator() noexcept = default;

        constexpr iterator(inplace_vectors<S, Ts...> *container, size_t index) noexcept :
            container{ container },
            index{ index } {}

        constexpr std::tuple<Ts &...> operator*() const {
            return std::make_tuple(*(buffer<Ts, S>::begin() + index)...);
        }

        constexpr iterator operator+(ptrdiff_t count) const noexcept {
            iterator copy = *this;
            copy.index += count;
            return copy;
        }

        friend constexpr iterator operator+(ptrdiff_t count, const iterator &it) noexcept {
            return it + count;
        }

        constexpr iterator &operator+=(ptrdiff_t count) noexcept {
            index += count;
            assert(within_bounds(index));
            return *this;
        }

        constexpr iterator operator++(int count) noexcept {
            iterator copy = *this;
            index += count;
            return copy;
        }

        constexpr iterator &operator++() noexcept {
            index++;
            assert(within_bounds(index));
            return *this;
        }

        constexpr iterator operator-(ptrdiff_t count) const noexcept {
            iterator copy = *this;
            copy.index -= count;
            return copy;
        }

        constexpr iterator &operator-=(ptrdiff_t count) noexcept {
            index -= count;
            assert(within_bounds(index));
            return *this;
        }

        constexpr iterator operator--(int count) noexcept {
            iterator copy = *this;
            index -= count;
            return copy;
        }

        constexpr iterator &operator--() noexcept {
            index--;
            assert(within_bounds(index));
            return *this;
        }

        constexpr std::tuple<Ts &...> operator[](ptrdiff_t offset) const {
            iterator offset_iterator = *this + offset;
            return *offset_iterator;
        }

        constexpr bool operator==(const iterator &other) const noexcept {
            assert(same_container(other));
            return index == other.index;
        }

        constexpr std::strong_ordering operator<=>(const iterator &other) const noexcept {
            assert(same_container(other));
            return index <=> other.index;
        }

        constexpr ptrdiff_t operator-(const iterator &other) const {
            assert(same_container(other));
            return static_cast<ptrdiff_t>(index) - static_cast<ptrdiff_t>(other.index);
        }
    private:
        [[nodiscard]] constexpr bool within_bounds() const noexcept {
            return index >= 0 && index <= container->size_;
        }

        [[nodiscard]] constexpr bool same_container(const iterator &other) const noexcept {
            return container == other.container;
        }
    };

    iterator begin() {
        return iterator{ this, 0 };
    }

    iterator end() {
        return iterator{ this, size_ };
    }
protected:
    size_t size_ = 0;
};

}