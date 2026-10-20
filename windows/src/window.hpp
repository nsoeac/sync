#pragma once

#include "queue.hpp"

struct Dimensions_Update {
    uint32_t width;
    uint32_t height;
    Dimensions_Update(uint32_t width, uint32_t height);
};

struct Window {

    Window(unsigned width = 1280, unsigned height = 720, std::string class_name = "Window Class", std::string window_name = "Main Window");

    void initialise(w32::handle shutdown_event);
    void finish_shutting_down();

    w32::handle shutdown_event;

    Event_Queue<Dimensions_Update, 64> events;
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