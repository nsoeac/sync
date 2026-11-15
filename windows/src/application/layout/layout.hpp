#pragma once

#include "base.hpp"

namespace layout {

struct References {
    Reference main_row;
    Reference file_list;
};

References create_main_row(Application &application);

}