#pragma once

#include "base.hpp"
#include "synchronisation.hpp"

#pragma region Atomic

template <typename T, size_t S>
struct Atomic_Queue_Base : lib::Queue_Buffer<T, S> {
    std::atomic<size_t> tail{ 0 };
    std::atomic<size_t> head{ 0 };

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

#pragma region Signal
template <typename T, size_t S>
struct Signal_Queue_Base : lib::Queue_Buffer<T, S> {
    lib::mutex mutex;
    lib::event event;
    size_t head = 0;
    size_t tail = 0;

    void release(size_t head_index, size_t tail_index) {
        std::ignore = head_index;
        head = tail_index;
        event.reset();
        mutex.release();
    }
};

template <typename T, size_t S>
struct Signal_Queue : private Signal_Queue_Base<T, S> {
    using batch_type = lib::Batch<T, S, Signal_Queue_Base<T, S>>;

    template <typename T_>
    void push(T_ &&item) {
        lib::lock lock{ this->mutex };
        this->emplace(std::forward<T_>(item), this->tail);
        this->tail++;
        this->event.signal();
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