#pragma once

#include "declaration.hpp"

#include <common/queue.hpp>
#include <common/thread.hpp>

enum class Mouse_Button : uint16_t {
    Left,
    Right,
    X1,
    X2,
};

enum class Mouse_Button_State : uint16_t {
    Down,
    Up,
};

struct Window {
    struct Dimensions_Update {
        uint32_t width;
        uint32_t height;
        Dimensions_Update(uint32_t width, uint32_t height);
    };

    struct Character_Input {
        wchar_t leading;
        wchar_t trailing;
        Character_Input(wchar_t leading, wchar_t trailing);
    };

    struct Mouse_Movement {
        Vec2I32 position;
        Mouse_Movement(Vec2I32 position);
    };

    struct Mouse_Button_Event : Mouse_Movement {
        Mouse_Button button;
        Mouse_Button_State state;

        Mouse_Button_Event(Vec2I32 position, Mouse_Button button, Mouse_Button_State state) :
            Mouse_Movement{ position },
            button{ button },
            state{ state } {}
    };

    struct Scroll {
        Vec2I32 position;
        int32_t offset;
        Scroll(Vec2I32 position, int32_t offset);
    };

    using Event = std::variant<Dimensions_Update, Character_Input, Mouse_Movement, Mouse_Button_Event, Scroll>;

    Window(uint32_t width = 1280, uint32_t height = 720, std::string class_name = "Window Class", std::string window_name = "Main Window");

    lib::event stop_event;
    HWND handle;

    std::wstring class_name;
    std::wstring window_name;

    Atomic_Queue<Event, 1'024> events;

    std::mutex shutting_down_mutex;
    std::condition_variable shutting_down_condition_variable;
    bool can_finish_shutting_down = false;
    lib::jthread thread;

    LRESULT handle_message(UINT, WPARAM, LPARAM);
private:
    uint32_t width;
    uint32_t height;
    lib::event initialised_event;
    static LRESULT window_procedure(HWND, UINT, WPARAM, LPARAM);
    static DWORD thread_entry(LPVOID thread_parameter);
    BOOL on_xbutton(WPARAM, LPARAM, Mouse_Button_State state);
    void thread_function();
};