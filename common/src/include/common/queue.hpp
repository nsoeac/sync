#pragma once

#if defined(_DEBUG)
constexpr bool DEBUG_ITERATORS = true;
#else
constexpr bool DEBUG_ITERATORS = false;
#endif

template <typename T, size_t S>
struct Batch;

template <typename T, size_t S>
struct Batch_Iterator;

template <typename T, size_t S>
    requires(std::popcount(S) == 1) // So the head and tail can be monotonically increasing.
struct Queue {
    friend struct Batch<T, S>;

    template <typename Event>
        requires std::is_nothrow_convertible_v<std::remove_cvref_t<Event>, T>
    [[nodiscard]] constexpr void push(Event &&event) {
        size_t current_head = head.load(std::memory_order_acquire);
        size_t current_tail = tail.load(std::memory_order_relaxed);

        if ((current_tail - current_head) == S) {
            throw std::runtime_error("Queue full");
        }

        size_t index = current_tail & (S - 1); // Because S is a power of 2, this is the same as tail % S.
        T *destination = reinterpret_cast<T *>(buffer) + index;
        new (destination) T(std::forward<Event>(event));

        tail.store(current_tail + 1, std::memory_order_release);
    }

    [[nodiscard]] constexpr Batch<T, S> pull() {
        size_t current_head = head.load(std::memory_order_relaxed);
        size_t current_tail = tail.load(std::memory_order_acquire);

        size_t available = current_tail - current_head;

        if (available == 0) {
            return Batch{ *this, available, {}, {} };
        }

        size_t head_index = current_head & (S - 1);
        size_t tail_index = current_tail & (S - 1);

        std::span<T> first;
        std::span<T> second;
        T *start = reinterpret_cast<T *>(buffer);
        if (head_index < tail_index) {
            first = { start + head_index, available };
        } else {
            size_t first_size = S - head_index;
            first = { start + head_index, first_size };
            second = { start, tail_index };
        }

        return Batch{ *this, available, first, second };
    }
private:
    alignas(T) std::byte buffer[sizeof(T) * S];
    std::atomic<size_t> tail{ 0 };
    std::atomic<size_t> head{ 0 };
};

template <typename T, size_t S>
struct Batch {
    friend struct Batch_Iterator<T, S>;

    constexpr Batch(Queue<T, S> &event_queue, size_t count, std::span<T> first, std::span<T> second) noexcept : event_queue(event_queue), count(count), first(first), second(second) {}

    constexpr ~Batch() {
        if (!first.empty() || !second.empty()) {
            for (auto &item : first) {
                item.~T();
            }

            for (auto &item : second) {
                item.~T();
            }

            size_t current_head = event_queue.head.load(std::memory_order_relaxed);
            event_queue.head.store(current_head + count, std::memory_order_release);
        }
    }

    constexpr Batch_Iterator<T, S> begin() {
        return Batch_Iterator{ this, 0 };
    }

    constexpr Batch_Iterator<T, S> end() {
        return Batch_Iterator{ this, first.size() + second.size() };
    }

    constexpr size_t size() const {
        return count;
    }

    constexpr bool empty() const {
        return count == 0;
    }
private:
    Queue<T, S> &event_queue;
    size_t count;
    std::span<T> first;
    std::span<T> second;
};

template <typename T, size_t S>
struct Batch_Iterator {
    using value_type = T;
    using difference_type = ptrdiff_t;

    constexpr Batch_Iterator() noexcept : event_batch(nullptr), index(SIZE_MAX) {}

    constexpr Batch_Iterator(Batch<T, S> *event_batch, size_t index) noexcept : event_batch(event_batch), index(index) {}

    constexpr Batch_Iterator &operator=(const Batch_Iterator &other) {
        event_batch = other.event_batch;
        index = other.index;
        return *this;
    }

    constexpr ptrdiff_t operator-(const Batch_Iterator &other) const {
        return static_cast<ptrdiff_t>(index) - static_cast<ptrdiff_t>(other.index);
    }

    constexpr bool operator==(const Batch_Iterator &other) const {
        if constexpr (DEBUG_ITERATORS) {
            if (event_batch != other.event_batch) {
                throw std::runtime_error("Incompatible iterators");
            }
        }

        return index == other.index;
    }

    constexpr Batch_Iterator &operator++(int count) {
        index += count;

        if constexpr (DEBUG_ITERATORS) {
            if (index > (event_batch->first.size() + event_batch->second.size())) {
                throw std::runtime_error("Seeking iterator after end");
            }
        }

        return *this;
    }

    constexpr Batch_Iterator &operator++() {
        return (*this).operator++(1);
    }

    constexpr T &operator*() const {
        if constexpr (DEBUG_ITERATORS) {
            if (index < event_batch->first.size()) {
                return event_batch->first[index];
            } else {
                size_t second_index = index - event_batch->first.size();
                if constexpr (!DEBUG_ITERATORS) {
                    return event_batch->second[second_index];
                } else {
                    if (second_index < event_batch->second.size()) {
                        return event_batch->second[second_index];
                    } else {
                        throw std::runtime_error("Invalid iterator");
                    }
                }
            }
        }
    }
private:
    Batch<T, S> *event_batch;
    size_t index; // TODO: This is a hack to make the queue work with MSVC iterator checks. This ideally would be an iterator.
};

#if defined(_MSC_VER)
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
#endif