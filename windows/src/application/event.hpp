#pragma once

struct Connection_Settings_Changed {
    bool can_connect_automatically;
    Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}
};

struct IPv4_Address {
    uint8_t octets[4];
    IPv4_Address(uint8_t first_octet, uint8_t second_octet, uint8_t third_octet, uint8_t fourth_octet) : octets{ first_octet, second_octet, third_octet, fourth_octet } {}
};

struct Connected : IPv4_Address {};

struct Disconnected : IPv4_Address {};

using Connection_Event = std::variant<Connection_Settings_Changed, Connected, Disconnected>;