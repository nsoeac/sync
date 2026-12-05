#include "ndk.hpp"

#include <common/networking.hpp>

namespace ndk {

static_assert(sizeof(fd) == sizeof(int));

namespace detail {

int validate_fd(std::string_view function_name, int file_descriptor) {
    if (file_descriptor != -1) {
        return file_descriptor;
    } else {
        error(function_name);
    }
}

int create_timerfd(const clockid_t &clock, int flags) {
    int file_descriptor = timerfd_create(clock, flags);
    return validate_fd("timerfd_create", file_descriptor);
}

int create_eventfd(int initial_value, int flags) {
    int file_descriptor = eventfd(initial_value, flags);
    return validate_fd("eventfd", file_descriptor);
}

int create_epoll(int flags) {
    int file_descriptor = epoll_create1(flags);
    if (file_descriptor > -1) {
        return file_descriptor;
    } else if (file_descriptor == -1) {
        error("epoll_create1");
    } else {
        unexpected("epoll_create1", file_descriptor);
    }
}

void close_fd(int &file_descriptor) {
    if (file_descriptor != -1) {
        int result = close(file_descriptor);
        if (result == 0) {
            file_descriptor = -1;
        } else if (result == -1) {
            error("close");
        } else {
            unexpected("close", result);
        }
    }
}

int duplicate_fd(int file_descriptor) {
    int duplicated_file_descriptor = dup(file_descriptor);
    return validate_fd("dup", duplicated_file_descriptor);
}

}

namespace {

jclass get_runtime_exception_class(JNIEnv *env) {
    jclass clazz = env->FindClass("java/lang/RuntimeException");

    if (clazz == jclass{}) {
        throw std::runtime_error("JNIEnv::FindClass failed");
    }

    return clazz;
}

}

void error_jni(JNIEnv *env, std::string_view function_name) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("{} failed", function_name);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void error_jni_runtime(JNIEnv *env, std::string_view reason) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("Runtime error occurred: {}", reason);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

[[nodiscard]] std::string error_string(std::string_view function_name) {
    const char *error_name = strerrorname_np(errno);
    return std::format("Linux error {} ({}) occurred while calling {}: {}", error_name, errno, function_name, strerrordesc_np(errno));
}

[[noreturn]] void error(std::string_view function_name) {
    throw std::runtime_error(error_string(function_name));
}

[[noreturn]] void error(std::string_view function_name, int result) {
    throw std::runtime_error(std::format("Linux error {} occurred while calling {}: {}", result, function_name, strerrordesc_np(result)));
}

void error_or_zero_success(std::string_view function_name, int result) {
    if (result == 0) {
        return;
    } else if (result == -1) {
        error(function_name);
    } else {
        unexpected(function_name, result);
    }
}

JavaVM *get_java_vm(JNIEnv *env) {
    JavaVM *java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        jclass runtime_exception_class = get_runtime_exception_class(env);
        env->ThrowNew(runtime_exception_class, "Could not get JavaVM");
    }

    return java_vm;
}

fd::fd(int file_descriptor) : fd_(file_descriptor) {}

fd::~fd() {
    detail::close_fd(fd_);
}

fd::fd(const fd &other) {
    fd_ = detail::duplicate_fd(other.fd_);
}

fd &fd::operator=(const fd &other) {
    detail::close_fd(fd_);
    fd_ = detail::duplicate_fd(other.fd_);
    return *this;
}

fd::fd(fd &&other) {
    std::swap(fd_, other.fd_);
}

fd &fd::operator=(fd &&other) {
    detail::close_fd(fd_);
    std::swap(fd_, other.fd_);
    return *this;
}

int fd::base() const {
    return fd_;
}

fd::operator bool() const {
    return fd_ != -1;
}

timer_fd::timer_fd(const clockid_t &clock, int flags) : fd{ detail::create_timerfd(clock, flags) } {}

void timer_fd::disarm() {
    static constexpr itimerspec TIMER_SPEC = {};
    int result = timerfd_settime(this->fd_, 0, &TIMER_SPEC, nullptr);
    error_or_zero_success("timerfd_settime", result);
    reset();
}

void timer_fd::reset() {
    uint64_t value;
    size_t result = detail::unchecked_read(this->fd_, value);
    if (result == static_cast<uint64_t>(-1)) {
        if (errno != EWOULDBLOCK) {
            error("read", result);
        }
    }
}

[[nodiscard]] itimerspec timer_fd::get_time() const {
    itimerspec timer_spec;
    int result = timerfd_gettime(fd_, &timer_spec);
    if (result == 0) {
        return timer_spec;
    } else if (result == -1) {
        error("timerfd_gettime");
    } else {
        unexpected("timerfd_gettime", result);
    }
}

