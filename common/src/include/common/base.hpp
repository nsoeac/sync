#pragma once

#if defined(_MSC_VER)
#include "win32/win32.hpp"
#else
#include "ndk/ndk.hpp"
#endif

template <typename... Ts>
struct type_list {};

template <typename Type_List>
struct variant_helper;

template <typename... Ts>
struct variant_helper<type_list<Ts...>> {
    using type = std::variant<Ts...>;

    template <typename T>
    static consteval bool contains_type() {
        return (std::is_same_v<std::remove_cvref_t<T>, Ts> || ...);
    }
};

namespace lib {

#if defined(_DEBUG)
inline constexpr bool DEBUG = true;
#else
inline constexpr bool DEBUG = false;
#endif

#if defined(_MSC_VER)
using handle_type = HANDLE;
#else
using handle_type = int;
#endif

template <typename T>
std::span<const std::byte> wrap(const T &object) {
    std::span<const std::byte> span{ reinterpret_cast<const std::byte *>(&object), sizeof(object) };
    return span;
}

template <typename T>
std::span<std::byte> writable_wrap(T &object) {
    std::span<std::byte> span{ reinterpret_cast<std::byte *>(&object), sizeof(object) };
    return span;
}

inline constexpr size_t PACKET_SIZE = 1'384;

template <size_t N>
concept Even = std::has_single_bit(N);

template <typename T, size_t S>
    requires Even<S> // So the head and tail can be monotonically increasing and indexed by taking all the bits up to and including the set bit in S.
struct Queue_Buffer {
    using value_type = T;

    constexpr T &get_item(size_t index) {
        return *get_item_location(index);
    }

    constexpr void buffer_release(size_t head_index, size_t tail_index) {
        std::ranges::for_each(std::ranges::iota_view(head_index, tail_index), [this](size_t index) { get_item(index).~T(); });
    }

    template <typename T_>
    constexpr void emplace(T_ &&item, size_t index) {
        value_type *item_location = get_item_location(index);
        new (item_location) value_type(std::forward<T_>(item));
    }

    constexpr size_t buffer_index(size_t index) {
        return index & (S - 1);
    }
private:
    alignas(T) std::byte buffer[sizeof(T) * S];

    constexpr T *get_item_location(size_t index) {
        return reinterpret_cast<T *>(buffer) + buffer_index(index);
    }
};

template <typename T, size_t S, typename Queue_Base>
concept Queue_Base_Type = requires(Queue_Base &queue_base, size_t head_index, size_t tail_index) {
    std::derived_from<Queue_Buffer<T, S>, Queue_Base>;
    { queue_base.release(head_index, tail_index) } -> std::same_as<void>;
};

template <typename T, size_t S, typename Queue_Base>
    requires Queue_Base_Type<T, S, Queue_Base>
struct Batch_Iterator;

template <typename T, size_t S, typename Queue_Base>
    requires Queue_Base_Type<T, S, Queue_Base>
struct Batch {
    using iterator_type = Batch_Iterator<T, S, Queue_Base>;

    friend struct Batch_Iterator<T, S, Queue_Base>;

    constexpr Batch() noexcept = default;

    constexpr Batch(Queue_Base *queue_base, size_t head_index, size_t tail_index) noexcept : queue_base{ queue_base }, head_index{ head_index }, tail_index{ tail_index } {}

    constexpr ~Batch() {
        queue_base->buffer_release(head_index, tail_index);
        queue_base->release(head_index, tail_index);
    }

    constexpr iterator_type begin() {
        return iterator_type{ this, head_index };
    }

    constexpr iterator_type end() {
        return iterator_type{ this, tail_index };
    }

    constexpr size_t size() const {
        return tail_index - head_index;
    }

    constexpr bool empty() const {
        return tail_index == head_index;
    }
private:
    Queue_Base *queue_base = nullptr;
    size_t head_index = 0;
    size_t tail_index = 0;
};

template <typename T, size_t S, typename Queue_Base>
    requires Queue_Base_Type<T, S, Queue_Base>
struct Batch_Iterator {
    using batch_type = Batch<T, S, Queue_Base>;
    using value_type = T;
    using difference_type = ptrdiff_t;

    constexpr Batch_Iterator() noexcept = default;

    constexpr Batch_Iterator(batch_type *batch, size_t index) noexcept : batch{ batch }, index{ index } {}

    constexpr difference_type operator-(const Batch_Iterator &other) const {
        check_compatible(other);
        return static_cast<difference_type>(index) - static_cast<difference_type>(other.index);
    }

    constexpr bool operator==(const Batch_Iterator &other) const {
        check_compatible(other);
        return index == other.index;
    }

    constexpr Batch_Iterator &operator++(int count) {
        index += count;
        return *this;
    }

    constexpr Batch_Iterator &operator++() {
        index++;
        return *this;
    }

    constexpr value_type &operator*() const {
        return batch->queue_base->get_item(index);
    }
private:
    batch_type *batch = nullptr;
    size_t index = 0;

    constexpr void check_compatible(const Batch_Iterator &other) const {
        if (batch != other.batch) {
            throw std::runtime_error("Incompatible iterators");
        }
    }
};
}

template <typename Range, typename Value_Type, typename Projection>
auto binary_find(Range &range, const Value_Type &value, Projection projection) -> std::ranges::iterator_t<Range> {
    auto it = std::ranges::lower_bound(range, value, {}, projection);

    if (it != range.end() && (std::invoke(projection, *it) == value)) {
        return it;
    } else {
        return range.end();
    }
}

template <typename Range, typename Value_Type, typename Projection>
auto binary_find(Range &range, const Value_Type &value) -> std::ranges::iterator_t<Range> {
    auto it = std::ranges::lower_bound(range, value);

    if (it != range.end() && (*it == value)) {
        return it;
    } else {
        return range.end();
    }
}

struct Connection;