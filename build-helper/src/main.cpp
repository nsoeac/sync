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

    Periodic_Timer timer = Periodic_Timer::create(1s);

    while (true) {
        timer.wait();
        code_map.check();
        lib_map.check();
    }
}