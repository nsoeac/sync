#include "event.hpp"

Connection_Ready::Connection_Ready(lib::socket &&socket) : socket{ std::move(socket) } {}