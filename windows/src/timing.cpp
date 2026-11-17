#include "timing.hpp"

static INIT_ONCE system_info_init_once = INIT_ONCE_STATIC_INIT;

static BOOL init_system_info(PINIT_ONCE init_once, PVOID parameter, PVOID *context) {
    std::ignore = init_once;
    std::ignore = context;

    LARGE_INTEGER &performance_frequency = *reinterpret_cast<LARGE_INTEGER *>(parameter);
    QueryPerformanceCounter(&performance_frequency);
    return TRUE;
}

static const LARGE_INTEGER &get_performance_frequency() {
    static LARGE_INTEGER performance_frequency;
    PVOID context;
    BOOL status = InitOnceExecuteOnce(&system_info_init_once, init_system_info, &performance_frequency, &context);
    if (status) {
        return performance_frequency;
    } else {
        throw std::runtime_error("Failed to initialise performance frequency"); // Should be impossible.
    }
}

static const LARGE_INTEGER &performance_frequency = get_performance_frequency();