#pragma once

#include "config.hpp"

class Tracker {
public:
    std::string base_input_path;
    std::string base_output_path;
    std::vector<std::string_view> nodes;
    std::vector<File> input_files;
    std::vector<File> output_files;
    Tracker() = default;
    Tracker(std::string_view base_input_path, std::string_view base_output_path, std::vector<std::string_view> nodes);
    void check();
private:
    bool is_subpath_of_any_node(File &file);
    void checked_copy(File &file);
    void checked_delete(File &file);
};