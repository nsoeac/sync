#include "tracker.hpp"

Tracker::Tracker(std::string_view base_input_path, std::string_view base_output_path, std::vector<std::string_view> nodes) :
    base_input_path(base_input_path),
    base_output_path(base_output_path),
    nodes(nodes) {}

void Tracker::check() {
    input_files.clear();
    output_files.clear();

    walk_directory(base_input_path, [this](File &&file) { input_files.push_back(std::move(file)); });
    walk_directory(base_output_path, [this](File &&file) { output_files.push_back(std::move(file)); });

    for (File &input : input_files) {
        if (is_subpath_of_any_node(input)) {
            auto find_it = std::ranges::find_if(output_files, [&input](File &output) { return output.relative_path == input.relative_path; });

            if (find_it != output_files.end()) {
                File &output = *find_it;

                if (input.last_write_time > output.last_write_time) {
                    checked_copy(input);
                }

                output_files.erase(find_it);
            } else {
                checked_copy(input);
            }
        }
    }

    for (File &output : output_files) {
        checked_delete(output);
    }
}

bool Tracker::is_subpath_of_any_node(File &file) {
    return std::ranges::any_of(nodes, [&file](std::string_view base) {
        if (base.size() <= file.relative_path.size()) {
            return std::strncmp(base.data(), file.relative_path.data(), base.size()) == 0;
        } else {
            return false;
        }
    });
}

void Tracker::checked_copy(File &file) {
    std::string input_path = std::format("{}\\{}", base_input_path, file.relative_path);
    std::string output_path = std::format("{}\\{}", base_output_path, file.relative_path);

    if (!is_subpath(base_input_path, input_path)) {
        throw std::runtime_error("Proposed input path is not a subpath of the base input path");
    }

    if (!is_subpath(base_output_path, output_path)) {
        throw std::runtime_error("Proposed output path is not a subpath of the base output path");
    }

    std::string_view output_directory = get_directory_path(output_path);
    if (!check_directory_exists(output_directory)) {
        std::println("Creating directory {}", output_directory);
        create_directory(output_directory);
    }

    std::println("Copy: {}", input_path);
    std::println(" -> : {}", output_path);

    copy_file(input_path, output_path);
}

void Tracker::checked_delete(File &file) {
    std::string path = std::format("{}\\{}", base_output_path, file.relative_path);

    if (!is_subpath(base_output_path, path)) {
        throw std::runtime_error("Proposed output path is not a subpath of the base output path");
    }

    std::println("Delete: {}", path);

    if (DeleteFileW(utf8_to_utf16(path).data()) == 0) {
        throw_win32("DeleteFileW");
    }
}