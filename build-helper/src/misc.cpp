#include "misc.hpp"

std::string_view get_file_type_string(File_Type file_type) {
    using enum File_Type;
    switch (file_type) {
    case File: return "File";
    case Directory: return "Directory";
    case Other: return "Other";
    default:
        throw std::runtime_error("Invalid file type");
    }
}

bool is_directory_navigation_node(WIN32_FIND_DATAW &find_data) {
    if (std::wcscmp(find_data.cFileName, L".") == 0) {
        return true;
    } else if (std::wcscmp(find_data.cFileName, L"..") == 0) {
        return true;
    } else {
        return false;
    }
}

bool is_wsl_path(std::string_view path) {
    constexpr std::string_view WSL_BASE = "\\\\wsl.localhost";
    if (path.size() < WSL_BASE.size()) {
        return false;
    }
    return std::strncmp(path.data(), WSL_BASE.data(), WSL_BASE.size()) == 0;
}

File_Type get_wsl_file_type(DWORD attributes) {
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        throw std::runtime_error("Can't get file type for invalid attributes");
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        return File_Type::Directory;
    }

    if (attributes & FILE_ATTRIBUTE_NORMAL) {
        return File_Type::File;
    }

    return File_Type::Other;
}

File_Type get_wsl_file_type(WIN32_FIND_DATAW &find_data) {
    if (is_directory_navigation_node(find_data)) {
        return File_Type::Other;
    } else {
        return get_wsl_file_type(find_data.dwFileAttributes);
    }
}

File_Type get_windows_file_type(DWORD attributes) {
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        throw std::runtime_error("Can't get file type for invalid attributes");
    }

    if (attributes & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT)) {
        return File_Type::Other;
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        return File_Type::Directory;
    }

    if (attributes & FILE_ATTRIBUTE_ARCHIVE) {
        return File_Type::File;
    }

    return File_Type::Other;
}

File_Type get_windows_file_type(WIN32_FIND_DATAW &find_data) {
    if (is_directory_navigation_node(find_data)) {
        return File_Type::Other;
    } else {
        return get_windows_file_type(find_data.dwFileAttributes);
    }
}

std::string_view to_string_view(std::span<char> span) {
    return std::string_view{ span.data(), span.size() };
}

std::span<char> trim_whitespace(std::span<char> span) {
    auto not_a_space = [](char character) { return character != ' '; };
    auto start_it = std::ranges::find_if(span, not_a_space);
    if (start_it == span.end()) {
        return {};
    }
    auto end_it = std::ranges::find_if(span.rbegin(), span.rend(), not_a_space).base();
    return { start_it, end_it };
}

bool is_subpath(std::string_view path, std::string_view subpath) {
    if (subpath.size() < path.size()) {
        return false;
    }

    return std::strncmp(path.data(), subpath.data(), path.size()) == 0;
}

std::string_view get_directory_path(std::string_view file_path) {
    auto it = std::ranges::find(std::views::reverse(file_path), '\\').base();
    return file_path.substr(0, it - file_path.begin() - 1);
}