#include "synchronisation.hpp"

namespace lib {

namespace synchronisation {

using namespace std::chrono_literals;

#if defined(_MSC_VER)
timer::timer() : timer_{ timer_base{ false } } {}
#else
timer::timer() : timer_{ timer_base{ CLOCK_MONOTONIC, TFD_NONBLOCK } } {}
#endif

void timer::disarm() {
    timer_.disarm();
#if defined(_MSC_VER)
    armed_ = false;
#endif
}

void timer::signal() {
#if defined(_MSC_VER)
    timer_.signal();
#else
    timer_.arm_once(1ns);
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
    itimerspec timer_spec = timer_.get_time();
    return (timer_spec.it_value.tv_sec != 0) || (timer_spec.it_value.tv_nsec != 0);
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
    timer_.reset();
#endif
}

lib::handle_type repeater::base() const {
    return timer_.base();
}

lock::lock(const struct mutex &mutex) : mutex(mutex) {
    mutex.lock();
}

lock::~lock() {
    mutex.release();
}

}

}