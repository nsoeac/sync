#pragma once

namespace w32 {

namespace detail {

template <typename T, typename U>
[[nodiscard]] LONGLONG to_100ns_intervals(std::chrono::duration<T, U> duration) {
    LONGLONG count = static_cast<LONGLONG>(std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count() / 100);
    return count;
}

template <typename T, typename U>
[[nodiscard]] LONG to_ms(std::chrono::duration<T, U> duration) {
    LONG count = static_cast<LONG>(std::chrono::duration_cast<std::chrono::milliseconds>(duration).count());
    return count;
}

[[nodiscard]] bool is_signaled(const HANDLE &handle);

}

struct handle {
    handle() = default;
    explicit handle(HANDLE handle);
    ~handle();
    handle(const handle &);
    handle &operator=(const handle &);
    handle(handle &&);
    handle &operator=(handle &&);
    HANDLE base() const;
    operator bool() const;
protected:
    HANDLE handle_ = NULL;
};

static_assert(sizeof(handle) == sizeof(HANDLE));

struct thread : handle {
    thread() = default;
    explicit thread(HANDLE handle, std::string_view thread_name = "");
    thread(const thread &) = delete;
    thread &operator=(const thread &) = delete;
    thread(thread &&other);
    thread &operator=(thread &&other);
    ~thread();
    void join();
    [[nodiscard]] bool joinable() const;
};

struct event : handle {
    event() = default;
    explicit event(bool manual_reset, bool initial_state);
    void signal();
    void reset();
    void wait() const;
    [[nodiscard]] bool signaled() const;
};

struct timer : handle {
    timer() = default;
    explicit timer(bool manual_reset);
    void disarm();
    void signal();
    [[nodiscard]] bool armed() const;
    [[nodiscard]] bool signaled() const;

    template <typename T, typename U>
    void arm(std::chrono::duration<T, U> due, std::chrono::duration<T, U> period) {
        LARGE_INTEGER converted_due{ .QuadPart = -detail::to_100ns_intervals(due) };
        LONG converted_period = detail::to_ms(period);
        arm_implementation(converted_due, converted_period);
    }

    template <typename T, typename U>
    void arm_periodic(std::chrono::duration<T, U> period) {
        arm(period, period);
    }

    template <typename T, typename U>
    void arm_once(std::chrono::duration<T, U> due) {
        arm(due, {});
    }
private:
    void arm_implementation(const LARGE_INTEGER &due, const LONG &period);
};

// IPv4 UDP with synchronous send and asynchronous receive with Overlapped I/O.
struct socket {
    socket();
    socket(socket &&) = default;
    socket &operator=(socket &&other);
    ~socket();
    void connect(const SOCKADDR_IN &address);
    void bind(const SOCKADDR_IN &address);
    void send(std::span<std::byte> buffer);
    void send_to(std::span<std::byte> buffer, const SOCKADDR_IN &address);
    void cancel();
    void set_broadcast();
    // Reference should remain stable for the duration of the operation.
    [[nodiscard]] std::optional<std::span<std::byte>> receive(std::span<std::byte> buffer, OVERLAPPED &overlapped);
    // References should remain stable for the duration of the operation.
    [[nodiscard]] std::optional<std::span<std::byte>> receive_from(std::span<std::byte> buffer, OVERLAPPED &overlapped, SOCKADDR_IN &address, INT &address_length);
    [[nodiscard]] std::span<std::byte> get_overlapped_result(std::span<std::byte> buffer, OVERLAPPED &overlapped);
    [[nodiscard]] SOCKADDR_IN local_address() const;
    [[nodiscard]] SOCKADDR_IN remote_address() const;
    [[nodiscard]] SOCKET base() const;
private:
    void close();
    static std::span<std::byte> get_subspan(const DWORD &bytes_received, const std::span<std::byte> &buffer);
    [[noreturn]] static void socket_error(std::string_view function, int result);
    [[noreturn]] static void socket_error_code(std::string_view function, int result, int code);
    [[noreturn]] static void bool_error(std::string_view function, BOOL result);
    SOCKET handle = INVALID_SOCKET;
};

struct mutex : handle {
    mutex();
    void lock() const;
    void release() const;
};

[[noreturn]] void error_code(std::string_view function, DWORD error_code);
[[noreturn]] void error(std::string_view function);
[[noreturn]] void wsa_error(std::string_view function);
[[nodiscard]] HANDLE module_handle();
[[nodiscard]] std::string cwd();
[[nodiscard]] HANDLE duplicate(HANDLE handle);
void close(HANDLE &handle);
void hresult(HRESULT result);
void wait(const handle &handle);
DWORD wait_for_multiple_objects(std::span<const HANDLE> handles);

}