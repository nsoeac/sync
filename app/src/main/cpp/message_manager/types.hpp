#pragma once

#include <string>

struct Connection_Settings {
    std::string_view address;
    std::string_view port;
    bool server = false;
};