[[nodiscard]] bool timer_fd::signaled() const {
    return detail::read<uint64_t>(this->fd_) != 0;
}

event_fd::event_fd(int initial_value, int flags) : fd{ detail::create_eventfd(initial_value, flags) } {}

void event_fd::wait() const {
    pollfd event{};
    event.events = POLLIN;
    event.fd = fd_;
    int result = poll(&event, 1, -1);
    if (result == 1) {
        return;
    } else if (result == -1) {
        error("poll");
    } else {
        unexpected("poll", result);
    }
}

[[nodiscard]] bool event_fd::signaled() const {
    pollfd event{};
    event.events = POLLIN;
    event.fd = fd_;
    int result = poll(&event, 1, 0);
    if (result == -1) {
        error("poll");
    } else if (result == 1) {
        return true;
    } else if (result == 0) {
        return false;
    } else {
        error("poll", result);
    }
}

void event_fd::signal() {
    detail::write<uint64_t>(fd_, 1);
}

void event_fd::reset() {
    detail::read_discard_nonblocking<uint64_t>(fd_);
}

epoll::epoll(int flags) : fd{ detail::create_epoll(flags) } {}

void epoll::add(int fd, uint32_t events, epoll_data_t data) {
    epoll_event event = { .events = events, .data = data };
    int result = epoll_ctl(this->fd_, EPOLL_CTL_ADD, fd, &event);
    error_or_zero_success("epoll_ctl (EPOLL_CTL_ADD)", result);
}

void epoll::mod(int fd, uint32_t events, epoll_data_t data) {
    epoll_event event = { .events = events, .data = data };
    int result = epoll_ctl(this->fd_, EPOLL_CTL_MOD, fd, &event);
    error_or_zero_success("epoll_ctl (EPOLL_CTL_MOD)", result);
}

void epoll::del(int fd, bool ignore_ebadf_and_enoent) {
    int result = epoll_ctl(this->fd_, EPOLL_CTL_DEL, fd, nullptr);
    if (result != 0 && !(ignore_ebadf_and_enoent && ((errno == EBADF) || (errno == ENOENT)))) {
        error_or_zero_success("epoll_ctl (EPOLL_CTL_DEL)", result);
    }
}

epoll_event epoll::wait() {
    epoll_event event = {};
    while (true) {
        int result = epoll_wait(this->fd_, &event, 1, -1);
        if (result != -1) {
            return event;
        } else {
            if (errno == EINTR) {
                print_error("epoll_wait set errno to EINTR ({})", EINTR);
                throw std::runtime_error("Invalid shutdown sequence?");
            } else {
                error("epoll_wait");
            }
        }
    }
}

thread::thread(pthread_t handle) : thread_(handle) {}

thread::thread(pthread_t handle, std::string_view thread_name) : thread_(handle) {
    if (thread_name.size() <= 15 /* Limit imposed by pthread_setname_np. */) {
        int result = pthread_setname_np(thread_, thread_name.data());
        if (result != 0) {
            error("pthread_setname_np", result);
        }
    } else {
        throw std::runtime_error(std::format("Can't call pthread_setname_np with thread name \"{}\" as it's {} bytes long (15 is the maximum)", thread_name, thread_name.size()));
    }
}

thread::thread(thread &&other) {
    std::swap(thread_, other.thread_);
}

thread &thread::operator=(thread &&other) {
    join();
    std::swap(thread_, other.thread_);
    return *this;
}

thread::~thread() {
    join();
}

void thread::join() {
    if (joinable()) {
        void *return_value;
        int result = pthread_join(thread_, &return_value);
        if (result != 0) {
            error("pthread_join", result);
        }
        thread_ = 0;
    }
}

[[nodiscard]] bool thread::joinable() const {
    return thread_ != 0;
}

[[nodiscard]] thread::operator bool() const {
    return joinable();
}

mutex::mutex() {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmany-braces-around-scalar-init"
    static constexpr pthread_mutexattr_t ATTRIBUTE{ PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP }; // TODO: Change to non-error checking. Currently we only do release builds for Android so there's no value to check for this.
    if (int result = pthread_mutex_init(&handle, &ATTRIBUTE) != 0) {
        unexpected("pthread_mutex_init", result);
    }
#pragma clang diagnostic pop
}

void mutex::lock() const {
    if (int result = pthread_mutex_lock(const_cast<pthread_mutex_t *>(&handle)) != 0) {
        error("pthread_mutex_lock", result);
    }
}

