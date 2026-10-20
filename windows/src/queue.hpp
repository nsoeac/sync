#pragma once

#if defined(_DEBUG)
constexpr bool DEBUG_ITERATORS = true;
#else
constexpr bool DEBUG_ITERATORS = false;
#endif

template <typename T, size_t S>
struct Event_Batch;

template <typename T, size_t S>
struct Event_Batch_Iterator;

template <typename T, size_t S>
    requires(std::popcount(S) == 1) // So the head and tail can be monotonically increasing.
struct Event_Queue {
    friend struct Event_Batch<T, S>;

    template <typename Event>
        requires std::same_as<std::remove_cvref_t<Event>, T>
    void push(Event &&event) {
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

    Event_Batch<T, S> pull() {
        size_t current_head = head.load(std::memory_order_relaxed);
        size_t current_tail = tail.load(std::memory_order_acquire);

        size_t available = current_tail - current_head;

        if (available == 0) {
            return Event_Batch{ *this, available, {}, {} };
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

        return Event_Batch{ *this, available, first, second };
    }
private:
    alignas(T) std::byte buffer[sizeof(T) * S];
    std::atomic<size_t> tail{ 0 };
    std::atomic<size_t> head{ 0 };
};

template <typename T, size_t S>
struct Event_Batch {
    friend struct Event_Batch_Iterator<T, S>;

    constexpr Event_Batch(Event_Queue<T, S> &event_queue, size_t count, std::span<T> first, std::span<T> second) noexcept : event_queue(event_queue), count(count), first(first), second(second) {}

    constexpr ~Event_Batch() {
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

    constexpr Event_Batch_Iterator<T, S> begin() {
        return Event_Batch_Iterator(*this, first.begin());
    }

    constexpr Event_Batch_Iterator<T, S> end() {
        return Event_Batch_Iterator(*this, second.end());
    }
private:
    Event_Queue<T, S> &event_queue;
    size_t count;
    std::span<T> first;
    std::span<T> second;
};

template <typename T, size_t S>
struct Event_Batch_Iterator {
    constexpr Event_Batch_Iterator(Event_Batch<T, S> &event_batch, std::span<T>::iterator span_iterator) noexcept : event_batch(event_batch), span_iterator(span_iterator) {}

    constexpr bool operator==(const Event_Batch_Iterator &other) const {
        if constexpr (DEBUG_ITERATORS) {
            if (&event_batch != &other.event_batch) {
                throw std::runtime_error("Incompatible iterators");
            }
        }

        return span_iterator == other.span_iterator;
    }

    constexpr Event_Batch_Iterator &operator++() {
        ++span_iterator;

        if (span_iterator == event_batch.first.end()) {
            span_iterator = event_batch.second.begin();
        }

        return *this;
    }

    constexpr T &operator*() {
        if constexpr (DEBUG_ITERATORS) {
            if (!((span_iterator >= event_batch.first.begin()) && (span_iterator < event_batch.first.end()))) {
                if (!((span_iterator >= event_batch.second.begin()) && (span_iterator < event_batch.second.end()))) {
                    throw std::runtime_error("Invalid iterator");
                }
            }
        }

        return *span_iterator;
    }
private:
    Event_Batch<T, S> &event_batch;
    std::span<T>::iterator span_iterator;
};