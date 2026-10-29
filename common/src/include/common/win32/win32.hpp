#pragma once

namespace lib {
namespace networking {
struct receive_state;
}
}

namespace w32 {

struct timer;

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

[[nodiscard]] std::string format_address(const SOCKADDR_IN &address);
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

struct thread : handle {
    thread() = default;
    explicit thread(HANDLE handle, std::string_view thread_name = "");
    thread(const thread &) = delete;
    thread &operator=(const thread &) = delete;
    thread(thread &&other);
    thread &operator=(thread &&other);
    ~thread();
    void join();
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

// TODO: Only supports IPv4 and overlapped for now. At least one reason is broadcasts.
struct socket {
    socket() = default;
    socket(const ADDRINFO &hints);
    socket &operator=(socket &&other);
    ~socket();
    void connect(const SOCKADDR_IN &address);
    void bind(const SOCKADDR_IN &address);
    void send(std::span<const std::byte> buffer);
    void send_to(std::span<const std::byte> buffer, const SOCKADDR_IN &address);
    void cancel();
    void set_broadcast();
    [[nodiscard]] std::optional<std::span<std::byte>> receive(lib::networking::receive_state &resource);
    [[nodiscard]] std::optional<std::span<std::byte>> receive_from(lib::networking::receive_state &resource);
    [[nodiscard]] std::span<std::byte> get_overlapped_result(lib::networking::receive_state &resource);
    [[nodiscard]] SOCKADDR_IN local_address() const;
    [[nodiscard]] SOCKADDR_IN remote_address() const;
    [[nodiscard]] SOCKET base() const;
private:
    static std::nullopt_t handle_async_failure();
    static WSABUF get_wsabuf(std::span<const std::byte> buffer);
    SOCKET socket_ = INVALID_SOCKET;
};

[[noreturn]] void error_code(std::string_view function, DWORD error_code);
[[noreturn]] void error(std::string_view function);
[[noreturn]] void error_wsa(std::string_view function);
[[nodiscard]] HANDLE module_handle();
[[nodiscard]] std::string cwd();
[[nodiscard]] HANDLE duplicate(HANDLE handle);
void close(HANDLE &handle);
void hresult(HRESULT result);
void wait(const handle &handle);
void close_socket(SOCKET &socket);
DWORD wait_for_multiple_objects(std::span<const HANDLE> handles);

}

template <>
struct std::formatter<SOCKADDR_IN> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const SOCKADDR_IN &address, auto &context) const {
        return std::ranges::copy(w32::detail::format_address(address), context.out()).out;
    }
};