#include "timing.hpp"

namespace timing {

static INIT_ONCE system_info_init_once = INIT_ONCE_STATIC_INIT;

static BOOL init_system_info(PINIT_ONCE init_once, PVOID parameter, PVOID *context) {
    std::ignore = init_once;
    std::ignore = context;

    LARGE_INTEGER &performance_frequency = *reinterpret_cast<LARGE_INTEGER *>(parameter);
    QueryPerformanceCounter(&performance_frequency);
    return TRUE;
}

const LARGE_INTEGER &get_performance_frequency() {
    static LARGE_INTEGER performance_frequency;
    PVOID context;
    BOOL status = InitOnceExecuteOnce(&system_info_init_once, init_system_info, &performance_frequency, &context);
    if (status) {
        return performance_frequency;
    } else {
        throw std::runtime_error("Failed to initialise performance frequency"); // Should be impossible.
    }
}

Timing_Event::Timing_Event(LARGE_INTEGER performance_counter, std::string_view log_point) : performance_counter{ performance_counter }, log_point{ log_point } {}

}