#pragma once

template <size_t N>
concept Even = std::has_single_bit(N);

template <typename T, size_t S>
    requires Even<S> // So the head and tail can be monotonically increasing and indexed by taking all the bits up to and including the set bit in S.
struct Queue_Buffer {
    constexpr T &get_item(size_t index) {
        return *get_item_location(index);
    }

    constexpr void buffer_release(size_t head_index, size_t tail_index) {
        std::ranges::for_each(std::ranges::iota_view(head_index, tail_index), [this](size_t index) { get_item(index).~T(); });
    }

    template <typename T>
    constexpr void emplace(T &&item, size_t index) {
        T *item_location = get_item_location(index);
        new (item_location) T(std::forward<T>(item));
    }
private:
    alignas(T) std::byte buffer[sizeof(T) * S];

    constexpr T *get_item_location(size_t index) {
        size_t buffer_index = index & (S - 1);
        return reinterpret_cast<T *>(buffer) + buffer_index;
    }

    static constexpr size_t get_buffer_index(size_t index) {
        return;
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

    friend struct iterator_type;

    constexpr Batch() noexcept = default;

    constexpr Batch(Queue_Base *queue_base, size_t head_index, size_t tail_index) noexcept : queue_base{ queue_base }, head_index{ head_index }, tail_index{ tail_index } {}

    constexpr ~Batch() {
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

    constexpr Batch_Iterator &operator=(const Batch_Iterator &other) {
        batch = other.batch;
        index = other.index;
        return *this;
    }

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
        check_index_validity();
        return *this;
    }

    constexpr Batch_Iterator &operator++() {
        index++;
        check_index_validity();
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

    constexpr void check_index_validity() const {
        if (index > batch->size()) {
            throw std::runtime_error("Can't seek index past range end");
        }
    }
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
    using batch_type = Batch<T, S, Atomic_Queue_Base<T, S>>;

    template <typename Event>
    [[nodiscard]] constexpr void push(Event &&event) {
        size_t current_head = this->head.load(std::memory_order_acquire);
        size_t current_tail = this->tail.load(std::memory_order_relaxed);

        if ((current_tail - current_head) != S) {
            this->emplace(std::forward<T>(event), current_tail);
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