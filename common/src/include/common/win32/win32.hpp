#pragma once

#include <common/container.hpp>
#include <common/filesystem.hpp>

namespace w32 {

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

}

namespace lib {

using handle_type = HANDLE;
using handle = w32::handle;

}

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
    socket(socket &&other);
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
    template <const char Function[]>
    static bool check_receive_result(int result);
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

#pragma region wrapped_socket

template <size_t S>
struct wrapped_socket : private socket {
    using socket::bind;
    using socket::local_address;
    using socket::remote_address;
    using socket::base;
    using socket::set_broadcast;

    void connect(const sockaddr_in &address) {
        if (pending_operation) {
            socket::cancel();
            pending_operation = false;
        }

        socket::connect(address);
    }

    void send(std::span<const std::byte> buffer) {
        std::span<std::byte> coerced{ const_cast<std::byte *>(buffer.data()), buffer.size() };
        socket::send(coerced);
    }

    void send_to(std::span<const std::byte> buffer, const sockaddr_in &address) {
        std::span<std::byte> coerced{ const_cast<std::byte *>(buffer.data()), buffer.size() };
        socket::send_to(coerced, address);
    }

    [[nodiscard]] std::optional<std::span<std::byte>> receive() {
        if (pending_operation) {
            if (pending_operation_is_recvfrom) {
                throw std::runtime_error("Mismatched call to receive after calling receive_from and not getting a result");
            }

            std::span<std::byte> result = socket::get_overlapped_result({ storage->buffer.data(), storage->buffer.capacity() }, storage->overlapped);
            pending_operation = false;
            return result;
        } else {
            storage->overlapped = {};
            storage->overlapped.hEvent = storage->overlapped_event.base();
            if (auto opt = socket::receive({ storage->buffer.data(), storage->buffer.capacity() }, storage->overlapped); opt.has_value()) {
                return *opt;
            } else {
                pending_operation = true;
                pending_operation_is_recvfrom = false;
                return std::nullopt;
            }
        }
    }

    [[nodiscard]] std::optional<std::tuple<std::span<std::byte>, sockaddr_in>> receive_from() {
        if (pending_operation) {
            if (!pending_operation_is_recvfrom) {
                throw std::runtime_error("Mismatched call to receive_from after calling receive and not getting a result");
            }

            std::span<std::byte> result = socket::get_overlapped_result({ storage->buffer.data(), storage->buffer.capacity() }, storage->overlapped);
            pending_operation = false;
            return std::make_pair(result, storage->address);
        } else {
            storage->overlapped = {};
            storage->overlapped.hEvent = storage->overlapped_event.base();
            if (auto opt = socket::receive_from({ storage->buffer.data(), storage->buffer.capacity() }, storage->overlapped, storage->address, storage->address_length); opt.has_value()) {
                return std::make_pair(*opt, storage->address);
            } else {
                pending_operation = true;
                pending_operation_is_recvfrom = true;
                return std::nullopt;
            }
        }
    }

    lib::handle_type synchronisation_handle() const {
        return storage->overlapped_event.base();
    }
private:
    // Everything in this struct needs to have a stable pointer because of WSARecv and WSARecvFrom with Overlapped I/O.
    struct Storage {
        event overlapped_event{ true, false };
        OVERLAPPED overlapped;
        sockaddr_in address;
        INT address_length;
        lib::inplace_vector<std::byte, S> buffer;
    };

    std::unique_ptr<Storage> storage = std::make_unique<Storage>();
    bool pending_operation = false;
    bool pending_operation_is_recvfrom = false;
};

#pragma endregion

}