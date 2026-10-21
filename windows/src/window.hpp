#pragma once

#include "queue.hpp"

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

    using Event = std::variant<Dimensions_Update, Character_Input>;

    Window(uint32_t width = 1280, uint32_t height = 720, std::string class_name = "Window Class", std::string window_name = "Main Window");

    void initialise(w32::handle shutdown_event);
    void finish_shutting_down();

    w32::handle shutdown_event;

    Queue<Event, 256> events;
    std::wstring class_name;
    std::wstring window_name;
    w32::thread thread;

    HWND handle = NULL;

    std::mutex initialised_mutex;
    std::condition_variable initialised_condition_variable;
    bool initialised = false;

    static LRESULT window_procedure(HWND, UINT, WPARAM, LPARAM);
    static DWORD thread_entry(LPVOID thread_parameter);
    LRESULT handle_message(UINT, WPARAM, LPARAM);

    std::mutex shutting_down_mutex;
    std::condition_variable shutting_down_condition_variable;
    bool can_finish_shutting_down = false;
    void shutdown();
private:
    uint32_t width;
    uint32_t height;
    void initialise_window();
};