void mutex::release() const {
    if (int result = pthread_mutex_unlock(const_cast<pthread_mutex_t *>(&handle)) != 0) {
        error("pthread_mutex_unlock", result);
    }
}

mutex::~mutex() {
    if (int result = pthread_mutex_destroy(&handle) != 0) {
        error("pthread_mutex_destroy", result);
    }
}

#pragma region socket

template <const char Function[]>
std::optional<std::span<std::byte>> socket::handle_receive(std::span<std::byte> &buffer, size_t bytes_received) {
    if (bytes_received == static_cast<size_t>(-1)) {
        if (errno == EWOULDBLOCK) {
            return std::nullopt;
        } else {
            error(Function);
        }
    } else if (bytes_received >= 0) {
        if (bytes_received <= buffer.size()) {
            return buffer.subspan(0, bytes_received);
        } else {
            throw std::runtime_error(std::format("Received too much: {} (expected at most {})", bytes_received, buffer.size()));
        }
    } else {
        unexpected(Function, bytes_received);
    }
}

socket::socket() {
    if (this->fd_ = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, IPPROTO_UDP); this->fd_ == -1) {
        error("socket");
    }
}

void socket::connect(const sockaddr_in &address) {
    if (int result = ::connect(this->fd_, reinterpret_cast<const sockaddr *>(&address), sizeof(address)); result != 0) {
        if (result == -1) {
            error_or_zero_success("connect", result);
        } else {
            unexpected("connect", result);
        }
    }
}

void socket::bind(const sockaddr_in &address) {
    if (int result = ::bind(this->fd_, reinterpret_cast<const sockaddr *>(&address), sizeof(address)); result != 0) {
        if (result == -1) {
            error_or_zero_success("bind", result);
        } else {
            unexpected("bind", result);
        }
    }
}

template <const char Function[]>
bool socket::handle_send(std::span<const std::byte> &buffer, size_t result) {
    if (result == buffer.size()) {
        return true;
    } else if (result == static_cast<size_t>(-1)) {
        if (errno == EWOULDBLOCK) {
            pollfd pollfd{};
            pollfd.fd = this->fd_;
            pollfd.events = POLLOUT;
            while (true) {
                if (int poll_result = poll(&pollfd, 1, -1); poll_result == 1) {
                    return false; // This means we can send again, not that the send succeeded.
                } else if (poll_result == -1 && errno != EINTR) {
                    error("poll");
                } else {
                    unexpected("poll", poll_result);
                }
            }
        } else {
            error(Function);
        }
    } else {
        unexpected(Function, result, buffer.size());
    }
}

void socket::send(std::span<const std::byte> buffer) {
    static constexpr char FUNCTION_NAME[] = "send";
    while (!handle_send<FUNCTION_NAME>(buffer, ::send(this->fd_, buffer.data(), buffer.size(), 0))) {}
}

void socket::send_to(std::span<const std::byte> buffer, const sockaddr_in &address) {
    static constexpr char FUNCTION_NAME[] = "sendto";
    while (!handle_send<FUNCTION_NAME>(buffer, sendto(this->fd_, buffer.data(), buffer.size(), 0, reinterpret_cast<const sockaddr *>(&address), sizeof(address)))) {}
}

void socket::set_broadcast() {
    static constexpr int OPTION = 1;
    if (int result = setsockopt(this->fd_, SOL_SOCKET, SO_BROADCAST, &OPTION, sizeof(OPTION)); result != 0) {
        if (result == -1) {
            error("setsockopt");
        } else {
            unexpected("setsockopt", result);
        }
    }
}

[[nodiscard]] std::optional<std::span<std::byte>> socket::receive(std::span<std::byte> buffer) {
    static constexpr char FUNCTION_NAME[] = "recv";
    size_t bytes_received = recv(this->fd_, buffer.data(), buffer.size(), 0);
    return handle_receive<FUNCTION_NAME>(buffer, bytes_received);
}

[[nodiscard]] std::optional<std::tuple<std::span<std::byte>, sockaddr_in>> socket::receive_from(std::span<std::byte> buffer) {
    static constexpr char FUNCTION_NAME[] = "recvfrom";
    sockaddr_in address;
    socklen_t address_length = sizeof(address);
    size_t bytes_received = recvfrom(this->fd_, buffer.data(), buffer.size(), 0, reinterpret_cast<sockaddr *>(&address), &address_length);
    if (auto opt = handle_receive<FUNCTION_NAME>(buffer, bytes_received); opt.has_value()) {
        return std::make_tuple(*opt, address);
    } else {
        return std::nullopt;
    }
}

