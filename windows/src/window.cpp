#include "window.hpp"

#include "lib/lib.hpp"

#include <windowsx.h>

Window::Dimensions_Update::Dimensions_Update(uint32_t width, uint32_t height) : width(width), height(height) {}

Window::Character_Input::Character_Input(wchar_t leading, wchar_t trailing) : leading(leading), trailing(trailing) {}

Window::Mouse_Movement::Mouse_Movement(Vec2I32 position) : position(position) {}

Window::Window(uint32_t width, uint32_t height, std::string class_name, std::string window_name) :
    width(width),
    height(height),
    class_name(utf::convert(class_name)),
    window_name(utf::convert(window_name)) {
    initialised_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (initialised_event == NULL) {
        w32::error("CreateEventW");
    }
}

DWORD Window::thread_entry(LPVOID thread_parameter) {
    Window *window = reinterpret_cast<Window *>(thread_parameter);
    window->initialise_window();
    return 0;
}

void Window::initialise(w32::handle shutdown_event_) {
    shutdown_event = shutdown_event_;

    HANDLE thread_handle = CreateThread(NULL, 0, &Window::thread_entry, this, 0, NULL);
    if (thread_handle == NULL) {
        w32::error("CreateThread");
    }
    thread = std::move(w32::thread{ thread_handle, "Sync Window Thread" });

    w32::wait(initialised_event);
}

void Window::initialise_window() {
    std::println("Initialising window");

    HINSTANCE instance = (HINSTANCE)w32::module_handle();
    WNDCLASSW window_class = {};
    window_class.lpfnWndProc = window_procedure;
    window_class.hInstance = instance;
    window_class.lpszClassName = class_name.data();

    if (RegisterClassW(&window_class) == 0) {
        w32::error("RegisterClassW");
    }

    handle = CreateWindowExW(0, class_name.data(), window_name.data(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, width, height, NULL, NULL, instance, this);
    if (handle == NULL) {
        w32::error("CreateWindowExW");
    }

    ShowWindow(handle, SW_NORMAL);

    SetEvent(initialised_event.base());

    MSG message = {};
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

LRESULT Window::window_procedure(HWND handle, UINT message, WPARAM w_param, LPARAM l_param) {
    Window *window = nullptr;

    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create_struct = (CREATESTRUCTW *)l_param;
        window = (Window *)create_struct->lpCreateParams;

        window->handle = handle;

        SetLastError(0);
        if (SetWindowLongPtrW(handle, GWLP_USERDATA, (LONG_PTR)window) == 0) {
            DWORD error_code = GetLastError();
            if (error_code != 0) {
                w32::error("SetWindowLongPtrW");
            }
        }
    } else {
        window = (Window *)GetWindowLongPtrW(handle, GWLP_USERDATA);
        if (window == nullptr) {
            DWORD error_code = GetLastError();
            if (error_code != 0) {
                w32::error("GetWindowLongPtrW");
            }
        }
    }

    if (window) {
        return window->handle_message(message, w_param, l_param);
    } else {
        return DefWindowProcW(handle, message, w_param, l_param);
    }
}

void Window::shutdown() {
    if (SetEvent(shutdown_event.base()) == 0) {
        w32::error("SetEvent");
    }

    std::unique_lock lock(shutting_down_mutex);

    if (!can_finish_shutting_down) {
        shutting_down_condition_variable.wait(lock, [this]() { return can_finish_shutting_down; });
    }
}

LRESULT Window::handle_message(UINT message, WPARAM w_param, LPARAM l_param) {
    auto mouse_event = [this]<typename T>(LPARAM l_param, std::in_place_type_t<T>) {
        Vec2I32 position;
        position.x = GET_X_LPARAM(l_param),
        position.y = GET_Y_LPARAM(l_param),
        events.push(T{ position });
    };

    switch (message) {
    case WM_MOUSEMOVE:
        mouse_event(l_param, std::in_place_type_t<Mouse_Movement>{});
        break;
    case WM_LBUTTONDOWN:
        mouse_event(l_param, std::in_place_type_t<Left_Button_Down>{});
        break;
    case WM_LBUTTONUP:
        mouse_event(l_param, std::in_place_type_t<Left_Button_Up>{});
        break;
    case WM_CHAR:
        wchar_t pair[2];
        static_assert(sizeof(pair) <= sizeof(w_param));
        std::memcpy(pair, &w_param, sizeof(pair));
        events.push(Character_Input{ pair[0], pair[1] });
        break;
    case WM_SIZE:
        width = LOWORD(l_param);
        height = HIWORD(l_param);
        events.push(Dimensions_Update{ width, height });
        break;
    case WM_CLOSE:
        shutdown();
        DestroyWindow(handle);
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProcW(handle, message, w_param, l_param);
    }

    return 0;
}

void Window::finish_shutting_down() {
    {
        std::unique_lock lock(shutting_down_mutex);
        can_finish_shutting_down = true;
    }

    shutting_down_condition_variable.notify_all();
}