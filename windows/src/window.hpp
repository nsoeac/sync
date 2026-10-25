#pragma once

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

    using Event = std::variant<Dimensions_Update, Character_Input, Mouse_Movement, Left_Button_Down, Left_Button_Up>;

    Window(uint32_t width = 1280, uint32_t height = 720, std::string class_name = "Window Class", std::string window_name = "Main Window");
    void initialise(w32::handle shutdown_event);
    void finish_shutting_down();

    w32::handle shutdown_event;
    w32::handle initialised_event;
    HWND handle = NULL;

    std::wstring class_name;
    std::wstring window_name;
    w32::thread thread;

    Queue<Event, 1'024> events;

    std::mutex shutting_down_mutex;
    std::condition_variable shutting_down_condition_variable;
    bool can_finish_shutting_down = false;

    static LRESULT window_procedure(HWND, UINT, WPARAM, LPARAM);
    static DWORD thread_entry(LPVOID thread_parameter);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    void shutdown();
private:
    uint32_t width;
    uint32_t height;
    void initialise_window();
};