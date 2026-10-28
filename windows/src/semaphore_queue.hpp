#pragma once

template <typename T, size_t S>
    requires(std::popcount(S) == 1)
struct Semaphore_Queue : public Queue<T, S> {
    w32::handle semaphore;

    Semaphore_Queue() {
        if ((semaphore = w32::handle{ CreateSemaphoreW(NULL, 0, S, NULL) }) == NULL) {
            w32::error("CreateSemaphoreW");
        }
    }

    template <typename Event>
        requires std::is_nothrow_convertible_v<std::remove_cvref_t<Event>, T>
    [[nodiscard]] constexpr void push(Event &&event) {
        Queue<T, S>::push(std::forward<Event>(event));

        if (ReleaseSemaphore(semaphore.base(), 1, NULL) == 0) {
            w32::error("ReleaseSemaphore");
        }
    }
};