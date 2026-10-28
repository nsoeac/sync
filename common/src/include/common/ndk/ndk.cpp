#include "ndk.hpp"

namespace ndk {

namespace detail {

int create_timerfd(const clockid_t &clock, int flags) {
    int file_descriptor = timerfd_create(clock, flags);
    if (file_descriptor != -1) {
        return file_descriptor;
    } else {
        error("timerfd_create");
    }
}

int create_eventfd(int initial_value, int flags) {
    int file_descriptor = eventfd(initial_value, flags);
    if (file_descriptor != -1) {
        return file_descriptor;
    } else {
        error("eventfd");
    }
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
    if (duplicated_file_descriptor != -1) {
        return duplicated_file_descriptor;
    } else {
        error("dup");
    }
}

}

namespace {

static jclass get_runtime_exception_class(JNIEnv *env) {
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

[[noreturn]] void error(std::string_view function_name) {
    throw std::runtime_error(std::format("Linux error {} occurred while calling {}: {}", errno, function_name, strerror(errno)));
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

timer_fd::timer_fd(const clockid_t &clock, int flags) : fd{ detail::create_timerfd(clock, flags) } {}

void timer_fd::disarm() {
    static constexpr itimerspec TIMER_SPEC = {};
    int result = timerfd_settime(this->fd_, 0, &TIMER_SPEC, nullptr);
    if (result == 0) {
        return;
    } else if (result == -1) {
        error("timerfd_settime");
    } else {
        unexpected("timerfd_settime", result);
    }

    reset();
}

bool timer_fd::armed() const {
    itimerspec timer_spec = {};
    int result = timerfd_gettime(this->fd_, &timer_spec);
    if (result == 0) {
        return (timer_spec.it_interval.tv_sec == 0) && (timer_spec.it_interval.tv_nsec == 0);
    } else if (result == -1) {
        error("timerfd_gettime");
    } else {
        unexpected("timerfd_gettime", result);
    }
}

void timer_fd::reset() {
    std::ignore = detail::read<uint64_t>(this->fd_);
}

event_fd::event_fd(int initial_value, int flags) : fd{ detail::create_eventfd(initial_value, flags) } {}

void event_fd::write(uint64_t value) {
    detail::write(this->fd_, value);
}

uint64_t event_fd::read() {
    uint64_t result = detail::read<uint64_t>(this->fd_);
    return result;
}

epoll::epoll(int flags) : fd{ detail::create_epoll(flags) } {}

void epoll::add(int source_file_descriptor, uint32_t events, epoll_data_t epoll_data) {
    epoll_event event = {};
    event.events = events;
    event.data = epoll_data;
    int result = epoll_ctl(this->fd_, EPOLL_CTL_ADD, source_file_descriptor, &event);
    if (result == 0) {
        return;
    } else if (result == -1) {
        error("epoll_ctl");
    } else {
        unexpected("epoll_ctl", result);
    }
}

epoll_event epoll::wait() {
    epoll_event event = {};
    if (epoll_wait(this->fd_, &event, 1, -1) != -1) {
        return event;
    } else {
        error("epoll_wait");
    }
}

}