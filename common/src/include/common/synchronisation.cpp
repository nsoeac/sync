#include "synchronisation.hpp"

namespace lib {

namespace synchronisation {

#if defined(_MSC_VER)
timer::timer() : timer_{ timer_base{ true } } {}
#else
timer::timer() : timer_{ timer_base{ CLOCK_MONOTONIC, TFD_NONBLOCK } } {}
#endif

void timer::disarm() {
    timer_.disarm();
    armed_ = false;
}

void timer::signal() {
#if defined(_MSC_VER)
    timer_.signal();
#else
    arm(1ns);
#endif
}

[[nodiscard]] bool timer::signaled() const {
    return timer_.signaled();
}

[[nodiscard]] bool timer::armed() {
#if defined(_MSC_VER)
    if (signaled()) {
        disarm();
    }
    return armed_;
#else
#error TODO: Call timerfd_gettime.
#endif
}

lib::handle_type timer::base() const {
    return timer_.base();
}

#if defined(_MSC_VER)
repeater::repeater() : timer_{ timer_base{ false } } {}
#else
repeater::repeater() : timer_{ timer_base{ CLOCK_MONOTONIC, TFD_NONBLOCK } } {}
#endif

void repeater::disarm() {
    timer_.disarm();
}

void repeater::reset() {
#if !defined(_MSC_VER)
    static constexpr itimerspec TIMER_SPEC = {};
#error TODO: Read rather than setting time.
    int result = timerfd_settime(this->fd_, 0, &TIMER_SPEC, nullptr);
    error_or_zero_success("timerfd_settime", result);
    reset();
#endif
}

lib::handle_type repeater::base() const {
    return timer_.base();
}
}
}