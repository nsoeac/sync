#include "tracker.hpp"

void Build_Helper::checked_copy(std::string_view input_path, std::string_view output_path) {
    std::string_view output_directory = get_directory_path(output_path);
    if (!check_directory_exists(output_directory)) {
        std::println("Creating directory {}", output_directory);
        create_directory(output_directory);
    }

    std::println("Copy: {}", input_path);
    std::println(" -> : {}", output_path);

    copy_file(input_path, output_path);
}

void Build_Helper::checked_delete(std::string_view path) {
    std::println("Delete: {}", path);

    if (DeleteFileW(utf::convert(path).data()) == 0) {
        w32::error("DeleteFileW");
    }
}