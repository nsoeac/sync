#include "window.hpp"

#include "lib/lib.hpp"
#include "application/application.hpp"

#include <common/encoding/encoding.hpp>

#include <windowsx.h>

Window::Dimensions_Update::Dimensions_Update(uint32_t width, uint32_t height) : width(width), height(height) {}

Window::Character_Input::Character_Input(wchar_t leading, wchar_t trailing) : leading(leading), trailing(trailing) {}

Window::Mouse_Movement::Mouse_Movement(Vec2I32 position) : position{ position } {}

Window::Scroll::Scroll(Vec2I32 position, int32_t offset) : position{ position }, offset{ offset } {}

Window::Window(Wrapper *wrapper, uint32_t width, uint32_t height, std::string class_name, std::string window_name) :
    width(width),
    height(height),
    class_name(utf::convert(class_name)),
    window_name(utf::convert(window_name)),
    stop_event(wrapper->stop_event) {
    Thread_Initialisation_Lock<Window> thread_initialisation_lock{ this };
    thread = lib::thread{ Window::thread_entry, &thread_initialisation_lock, "Sync Window" };
    thread_initialisation_lock.wait();
}

DWORD Window::thread_entry(LPVOID thread_parameter) {
    Thread_Initialisation_Lock<Window> &thread_initialisation_lock = *reinterpret_cast<Thread_Initialisation_Lock<Window> *>(thread_parameter);
    thread_initialisation_lock.object->initialise_window();
    thread_initialisation_lock.signal();
    thread_initialisation_lock.object->loop();
    return 0;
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
}

void Window::loop() {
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

static Vec2I32 position_from_l_param(LPARAM l_param) {
    Vec2I32 position;
    position.x = GET_X_LPARAM(l_param);
    position.y = GET_Y_LPARAM(l_param);
    return position;
}

LRESULT Window::handle_message(UINT message, WPARAM w_param, LPARAM l_param) {
    switch (message) {
    case WM_MOUSEMOVE:
        events.push(Mouse_Movement{ position_from_l_param(l_param) });
        break;
    case WM_LBUTTONDOWN:
        events.push(Left_Button_Down{ position_from_l_param(l_param) });
        break;
    case WM_LBUTTONUP:
        events.push(Left_Button_Up{ position_from_l_param(l_param) });
        break;
    case WM_CHAR:
        wchar_t pair[2];
        static_assert(sizeof(pair) <= sizeof(w_param));
        std::memcpy(pair, &w_param, sizeof(pair));
        events.push(Character_Input{ pair[0], pair[1] });
        break;
    case WM_MOUSEWHEEL:
        // We reverse the delta because negative values from GET_WHEEL_DELTA_WPARAM indicate scrolling down.
        // This makes the offset usable with screen coordinates.
        POINT point;
        point.x = GET_X_LPARAM(l_param);
        point.y = GET_Y_LPARAM(l_param);
        if (ScreenToClient(handle, &point) == 0) {
            w32::error("ScreenToClient");
        }

        events.push(Scroll{ { point.x, point.y }, -GET_WHEEL_DELTA_WPARAM(w_param) });
        break;
    case WM_SIZE:
        width = LOWORD(l_param);
        height = HIWORD(l_param);
        events.push(Dimensions_Update{ width, height });
        break;
    case WM_CLOSE:
        stop_event.signal();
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