#include "tracker.hpp"

using namespace std::chrono_literals;

int main(int argc, char *argv[]) {
    if (argc != 2) {
        throw std::runtime_error("Expected usage: build-helper <config path>");
    }

    std::string_view config_path = argv[1];
    Config config = parse_config(config_path);

    std::string wsl_android_native_path = std::format("{}\\{}", config[LINUX_PROJECT_PATH_KEY], config[ANDROID_NATIVE_SUBPATH_KEY]);
    std::string windows_android_native_path = std::format("{}\\{}", config[WINDOWS_PROJECT_PATH_KEY], config[ANDROID_NATIVE_SUBPATH_KEY]);
    Tracker code_map{ wsl_android_native_path, windows_android_native_path, { "src", "CMakeLists.txt", "generate_build_system.sh", ".gitignore" } };

    std::string wsl_shared_lib_path = std::format("{}\\{}", config[LINUX_PROJECT_PATH_KEY], config[LINUX_SHARED_LIB_SUBPATH_KEY]);
    std::string windows_shared_lib_path = std::format("{}\\{}", config[WINDOWS_PROJECT_PATH_KEY], config[WINDOWS_SHARED_LIB_SUBPATH_KEY]);
    Tracker lib_map{ get_directory_path(wsl_shared_lib_path), get_directory_path(windows_shared_lib_path), { "libsync.so" } };

    std::string message_manager_origin_path = std::format("{}\\{}", config[WINDOWS_PROJECT_PATH_KEY], config[MESSAGE_MANAGER_ORIGIN_KEY]);

    std::string windows_message_manager_destination = std::format("{}\\{}", config[WINDOWS_PROJECT_PATH_KEY], config[MESSAGE_MANAGER_WINDOWS_SUBPATH_KEY]);
    Tracker windows_mm_map{ message_manager_origin_path, windows_message_manager_destination, { "message_manager.cpp", "message_manager.hpp", "utility.cpp", "utility.hpp" } };

    std::string android_message_manager_destination = std::format("{}\\{}", config[LINUX_PROJECT_PATH_KEY], config[MESSAGE_MANAGER_ANDROID_SUBPATH_KEY]);
    Tracker android_mm_map{ message_manager_origin_path, android_message_manager_destination, { "message_manager.cpp", "message_manager.hpp", "utility.cpp", "utility.hpp" } };

    std::string serialiser_linux_path = std::format("{}\\{}", config[LINUX_PROJECT_PATH_KEY], config[SERIALISER_LINUX_SUBPATH_KEY]);
    std::string serialiser_windows_path = std::format("{}\\{}", config[WINDOWS_PROJECT_PATH_KEY], config[SERIALISER_WINDOWS_SUBPATH_KEY]);
    Tracker serialiser_map{ serialiser_linux_path, serialiser_windows_path, { "serialiser.cpp", "serialiser.hpp" } };

    Periodic_Timer timer = Periodic_Timer::create(1s);

    while (true) {
        timer.wait();
        code_map.check();
        lib_map.check();
        windows_mm_map.check();
        android_mm_map.check();
        serialiser_map.check();
    }
}