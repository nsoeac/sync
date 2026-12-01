#pragma once

#include <common/log.hpp>
#include <common/win32/win32.hpp>

namespace timing {

const LARGE_INTEGER &get_performance_frequency();
inline const LARGE_INTEGER &PERFORMANCE_FREQUENCY = get_performance_frequency();

struct Timing_Event {
    LARGE_INTEGER performance_counter{};
    std::string_view log_point{};
    Timing_Event() = default;
    Timing_Event(LARGE_INTEGER performance_counter, std::string_view log_point);
};

template <bool Enabled>
struct Timing {
    void flush() {
        if constexpr (Enabled) {
            static constexpr size_t MULTIPLIER = 1'000'000'000; // For nanoseconds.

            if (event_count > 1) {
                const Timing_Event &first = events[0];

                string_tail = std::format_to(string_tail, "Event 0: {}\n", first.log_point);

                LARGE_INTEGER last = first.performance_counter;

                for (size_t i = 1; i < event_count; ++i) {
                    const Timing_Event &event = events[i];
                    const LARGE_INTEGER difference{ .QuadPart = event.performance_counter.QuadPart - last.QuadPart };
                    last = event.performance_counter;

                    const size_t microseconds = (difference.QuadPart * MULTIPLIER) / PERFORMANCE_FREQUENCY.QuadPart;

                    if (microseconds > 50) {
                        string_tail = std::format_to(string_tail, "Event {}: {} took {} us\n", i, event.log_point, microseconds);
                    }
                }

                std::print("{}", string);

                std::ranges::fill(string, '\0');
                string_tail = string.begin();
                event_count = 0;
            }
        }
    }

    template <lib::logging::fixed_string string>
    void log() {
        if constexpr (Enabled) {
            if (event_count == MAX_EVENTS) {
                throw std::runtime_error("Out of space for timing events");
            }

            LARGE_INTEGER performance_counter;

            if (QueryPerformanceCounter(&performance_counter) == 0) {
                w32::error("QueryPerformanceCounter");
            }

            events[event_count++] = Timing_Event(performance_counter, string.view());
        }
    }
private:
    static constexpr size_t MAX_EVENTS = 128;
    std::array<Timing_Event, MAX_EVENTS> events;
    size_t event_count = 0;
    std::string string = std::string(8'192, '\0');
    std::string::iterator string_tail = string.begin();
};

}

template <bool Enabled>
using Timing = timing::Timing<Enabled>;