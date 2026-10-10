#pragma once

#include "utility.hpp"
#include "serialiser.hpp"

#include <common/serialiser.hpp>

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