[[nodiscard]] sockaddr_in socket::local_address() const {
    sockaddr_in address;
    socklen_t address_length = sizeof(address);
    error_or_zero_success("getsockname", getsockname(this->fd_, reinterpret_cast<sockaddr *>(&address), &address_length));

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("getsockname changed address length: {} (expected {})", address_length, sizeof(address)));
    }

    return address;
}

[[nodiscard]] sockaddr_in socket::remote_address() const {
    sockaddr_in address;
    socklen_t address_length = sizeof(address);
    error_or_zero_success("getpeername", getpeername(this->fd_, reinterpret_cast<sockaddr *>(&address), &address_length));

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("getpeername changed address length: {} (expected {})", address_length, sizeof(address)));
    }

    return address;
}

#pragma endregion

}

#include <android/log.h>

static void logcat_print(android_LogPriority priority, std::string_view string) {
    static constexpr const char *TAG = "sync";
    __android_log_print(priority, TAG, "%s", string.data());
}

static void logcat_print(android_LogPriority priority, std::string_view tag, std::string_view string) {
    __android_log_print(priority, tag.data(), "%s", string.data());
}

namespace lib {

namespace logging {

void print_error(std::string_view string) {
    logcat_print(ANDROID_LOG_ERROR, string);
}

void print_warn(std::string_view string) {
    logcat_print(ANDROID_LOG_WARN, string);
}

void print_info(std::string_view string) {
    logcat_print(ANDROID_LOG_INFO, string);
}

void print_debug(std::string_view string) {
    logcat_print(ANDROID_LOG_DEBUG, string);
}

void print_verbose(std::string_view string) {
    logcat_print(ANDROID_LOG_VERBOSE, string);
}

void print_error(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_ERROR, tag, string);
}

void print_warn(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_WARN, tag, string);
}

void print_info(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_INFO, tag, string);
}

void print_debug(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_DEBUG, tag, string);
}

void print_verbose(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_VERBOSE, tag, string);
}

}

}

static File_Type get_file_type(const dirent *entry) {
    if (entry->d_type == DT_DIR) {
        return File_Type::Directory;
    }

    if (entry->d_type == DT_REG) {
        return File_Type::File;
    }

    return File_Type::Other;
}

Directory_Listing_Result get_directory_listing(std::string_view path) {
    auto now = std::chrono::high_resolution_clock::now();

    int dir_fd = open(path.data(), O_RDONLY | O_DIRECTORY);

    if (dir_fd == -1) {
        return ndk::error_string("open");
    } else if (dir_fd < 0) {
        ndk::unexpected("open", dir_fd);
    }

    DIR *dir = fdopendir(dir_fd);

    if (dir == nullptr) {
        ndk::error("opendir");
    }

    std::vector<Serialisable_Directory_Entry> entries;
    while (true) {
        errno = 0;
        dirent *dirent = readdir(dir);

        if (dirent == nullptr) {
            if (errno != 0) {
                ndk::error("readdir");
            }

            if (int result = closedir(dir); result == 0) {
                break;
            } else if (result == -1) {
                ndk::error("closedir");
            } else {
                ndk::unexpected("closedir", result);
            }
        }

        File_Type file_type = get_file_type(dirent);

        if (file_type == File_Type::Other) {
            continue;
        }

        struct stat file_data;
        if (int result = fstatat(dir_fd, dirent->d_name, &file_data, 0); result == 0) {
            if (file_data.st_atim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_atim::tv_sec"); }
            if (file_data.st_mtim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_mtim::tv_sec"); }
            if (file_data.st_ctim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_ctim::tv_sec"); }
        } else if (result == -1) {
            ndk::error("stat");
        } else {
            ndk::unexpected("stat", result);
        }

        Serialisable_Directory_Entry entry;
        entry.creation_time = static_cast<uint64_t>(file_data.st_ctim.tv_sec);
        entry.last_access_time = static_cast<uint64_t>(file_data.st_atim.tv_sec);
        entry.last_write_time = static_cast<uint64_t>(file_data.st_mtim.tv_sec);
        entry.file_type = file_type;
        entry.name = std::string(dirent->d_name);

        entries.emplace_back(std::move(entry));
    }

    auto later = std::chrono::high_resolution_clock::now();
    print_debug("Enumerating {} took {} ms", path, std::chrono::duration_cast<std::chrono::milliseconds>(later - now).count());

    return Serialisable_Directory_Listing{ std::string{ path }, std::move(entries) };
}