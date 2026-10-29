#pragma once

#if defined(_MSC_VER)
#include "win32/win32.hpp"
#else
#include "ndk/ndk.hpp"
#endif

namespace lib {

namespace synchronisation {

#if defined(_MSC_VER)
using timer_base = w32::timer;
using event_base = w32::event;
#else
using timer_base = ndk::timer;
using event_base = ndk::event_fd;
#endif

// Non-blocking and manual-reset because Linux doesn't support automatic-reset.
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
        armed_ = true;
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
#error TODO
#endif
};

}

using timer = synchronisation::timer;
using repeater = synchronisation::repeater;
using event = synchronisation::event;

}