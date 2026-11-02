#pragma once

#include "base.hpp"

struct Directory_Serialiser : Directory_Serialiser_Base {
    std::string path;
    Directory_Serialiser(std::string_view path);
    void write(Serialisation_State &state);
};

struct Deserialised_Directory {
    std::string path;
    std::vector<Directory_Entry> entries;
};

[[nodiscard]] Deserialised_Directory get_deserialised_directory(Directory_Deserialiser &&deserialiser);
[[nodiscard]] std::vector<Directory_Entry> get_directory_entries(Directory_Deserialiser &&deserialiser);
[[nodiscard]] Directory_Entry get_directory_entry(Directory_Entry_Deserialiser &&deserialiser);