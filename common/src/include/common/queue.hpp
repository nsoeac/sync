#pragma once

#include <common/base.hpp>
#include <common/container.hpp>
#include <common/synchronisation.hpp>

namespace lib {

namespace ring {

// For even S, S - 1 is a bit mask that can be used to wrap indices.
// Remember to manually release elements.
template <typename T, size_t S>
    requires even<S>
struct buffer : private lib::buffer<T, S> {
    constexpr const T &at(size_t index) const noexcept {
        const size_t wrapped_index = wrap_index(index);
        return this->data()[wrapped_index];
    }

    constexpr void release(size_t head, size_t tail) {
        for (size_t index : std::ranges::iota_view(head, tail)) {
            at(index).~T();
        }
    }

    template <typename T_>
    constexpr void emplace(T_ &&item, size_t index) {
        const size_t wrapped_index = wrap_index(index);
        new (this->data() + wrapped_index) T(std::forward<T_>(item));
    }

    constexpr T &at(size_t index) { return const_cast<T &>(std::as_const(*this).at(index)); }

    static constexpr size_t wrap_index(size_t index) { return index & (S - 1); }
};

template <typename T, size_t S, typename Queue_Base>
concept queue_base = requires(Queue_Base &queue_base, size_t head_index, size_t tail_index) {
    std::derived_from<buffer<T, S>, Queue_Base>;
    { queue_base.release(head_index, tail_index) } -> std::same_as<void>;
};

template <typename T, size_t S, typename Queue_Base>
    requires queue_base<T, S, Queue_Base>
struct queue_batch_iterator;

template <typename T, size_t S, typename Queue_Base>
    requires queue_base<T, S, Queue_Base>
struct queue_batch {
    using iterator_type = queue_batch_iterator<T, S, Queue_Base>;

    friend struct queue_batch_iterator<T, S, Queue_Base>;

    constexpr queue_batch() noexcept = default;

    constexpr queue_batch(Queue_Base *queue_base, size_t head_index, size_t tail_index) noexcept : queue_base{ queue_base }, head_index{ head_index }, tail_index{ tail_index } {}

    constexpr ~queue_batch() {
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
    requires queue_base<T, S, Queue_Base>
struct queue_batch_iterator {
    using batch_type = queue_batch<T, S, Queue_Base>;
    using value_type = T;
    using difference_type = ptrdiff_t;

    constexpr queue_batch_iterator() noexcept = default;

    constexpr queue_batch_iterator(batch_type *batch, size_t index) noexcept : batch{ batch }, index{ index } {}

    constexpr difference_type operator-(const queue_batch_iterator &other) const {
        check_compatible(other);
        return static_cast<difference_type>(index) - static_cast<difference_type>(other.index);
    }

    constexpr bool operator==(const queue_batch_iterator &other) const {
        check_compatible(other);
        return index == other.index;
    }

    constexpr queue_batch_iterator &operator++(int count) {
        index += count;
        return *this;
    }

    constexpr queue_batch_iterator &operator++() {
        index++;
        return *this;
    }

    constexpr value_type &operator*() const {
        return batch->queue_base->at(index);
    }
private:
    batch_type *batch = nullptr;
    size_t index = 0;

    constexpr void check_compatible(const queue_batch_iterator &other) const {
        if (batch != other.batch) {
            throw std::runtime_error("Incompatible iterators");
        }
    }
};

}

}

#pragma region Atomic

namespace detail {

template <typename T, size_t S>
struct Atomic_Queue_Base : lib::ring::buffer<T, S> {
    using base = lib::ring::buffer<T, S>;

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(std::hardware_destructive_interference_size) std::atomic<size_t> tail{ 0 };
    alignas(std::hardware_destructive_interference_size) std::atomic<size_t> head{ 0 };
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    void release(size_t head_index, size_t tail_index) {
        base::release(head_index, tail_index);

        size_t current_head = head.load(std::memory_order_relaxed);
        size_t count = tail_index - head_index;
        head.store(current_head + count, std::memory_order_release);
    }

    ~Atomic_Queue_Base() { base::release(head, tail); }
};

}

template <typename T, size_t S>
struct Atomic_Queue : private detail::Atomic_Queue_Base<T, S> {
    using batch_type = lib::ring::queue_batch<T, S, detail::Atomic_Queue_Base<T, S>>;

    template <typename T_>
    constexpr void push(T_ &&item) {
        size_t current_head = this->head.load(std::memory_order_acquire);
        size_t current_tail = this->tail.load(std::memory_order_relaxed);

        if ((current_tail - current_head) != S) {
            this->emplace(std::forward<T_>(item), current_tail);
        } else {
            throw std::runtime_error("Queue full");
        }

        this->tail.store(current_tail + 1, std::memory_order_release);
    }

