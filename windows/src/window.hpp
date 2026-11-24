#pragma once

#include "declaration.hpp"

#include <common/queue.hpp>
#include <common/thread.hpp>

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

    struct Left_Button_Down : Mouse_Movement {};

    struct Left_Button_Up : Mouse_Movement {};

    struct Scroll {
        Vec2I32 position;
        int32_t offset;
        Scroll(Vec2I32 position, int32_t offset);
    };

    using Event = std::variant<Dimensions_Update, Character_Input, Mouse_Movement, Left_Button_Down, Left_Button_Up, Scroll>;

    Window(Wrapper *wrapper, uint32_t width = 1280, uint32_t height = 720, std::string class_name = "Window Class", std::string window_name = "Main Window");

    lib::event stop_event;
    HWND handle;

    std::wstring class_name;
    std::wstring window_name;
    lib::thread thread;

    Atomic_Queue<Event, 1'024> events;

    std::mutex shutting_down_mutex;
    std::condition_variable shutting_down_condition_variable;
    bool can_finish_shutting_down = false;

    LRESULT handle_message(UINT, WPARAM, LPARAM);
private:
    static LRESULT window_procedure(HWND, UINT, WPARAM, LPARAM);
    static DWORD thread_entry(LPVOID thread_parameter);
    uint32_t width;
    uint32_t height;
    void initialise_window();
    void loop();
};