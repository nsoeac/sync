#pragma once

#include "base.hpp"
#include "synchronisation.hpp"

#pragma region Atomic

template <typename T, size_t S>
struct Atomic_Queue_Base : lib::Queue_Buffer<T, S> {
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
        size_t current_head = head.load(std::memory_order_relaxed);
        size_t count = tail_index - head_index;
        head.store(current_head + count, std::memory_order_release);
    }
};

template <typename T, size_t S>
struct Atomic_Queue : private Atomic_Queue_Base<T, S> {
    using batch_type = lib::Batch<T, S, Atomic_Queue_Base<T, S>>;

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

template <typename T, size_t S>
struct MPSC_Atomic_Queue_Base : lib::Queue_Buffer<T, S> {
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
        std::ignore = head_index;
        head.store(new_head, std::memory_order_release);
    }
};

template <typename T, size_t S>
struct MPSC_Atomic_Queue : private MPSC_Atomic_Queue_Base<T, S> {
    using batch_type = lib::Batch<T, S, MPSC_Atomic_Queue_Base<T, S>>;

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
            const size_t index = this->buffer_index(new_head);
            if (!this->flags[index].load(std::memory_order_acquire)) {
                break;
            }
        }
        return batch_type{ this, current_head, new_head };
    }
};

#pragma endregion

#pragma region Signal

template <typename T, size_t S, bool Not_Empty_Mode = true>
struct Signal_Queue_Base : lib::Queue_Buffer<T, S> {
    lib::mutex mutex;
    lib::event event;
    size_t head = 0;
    size_t tail = 0;

    void release(size_t head_index, size_t tail_index) {
        std::ignore = head_index;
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
};

// When Not_Empty_Mode is false, the event is set when the queue is not full.
template <typename T, size_t S, bool Not_Empty_Mode = true>
struct Signal_Queue : private Signal_Queue_Base<T, S, Not_Empty_Mode> {
    using batch_type = lib::Batch<T, S, Signal_Queue_Base<T, S, Not_Empty_Mode>>;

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