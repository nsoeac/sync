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

const std::map<Log_Point, std::string> LOG_POINT_STRINGS = {
    { Log_Point::Frame_Start, "Frame Start" },
    { Log_Point::Connection_Events_Handled, "Connection Events Handled" },
    { Log_Point::Decoder_Messages_Processed, "Decoder Messages Processed" },
    { Log_Point::Window_Events_Handled, "Window Events Handled" },
    { Log_Point::UI_Updated, "UI Updated" },
    { Log_Point::Layout_Reset, "Layout Reset" },
    { Log_Point::Elements_Sized, "Elements Sized" },
    { Log_Point::Layout_Complete, "Layout Complete" },
    { Log_Point::Video_Rendered, "Video Rendered" },
    { Log_Point::Text_Box_Rendered, "Text Box Rendered" },
    { Log_Point::UI_Rendering_Commands_Submitted, "UI Rendering Commands Submitted" },
    { Log_Point::Rendering_Completed, "Rendering Completed" },
    { Log_Point::Next_Frame_Start, "Next Frame Start" },
};

Timing_Event::Timing_Event(LARGE_INTEGER performance_counter, Log_Point log_point) : performance_counter{ performance_counter }, log_point{ log_point } {}

}