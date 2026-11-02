#pragma once

struct Connection_Settings_Changed {
    bool can_connect_automatically;

    Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}
};

using Connection_Event = std::variant<Connection_Settings_Changed>;