#pragma once

#include "base.hpp"

namespace layout {

struct References {
    Reference main_row;
    Reference file_list;
    Reference path; // Row of buttons.
};

References create_main_row(Application &application);

}