#pragma once

#include "base.hpp"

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

    template <typename T>
    constexpr void push(T &&item) {
        size_t current_head = this->head.load(std::memory_order_acquire);
        size_t current_tail = this->tail.load(std::memory_order_relaxed);

        if ((current_tail - current_head) != S) {
            this->emplace(std::forward<T>(item), current_tail);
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
#pragma endregion Atomic

#if defined(_MSC_VER)
// TODO: Separate synchronisation state as with the atomic queue.
template <typename T, size_t S>
struct Semaphore_Queue : public Atomic_Queue<T, S> {
    using base_type = Atomic_Queue<T, S>;

    w32::handle semaphore;

    Semaphore_Queue() {
        if ((semaphore = w32::handle{ CreateSemaphoreW(NULL, 0, S, NULL) }) == NULL) {
            w32::error("CreateSemaphoreW");
        }
    }

    template <typename T>
    constexpr void push(T &&item) {
        base_type::push(std::forward<T>(item));

        if (ReleaseSemaphore(semaphore.base(), 1, NULL) == 0) {
            w32::error("ReleaseSemaphore");
        }
    }
};
#endif