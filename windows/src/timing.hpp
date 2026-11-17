#pragma once

namespace timing {

enum class Log_Point {
    Frame_Start,
    Connection_Events_Handled,
    Decoder_Messages_Processed,
    Window_Events_Handled,
    UI_Updated,
    Layout_Reset,
    Elements_Sized,
    Layout_Complete,
    Video_Rendered,
    Text_Box_Rendered,
    UI_Rendering_Commands_Submitted,
    Rendering_Completed,
    Next_Frame_Start,
};

const LARGE_INTEGER &get_performance_frequency();
inline const LARGE_INTEGER &PERFORMANCE_FREQUENCY = get_performance_frequency();
extern const std::map<Log_Point, std::string> LOG_POINT_STRINGS;

struct Timing_Event {
    LARGE_INTEGER performance_counter{};
    Log_Point log_point{};
    Timing_Event() = default;
    Timing_Event(LARGE_INTEGER performance_counter, Log_Point log_point);
};

template <bool Enabled>
struct Timing {
    void log(Log_Point log_point);
    void flush();
private:
    static constexpr size_t MAX_EVENTS = 128;
    std::array<Timing_Event, MAX_EVENTS> events;
    size_t event_count = 0;
    std::string string = std::string(8'192, '\0');
    std::string::iterator string_tail = string.begin();
};

}

#include "timing.tpp"

template <bool Enabled>
using Timing = timing::Timing<Enabled>;