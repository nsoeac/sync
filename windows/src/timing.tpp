#include <common/win32/win32.hpp>

namespace timing {

template <bool Enabled>
void Timing<Enabled>::log(Log_Point log_point) {
    if constexpr (Enabled) {
        if (event_count == MAX_EVENTS) {
            throw std::runtime_error("Out of space for timing events");
        }

        LARGE_INTEGER performance_counter;

        if (QueryPerformanceCounter(&performance_counter) == 0) {
            w32::error("QueryPerformanceCounter");
        }

        events[event_count++] = Timing_Event(performance_counter, log_point);
    }
}

template <bool Enabled>
void Timing<Enabled>::flush() {
    if constexpr (!Enabled) {
        static constexpr size_t MULTIPLIER = 1'000'000'000; // For nanoseconds.

        if (event_count > 1) {
            const Timing_Event &first = events[0];

            string_tail = std::format_to(string_tail, "Event 0: {}\n", LOG_POINT_STRINGS.at(first.log_point));

            LARGE_INTEGER last = first.performance_counter;

            for (size_t i = 1; i < event_count; ++i) {
                const Timing_Event &event = events[i];
                const LARGE_INTEGER difference{ .QuadPart = event.performance_counter.QuadPart - last.QuadPart };
                last = event.performance_counter;

                const size_t microseconds = (difference.QuadPart * MULTIPLIER) / PERFORMANCE_FREQUENCY.QuadPart;

                string_tail = std::format_to(string_tail, "Event {}: {} took {} ns\n", i, LOG_POINT_STRINGS.at(event.log_point), microseconds);
            }

            std::print("{}", string);

            std::ranges::fill(string, '\0');
            string_tail = string.begin();
            event_count = 0;
        }
    }
}

}