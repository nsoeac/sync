#pragma once

#include <common/platform.hpp>

namespace lib {

namespace synchronisation {

#if defined(_MSC_VER)
using timer_base = w32::timer;
using event_base = w32::event;
using mutex_base = w32::mutex;
#else
using timer_base = ndk::timer_fd;
using event_base = ndk::event_fd;
using mutex_base = ndk::mutex;
#endif

struct timer {
    timer();
    void disarm();
    void signal();
    [[nodiscard]] bool signaled() const;
    [[nodiscard]] bool armed();
    [[nodiscard]] lib::handle_type base() const;

    template <typename T, typename U>
    void arm(std::chrono::duration<T, U> delay) {
        timer_.arm_once(delay);
#if defined(_MSC_VER)
        armed_ = true;
#endif
    }
private:
    timer_base timer_;
#if defined(_MSC_VER)
    bool armed_ = false;
#endif
};

// Repeaters can't be polled because Windows timers can't be reset without being restarted.
struct repeater {
    repeater();
    void disarm();
    void reset();
    lib::handle_type base() const;

    template <typename T, typename U>
    void arm(std::chrono::duration<T, U> period) {
        timer_.arm_periodic(period);
    }
private:
    timer_base timer_;
};

struct event : event_base {
#if defined(_MSC_VER)
    event() : event_base{ true, false } {}
#else
    event() : event_base{ 0, EFD_NONBLOCK } {}
#endif
};

struct mutex : mutex_base {};

struct lock {
    explicit lock(const mutex &mutex);
    ~lock();
    lock(const lock &) = delete;
    lock(lock &&) = delete;
protected:
    const mutex &mutex;
};

}

using timer = synchronisation::timer;
using repeater = synchronisation::repeater;
using event = synchronisation::event;
using mutex = synchronisation::mutex;
using lock = synchronisation::lock;

}