    [[nodiscard]] constexpr batch_type pull() {
        size_t current_head = this->head.load(std::memory_order_relaxed);
        size_t current_tail = this->tail.load(std::memory_order_acquire);
        return batch_type{ this, current_head, current_tail };
    }
};

#pragma endregion

#pragma region MPSC Atomic

namespace detail {

template <typename T, size_t S>
struct MPSC_Atomic_Queue_Base : lib::ring::buffer<T, S> {
    using base = lib::ring::buffer<T, S>;

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(std::hardware_destructive_interference_size) std::atomic<size_t> tail{ 0 };
    alignas(std::hardware_destructive_interference_size) std::atomic<size_t> head{ 0 };
    alignas(std::hardware_destructive_interference_size) std::array<std::atomic<bool>, S> flags;
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    void release(size_t head_index, size_t new_head) {
        base::release(head_index, new_head);
        head.store(new_head, std::memory_order_release);
    }

    ~MPSC_Atomic_Queue_Base() { base::release(head, tail); }
};

}

template <typename T, size_t S>
struct MPSC_Atomic_Queue : private detail::MPSC_Atomic_Queue_Base<T, S> {
    using batch_type = lib::ring::queue_batch<T, S, detail::MPSC_Atomic_Queue_Base<T, S>>;

    template <typename T_>
    constexpr void push(T_ &&item) {
        const size_t current_tail = this->tail.fetch_add(1, std::memory_order_relaxed);
        const size_t current_head = this->head.load(std::memory_order_acquire);

        if ((current_tail - current_head) != S) {
            this->emplace(std::forward<T_>(item), current_tail);
        } else {
            throw std::runtime_error("Queue full");
        }

        this->flags[current_tail].store(true, std::memory_order_release);
    }

    [[nodiscard]] constexpr batch_type pull() {
        const size_t current_head = this->head.load(std::memory_order_relaxed);
        size_t new_head = current_head;
        for (;; ++new_head) {
            const size_t index = this->wrap_index(new_head);
            if (!this->flags[index].load(std::memory_order_acquire)) {
                break;
            }
        }
        return batch_type{ this, current_head, new_head };
    }
};

#pragma endregion

#pragma region Signal

namespace detail {

template <typename T, size_t S, bool Not_Empty_Mode = true>
struct Signal_Queue_Base : lib::ring::buffer<T, S> {
    using base = lib::ring::buffer<T, S>;

    lib::mutex mutex;
    lib::event event;
    size_t head = 0;
    size_t tail = 0;

    void release(size_t head_index, size_t tail_index) {
        base::release(head_index, tail_index);

        head = tail_index;
        if constexpr (Not_Empty_Mode) {
            event.reset();
        } else {
            assert(!full());
            this->event.signal();
        }
        mutex.release();
    }

    bool full() const {
        return (tail - head) == S;
    }

    ~Signal_Queue_Base() { base::release(head, tail); }
};

}

// When Not_Empty_Mode is false, the event is set when the queue is not full.
template <typename T, size_t S, bool Not_Empty_Mode = true>
struct Signal_Queue : private detail::Signal_Queue_Base<T, S, Not_Empty_Mode> {
    using batch_type = lib::ring::queue_batch<T, S, detail::Signal_Queue_Base<T, S, Not_Empty_Mode>>;

    template <typename T_>
    void push(T_ &&item) {
        lib::lock lock{ this->mutex };

        if (this->full()) {
            throw std::runtime_error("Queue full");
        }

        this->emplace(std::forward<T_>(item), this->tail);
        this->tail++;

        if constexpr (Not_Empty_Mode) {
            this->event.signal();
        } else {
            if (this->full()) {
                this->event.reset();
            }
        }
    }

    [[nodiscard]] batch_type pull() {
        this->mutex.lock();
        return batch_type{ this, this->head, this->tail };
    }

    [[nodiscard]] lib::handle_type synchronisation_handle() const {
        return this->event.base();
    }
};

#pragma endregion

#pragma region Unbounded Signal

template <typename T>
struct Unbounded_Signal_Queue {
    template <typename T_, typename... Args>
    void emplace(Args &&...args) {
        lib::lock lock{ mutex };
        items.template emplace<T_>(std::forward<Args>(args)...);

        event.signal();
    }

    template <typename T_>
    void push(T_ &&item) {
        lib::lock lock{ mutex };
        items.push(std::forward<T_>(item));

        event.signal();
    }

    T pop() {
        lib::lock lock{ mutex };

        if (items.empty()) {
            throw std::runtime_error("Invalid pop on empty Unbounded_Signal_Queue");
        }

        T item = std::move(items.front());
        items.pop();

        if (items.empty()) {
            event.reset();
        }

        return item;
    }

    lib::handle_type synchronisation_handle() const {
        return event.base();
    }
private:
    std::queue<T> items;
    lib::event event;
    lib::mutex mutex;
};

#pragma endregion