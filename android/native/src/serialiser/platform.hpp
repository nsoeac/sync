#pragma once

#include "utility.hpp"
#include "serialiser.hpp"

enum File_Type : uint8_t {
    FILE_TYPE_FILE = 1,
    FILE_TYPE_DIRECTORY = 2,
};

// The times are all Unix timestamps.
struct Directory_Entry_Serialiser {
    Arithmetic_Serialiser<std::underlying_type_t<File_Type>> type;
    Arithmetic_Serialiser<uint64_t> last_access_time;
    Arithmetic_Serialiser<uint64_t> last_write_time;
    Arithmetic_Serialiser<uint64_t> creation_time; // We'll set this to last status change time on Linux. On Windows, this is the correct name.
    String_Serialiser name;
    Directory_Entry_Serialiser(File_Type type, uint64_t last_access_time, uint64_t last_write_time, uint64_t creation_time, std::string_view name);
    void write(Serialisation_State &state);
    bool complete() const;
};

struct Directory_Serialiser {
    std::string_view path;
    DIR *dir = nullptr;
    std::optional<Directory_Entry_Serialiser> entry_opt;
    Directory_Serialiser(std::string_view path);
    ~Directory_Serialiser();
    void write(Serialisation_State &state);
    bool complete() const;
private:
    void next_entry();
    void close();
};