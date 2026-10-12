#include "tracker.hpp"

using namespace std::chrono_literals;

int main(int argc, char *argv[]) {
    if (argc != 2) {
        throw std::runtime_error("Expected usage: build-helper <config path>");
    }

    std::string_view config_path = argv[1];
    Config config = parse_config(config_path);

    Build_Helper tracker;
    for (auto &path : config.to_wsl) {
        std::string windows_path = std::format("{}\\{}", config.windows_root, path);
        std::string wsl_path = std::format("{}\\{}", config.wsl_root, path);
        tracker.add(std::move(windows_path), std::move(wsl_path));
    }
    for (auto &path : config.to_windows) {
        std::string wsl_path = std::format("{}\\{}", config.wsl_root, path);
        std::string windows_path = std::format("{}\\{}", config.windows_root, path);
        tracker.add(wsl_path, windows_path);
    }
    {
        std::string wsl_path = std::format("{}\\{}", config.wsl_root, config.lib_source);
        std::string windows_path = std::format("{}\\{}", config.windows_root, config.lib_destination);
        tracker.add(wsl_path, windows_path);
    }

    Periodic_Timer timer = Periodic_Timer::create(1s);

    while (true) {
        timer.wait();
        tracker.check();
    }
}