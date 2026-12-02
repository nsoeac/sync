#pragma once

#include <common/macro.hpp>

struct Application_Header {
    enum class Service : uint8_t {
        Null,
        Video,
        Home_Directory,
        Change_Working_Directory,
    };

    enum class Flags : uint8_t {
        Null,
        Request = 0x1,
        Response = 0x2,
        Error = 0x4, // Contains an error message.
    };

    Service service = Service::Null;
    Flags flags = Flags::Null;

    Application_Header() = default;
    Application_Header(Service service, Flags flags) :
        service{ service },
        flags{ flags } {}
};

BITWISE_OPERATORS_FOR_ENUM(Application_Header::Flags);