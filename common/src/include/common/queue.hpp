#pragma once

#include <bit>

#if defined(_DEBUG)
constexpr bool DEBUG_ITERATORS = true;
#else
constexpr bool DEBUG_ITERATORS = false;
#endif

template <size_t N>
concept Even = std::has_single_bit(N);

template <typename Queue_Base>
struct Batch_Base {
    Queue_Base *queue_base;
    size_t head_index = 0;
    size_t tail_index = 0;

    Batch_Base() noexcept = default;

    Batch_Base(Queue_Base *queue_base, size_t head_index, size_t tail_index) noexcept : queue_base{ queue_base }, head_index{ head_index }, tail_index{ tail_index } {}

    void release() {
        queue_base->release(head_index, tail_index);
    }
};

template <typename T, size_t S>
    requires Even<S> // So the head and tail can be monotonically increasing and indexed by taking all the bits up to and including the set bit in S.
struct Queue_Buffer {
    alignas(T) std::byte buffer[sizeof(T) * S];

    void buffer_release(size_t head_index, size_t tail_index) {
        for (size_t counter = head_index; counter != tail_index; counter++) {
            size_t item_index = counter & (S - 1);
            T &item = reinterpret_cast<T *>(buffer)[item_index];
            item.~T();
        }
    }
};

template <typename T, size_t S, template <typename, size_t> typename Queue>
auto pull_batch(Queue<T, S> &queue) {
    typename Queue<T, S>::batch_base batch_base = queue.pull();
    return typename Queue<T, S>::batch{ batch_base };
}

template <typename T, size_t S, typename Resource>
struct Batch_Iterator;

template <typename T, size_t S, typename Resource>
struct Batch {
    friend struct Batch_Iterator<T, S, Resource>;

    constexpr Batch(Resource resource) noexcept : resource(resource) {}

    constexpr ~Batch() {
        resource.release();
    }

    constexpr Batch_Iterator<T, S, Resource> begin() {
        return Batch_Iterator{ this, resource.head_index };
    }

    constexpr Batch_Iterator<T, S, Resource> end() {
        return Batch_Iterator{ this, resource.tail_index };
    }

    constexpr size_t size() const {
        return resource.tail_index - resource.head_index;
    }

    constexpr bool empty() const {
        return resource.tail_index == resource.head_index;
    }
private:
    Resource resource;
};

template <typename T, size_t S, typename Resource>
struct Batch_Iterator {
    using value_type = T;
    using difference_type = ptrdiff_t;

    constexpr Batch_Iterator() noexcept : batch(nullptr), index(SIZE_MAX) {}

    constexpr Batch_Iterator(Batch<T, S, Resource> *batch, size_t index) noexcept : batch(batch), index(index) {}

    constexpr Batch_Iterator &operator=(const Batch_Iterator &other) {
        batch = other.batch;
        index = other.index;
        return *this;
    }

    constexpr ptrdiff_t operator-(const Batch_Iterator &other) const {
        return static_cast<ptrdiff_t>(index) - static_cast<ptrdiff_t>(other.index);
    }

    constexpr bool operator==(const Batch_Iterator &other) const {
        if constexpr (DEBUG_ITERATORS) {
            if (batch != other.batch) {
                throw std::runtime_error("Incompatible iterators");
            }
        }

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

    constexpr T &operator*() const {
        size_t item_index = index & (S - 1);
        return reinterpret_cast<T *>(batch->resource.queue_base->buffer)[item_index];
    }
private:
    Batch<T, S, Resource> *batch;
    size_t index; // TODO: This is a hack to make the queue work with MSVC iterator checks. This ideally would be an iterator.
};

#pragma region Atomic
template <typename T, size_t S>
struct Atomic_Queue_Base : Queue_Buffer<T, S> {
    std::atomic<size_t> tail{ 0 };
    std::atomic<size_t> head{ 0 };

    void release(size_t head_index, size_t tail_index) {
        this->buffer_release(head_index, tail_index);

        size_t current_head = head.load(std::memory_order_relaxed);
        size_t count = tail_index - head_index;
        head.store(current_head + count, std::memory_order_release);
    }
};

template <typename T, size_t S>
struct Atomic_Queue : private Atomic_Queue_Base<T, S> {
    using batch_base = Batch_Base<Atomic_Queue_Base<T, S>>;
    using batch = Batch<T, S, batch_base>;

    template <typename Event>
        requires std::is_nothrow_convertible_v<std::remove_cvref_t<Event>, T>
    [[nodiscard]] constexpr void push(Event &&event) {
        size_t current_head = this->head.load(std::memory_order_acquire);
        size_t current_tail = this->tail.load(std::memory_order_relaxed);

        if ((current_tail - current_head) == S) {
            throw std::runtime_error("Queue full");
        }

        size_t index = current_tail & (S - 1); // Because S is a power of 2, this is the same as tail % S.
        T *destination = reinterpret_cast<T *>(this->buffer) + index;
        new (destination) T(std::forward<Event>(event));

        this->tail.store(current_tail + 1, std::memory_order_release);
    }

    [[nodiscard]] constexpr batch_base pull() {
        size_t current_head = this->head.load(std::memory_order_relaxed);
        size_t current_tail = this->tail.load(std::memory_order_acquire);
        return batch_base{ this, current_head, current_tail };
    }
};
#pragma endregion Atomic

#if defined(_MSC_VER)
// TODO: Separate synchronisation state as with the atomic queue.
template <typename T, size_t S>
struct Semaphore_Queue : public Atomic_Queue<T, S> {
    w32::handle semaphore;

    Semaphore_Queue() {
        if ((semaphore = w32::handle{ CreateSemaphoreW(NULL, 0, S, NULL) }) == NULL) {
            w32::error("CreateSemaphoreW");
        }
    }

    template <typename Event>
        requires std::is_nothrow_convertible_v<std::remove_cvref_t<Event>, T>
    [[nodiscard]] constexpr void push(Event &&event) {
        Atomic_Queue<T, S>::push(std::forward<Event>(event));

        if (ReleaseSemaphore(semaphore.base(), 1, NULL) == 0) {
            w32::error("ReleaseSemaphore");
        }
    }
};
#endif