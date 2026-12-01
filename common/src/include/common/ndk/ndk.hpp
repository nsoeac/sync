#pragma once

#include <common/container.hpp>
#include <common/filesystem.hpp>

namespace ndk {

struct fd {
    fd() = default;
    explicit fd(int file_descriptor);
    ~fd();
    fd(const fd &);
    fd &operator=(const fd &);
    fd(fd &&);
    fd &operator=(fd &&);
    int base() const;
    operator bool() const;
protected:
    int fd_ = -1;
};

}

namespace lib {

using handle_type = int;
using handle = ndk::fd;

}

namespace ndk {

template <typename T>
[[noreturn]] void unexpected(std::string_view function_name, const T &return_value) {
    throw std::runtime_error(std::format("{} returned an unexpected value: {}", function_name, return_value));
}

template <typename T>
[[noreturn]] void unexpected(std::string_view function_name, const T &return_value, const T &expected_value) {
    throw std::runtime_error(std::format("{} returned an unexpected value: {} (expected {})", function_name, return_value, expected_value));
}

void error_jni(JNIEnv *env, std::string_view function_name);
void error_jni_runtime(JNIEnv *env, std::string_view error_message);
[[noreturn]] void error(std::string_view function_name);
[[noreturn]] void error(std::string_view function_name, int result);
void error_or_zero_success(std::string_view function_name, int result);
int validate_fd(std::string_view function_name, int file_descriptor);
JavaVM *get_java_vm(JNIEnv *env);

namespace detail {

int create_timerfd(const clockid_t &clock, int flags);
int create_eventfd(int initial_value, int flags);
int create_epoll(int flags);
void close_fd(int &file_descriptor);
int duplicate_fd(int file_descriptor);

template <typename T, typename U>
timespec get_timespec(std::chrono::duration<T, U> duration) {
    timespec time_spec = {};
    std::chrono::seconds seconds = std::chrono::duration_cast<std::chrono::seconds>(duration);
    std::chrono::nanoseconds nanoseconds_only = duration - seconds;
    time_spec.tv_sec = seconds.count();
    time_spec.tv_nsec = nanoseconds_only.count();
    return time_spec;
}

template <typename T>
void write(int file_descriptor, const T &data) {
    static constexpr size_t EXPECTED_RESULT = sizeof(T);

    size_t result = ::write(file_descriptor, &data, EXPECTED_RESULT);
    if (result == EXPECTED_RESULT) {
        return;
    } else if (result == static_cast<size_t>(-1)) {
        error("write");
    } else {
        unexpected("write", result, EXPECTED_RESULT);
    }
}

template <typename T>
[[nodiscard]] size_t unchecked_read(int file_descriptor, T &value) {
    return ::read(file_descriptor, &value, sizeof(value));
}

template <typename T>
[[nodiscard]] T read(int file_descriptor) {
    static constexpr size_t EXPECTED_RESULT = sizeof(T);

    T value;
    size_t result = unchecked_read(file_descriptor, value);
    if (result == EXPECTED_RESULT) {
        return value;
    } else if (result == static_cast<size_t>(-1)) {
        error("read");
    } else {
        unexpected("read", result, EXPECTED_RESULT);
    }
}

template <typename T>
bool read_discard_nonblocking(int file_descriptor) {
    uint64_t value;
    static constexpr size_t EXPECTED_RESULT = sizeof(value);
    size_t result = unchecked_read(file_descriptor, value);
    if (result == EXPECTED_RESULT) {
        return true;
    } else if (result == static_cast<size_t>(-1)) {
        if (errno == EWOULDBLOCK) {
            return false;
        } else {
            error("read");
        }
    } else {
        unexpected("read", result, EXPECTED_RESULT);
    }
}

}

struct timer_fd : fd {
    timer_fd() = default;
    timer_fd(const clockid_t &clock, int flags);
    void disarm();
    void reset();
    [[nodiscard]] itimerspec get_time() const;
    [[nodiscard]] bool signaled() const;

    template <typename T, typename U>
    void arm_periodic(std::chrono::duration<T, U> period) {
        arm(period, period);
    }

    template <typename T, typename U>
    void arm_once(std::chrono::duration<T, U> due) {
        arm(due, {});
    }

    template <typename T, typename U>
    void arm(std::chrono::duration<T, U> due, std::chrono::duration<T, U> period) {
        itimerspec timer_spec = {};
        timer_spec.it_value = detail::get_timespec(due);
        timer_spec.it_interval = detail::get_timespec(period);

        if ((timer_spec.it_value.tv_sec == 0) && (timer_spec.it_value.tv_nsec == 0)) {
            throw std::runtime_error("Should not disarm timer using arm");
        }

        int result = timerfd_settime(this->fd_, 0, &timer_spec, nullptr);
        if (result == 0) {
            return;
        } else if (result == -1) {
            error("timerfd_settime");
        } else {
            unexpected("timerfd_settime", result);
        }
    }
};

struct event_fd : fd {
    explicit event_fd(int initial_value, int flags);
    [[nodiscard]] bool signaled() const;
    void signal();
    void reset();
    void wait() const;
};

struct epoll : fd {
    epoll(int flags = 0);
    void add(int fd, uint32_t events, epoll_data_t data);
    void mod(int fd, uint32_t events, epoll_data_t data);
    void del(int fd, bool ignore_ebadf_and_enoent = false);
    epoll_event wait();
};

// IPv4 UDP with synchronous send and asynchronous receive with Overlapped I/O.
struct socket : fd {
    socket();
    void connect(const sockaddr_in &address);
    void bind(const sockaddr_in &address);
    void send(std::span<const std::byte> buffer);
    void send_to(std::span<const std::byte> buffer, const sockaddr_in &address);
    void set_broadcast();
    [[nodiscard]] std::optional<std::span<std::byte>> receive(std::span<std::byte> buffer);
    [[nodiscard]] std::optional<std::tuple<std::span<std::byte>, sockaddr_in>> receive_from(std::span<std::byte> buffer);
    [[nodiscard]] sockaddr_in local_address() const;
    [[nodiscard]] sockaddr_in remote_address() const;
private:
    template <const char Function[]>
    static std::optional<std::span<std::byte>> handle_receive(std::span<std::byte> &buffer, size_t bytes_received);
    template <const char Function[]>
    bool handle_send(std::span<const std::byte> &buffer, size_t result);
};

struct thread {
    thread() = default;
    explicit thread(pthread_t handle);
    explicit thread(pthread_t handle, std::string_view thread_name);
    thread(thread &&other);
    thread &operator=(thread &&other);
    ~thread();
    void join();
    [[nodiscard]] bool joinable() const;
    [[nodiscard]] operator bool() const;
private:
    pthread_t thread_ = 0;
};

struct mutex {
    mutex();
    void lock() const;
    void release() const;
    ~mutex();
protected:
    pthread_mutex_t handle;
};

template <size_t S>
struct wrapped_socket : private socket {
    using socket::connect;
    using socket::bind;
    using socket::local_address;
    using socket::remote_address;
    using socket::send;
    using socket::send_to;
    using socket::set_broadcast;

    [[nodiscard]] std::optional<std::span<std::byte>> receive() {
        return socket::receive({ buffer.data(), buffer.capacity() });
    }

    [[nodiscard]] std::optional<std::tuple<std::span<std::byte>, sockaddr_in>> receive_from() {
        return socket::receive_from({ buffer.data(), buffer.capacity() });
    }

    lib::handle_type synchronisation_handle() const {
        return socket::base();
    }
private:
    lib::inplace_vector<std::byte, S> buffer;
};

}