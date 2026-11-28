#include "connection.hpp"

#include <common/log.hpp>
#include <common/meta.hpp>
#include <common/networking.hpp>

static_assert(!std::movable<Connection>);
static_assert(!std::movable<Connection_Manager>);

template <typename T, std::ranges::sized_range R>
static bool same_size(const R &range) {
    return (range.size() * sizeof(typename R::value_type)) == sizeof(T);
}

Connection_Manager::Stub_Socket_Event::Stub_Socket_Event(Stub *stub) : stub{ stub } {}

Connection_Manager::Stub_Heartbeat_Event::Stub_Heartbeat_Event(Stub *stub) : stub{ stub } {}

struct Broadcast {
    uint16_t advertised_port;

    Broadcast(uint16_t advertised_port) : advertised_port{ advertised_port } {}

    sockaddr_in peer_socket_address(const sockaddr_in &source) const {
        sockaddr_in peer = source;
        peer.sin_port = htons(advertised_port);
        return peer;
    }

    template <std::ranges::sized_range R>
    Broadcast(const R &range) {
        assert(same_size<Broadcast>(range));
        std::memcpy(this, range.data(), sizeof(Broadcast));
    }
};

struct Handshake {
    uint16_t advertised_port;
    in_addr target_address;

    Handshake(uint16_t advertised_port, const in_addr &target_address) :
        advertised_port{ advertised_port },
        target_address{ target_address } {
    }

    template <std::ranges::sized_range R>
    Handshake(const R &range) {
        assert(same_size<Handshake>(range));
        std::memcpy(this, range.data(), sizeof(Handshake));
    }
};

static_assert(sizeof(Broadcast) != sizeof(Handshake));

#pragma region Connection
Connection::Connection(Connection_Ready &&connection_ready, Application_Events *events) :
    manager{ connection_ready.manager },
    identifier{ connection_ready.connection_identifier },
    events_out{ events },
    message_manager{ connection_ready.connection_identifier },
    socket{ std::move(connection_ready.socket) } {
    print_info("Connected to {}", socket.remote_address());
    using enum Wait_Object;
    wait_pool.add(static_cast<uint32_t>(Socket), socket);
    wait_pool.add(static_cast<uint32_t>(Heartbeat), heartbeat_repeater);
    wait_pool.add(static_cast<uint32_t>(Peer_Timeout), peer_heartbeat_timer);
    wait_pool.add(static_cast<uint32_t>(Missing_Packets), request_missing_packets_repeater);
    wait_pool.add(static_cast<uint32_t>(Message_Manager), message_manager.messages_out.synchronisation_handle());

    peer_heartbeat_timer.arm(TIMEOUT_DURATION);
    heartbeat_repeater.arm(HEARTBEAT_PERIOD);
    request_missing_packets_repeater.arm(detail::REQUEST_MISSING_PACKETS_PERIOD);

    thread = lib::jthread{ &thread_entry, this, "Sync Conn" };
}

sockaddr_in Connection::local_address() const {
    return socket.local_address();
}

sockaddr_in Connection::remote_address() const {
    return socket.remote_address();
}

lib::threads::return_type Connection::thread_entry(lib::threads::argument_type thread_parameter) {
    Connection *connection = reinterpret_cast<Connection *>(thread_parameter);
    connection->wait_pool.add(static_cast<uint32_t>(Wait_Object::Stop), connection->thread);
    connection->loop();
    return 0;
}

void Connection::handle_completed_message(std::vector<std::byte> &&buffer) {
    events_out->push(Connection_Data{ identifier, std::move(buffer) });
}

void Connection::send_connection_data(std::span<const std::byte> buffer) {
    print_debug("Sending {}-byte message to other client", buffer.size());
    socket.send(buffer);
}

void Connection::handle(std::span<std::byte> buffer) {
    peer_heartbeat_timer.arm(TIMEOUT_DURATION);
    if (!detail::is_heartbeat(buffer)) {
        if (buffer.size() < sizeof(lib::mm::Packet_Header)) {
            throw std::runtime_error(std::format("Can't handle {}-byte message from other client because that's smaller than a packet header ({} bytes)", buffer.size(), sizeof(lib::mm::Packet_Header)));
        }
        message_manager.messages_in.push(lib::mm::msg::Receive{ std::vector<std::byte>{ buffer.begin(), buffer.end() } });
    }
}

void Connection::prime() {
    while (true) {
        if (auto opt = socket.receive()) {
            handle(*opt);
        } else {
            break;
        }
    }
}

void Connection::loop() {
    auto handlers = lib::overloads{
        [this](lib::mm::msg::Send &event) {
            print_debug("Handling {}-byte send request from message manager", event.buffer.size());
            send_connection_data(event.buffer);
        },
        [this](lib::mm::msg::Completed_Message &event) {
            print_debug("Handling {}-byte completed message from message manager", event.buffer.size());
            handle_completed_message(std::move(event.buffer));
        },
    };

    print_debug("Connection loop started; listening on {} to {}", socket.local_address(), socket.remote_address());
    using enum Wait_Object;
    prime();
    while (true) {
        Wait_Object wait_index = static_cast<Wait_Object>(wait_pool.wait());
        switch (wait_index) {
        case Socket:
            print_verbose("Received on Connection object");
            prime();
            break;
        case Heartbeat:
            heartbeat_repeater.reset();
            print_verbose("Heartbeat repeater triggered");
            detail::send_heartbeat(socket);
            break;
        case Peer_Timeout:
            print_debug("Peer timed out");
            timed_out_ = true;
            goto FINISHED;
        case Missing_Packets:
            request_missing_packets_repeater.reset();
            print_verbose("Request missing packets repeater triggered");
            message_manager.messages_in.push(lib::mm::msg::Request_Missing_Packets{});
            break;
        case Stop:
            print_debug("Stop received for Connection");
            goto FINISHED;
        case Message_Manager: {
            auto batch = message_manager.messages_out.pull();
            for (auto &variant : batch) {
                std::visit(handlers, variant);
            }
            break;
        }
        default:
            throw std::runtime_error(std::format("Unhandled wait result {}", std::underlying_type_t<Wait_Object>(wait_index)));
        }
    }
FINISHED:;
    manager.events_in.push(Disconnected_Internal{ identifier, std::move(socket) });
}

void Connection::send(std::span<const std::byte> buffer) {
    message_manager.messages_in.push(lib::mm::msg::Send{ std::vector<std::byte>{ buffer.begin(), buffer.end() } });
}

bool Connection::timed_out() const {
    return timed_out_;
}

[[nodiscard]] lib::mm::Response_Handle &Connection::get_response_stream_handle() {
    return message_manager.create_response_handle();
}

#pragma endregion

#pragma region Connection_Manager
Connection_Manager::Init::Init(uint16_t service_port, sockaddr_in local_address, sockaddr_in remote_address) :
    service_port(service_port),
    local_address(local_address),
    remote_address(remote_address) {}

Connection_Manager::Init Connection_Manager::create_init(uint16_t service_port) {
    Adapter_Info adapter_info = get_adapter_info();
    sockaddr_in broadcast_address = adapter_info.broadcast;
    broadcast_address.sin_port = htons(service_port);
    Init init{ service_port, adapter_info.unicast, broadcast_address };
    return init;
}

void Connection_Manager::handle_stale_stub(Stub &stub) {
    print_debug("Stale: {}", stub);
    stub.to_idle_from_awaiting_peer();
    remove_stub_wait_objects(stub);
}

void Connection_Manager::remove_stub_wait_objects(Stub &stub) {
    auto is_heartbeat_event = lib::overloads{
        [&](const Stub_Heartbeat_Event &event) { return event.stub == &stub; },
        [](const auto &) { return false; }
    };

    auto is_socket_event = lib::overloads{
        [&](const Stub_Socket_Event &event) { return event.stub == &stub; },
        [](const auto &) { return false; }
    };

    auto remove_handle = [&](decltype(wait_map)::iterator &it) {
        if (it == wait_map.end()) {
            print_error("Missing wait handle for {}", stub);
            throw std::runtime_error("Invalid state");
        }

        const lib::wait_handle handle = (*it).first;
        wait_pool.remove(handle);
        wait_map.erase(it);
    };

    auto heartbeat_it = std::ranges::find_if(wait_map, [&](auto &variant) { return std::visit(is_heartbeat_event, variant); }, &decltype(wait_map)::value_type::second);
    remove_handle(heartbeat_it);
    auto socket_it = std::ranges::find_if(wait_map, [&](auto &variant) { return std::visit(is_socket_event, variant); }, &decltype(wait_map)::value_type::second);
    remove_handle(socket_it);
}

void Connection_Manager::connect_stub(Stub &stub, const sockaddr_in &socket_address) {
    print_debug("Connecting {} to {}", stub, socket_address);

    stub.to_awaiting_peer(socket_address);

    auto add_synchronisation_object = [&]<typename T>(const auto &object) {
        const lib::wait_handle wait_handle = wait_pool.add(object);
        if (!wait_map.try_emplace(wait_handle, T{ &stub }).second) {
            print_error("Failed to emplace synchronisation handle for {} in wait map", stub);
            throw std::runtime_error("Invalid state");
        }
    };

    const lib::repeater &heartbeat_repeater = stub.get_heartbeat_repeater();
    add_synchronisation_object.template operator()<Stub_Heartbeat_Event>(heartbeat_repeater);
    const lib::handle_type socket_handle = stub.get_socket_synchronisation_handle();
    add_synchronisation_object.template operator()<Stub_Socket_Event>(socket_handle);
}

void Connection_Manager::handle_stub_connection_established(Stub &stub) {
    events_out->push(Connection_Ready{ *this, next_connection_identifier++, stub.to_connected() });
    remove_stub_wait_objects(stub);
}

void Connection_Manager::handle_broadcast(const sockaddr_in &source_socket_address, const std::span<const std::byte> &payload) {
    if constexpr (!FLIP_ADDRESS_CHECKS) {
        if (source_socket_address.sin_addr >= local_address.sin_addr) {
            print_verbose("Not connecting to {} as their address is higher (ours is {})", source_socket_address.sin_addr, local_address.sin_addr);
            return;
        }
    } else {
        if (source_socket_address.sin_addr < local_address.sin_addr) {
            print_warn("Not connecting to {} as their address is lower (ours is {}) (FLIP_ADDRESS_CHECKS is on)", source_socket_address.sin_addr, local_address.sin_addr);
            return;
        }
    }

    if (std::ranges::any_of(stubs, [&](const Stub &stub) { return stub.associated_with(source_socket_address.sin_addr); })) {
        print_verbose("Already have a stub associated with {}", source_socket_address.sin_addr);
        return;
    }

    Broadcast broadcast{ payload };
    Stub &stub = get_idle_stub();

    sockaddr_in peer_address = broadcast.peer_socket_address(source_socket_address);
    connect_stub(stub, peer_address);

    Handshake handshake{ stub.local_port(), peer_address.sin_addr };
    send(lib::wrap(handshake));

    if (stub.try_receive()) {
        handle_stub_connection_established(stub);
    }
}

void Connection_Manager::handle_handshake(const sockaddr_in &source_socket_address, const std::span<const std::byte> &payload) {
    if constexpr (!FLIP_ADDRESS_CHECKS) {
        if (source_socket_address.sin_addr < local_address.sin_addr) {
            throw std::runtime_error(std::format("Unexpected handshake packet from {} whose address is lower than this node's ({})", source_socket_address.sin_addr, local_address.sin_addr));
        }
    } else {
        if (source_socket_address.sin_addr >= local_address.sin_addr) {
            throw std::runtime_error(std::format("Unexpected handshake packet from {} whose address is higher than this node's ({}) (FLIP_ADDRESS_CHECKS is on)", source_socket_address.sin_addr, local_address.sin_addr));
        }
    }

    if (std::ranges::any_of(stubs, [&](const Stub &stub) { return stub.associated_with(source_socket_address.sin_addr); })) {
        print_verbose("Already associated with {}", source_socket_address.sin_addr);
        return;
    }

    const Handshake handshake{ payload };

    if (handshake.target_address == local_address.sin_addr) {
        print_info("Received handshake from {} advertising port {}", source_socket_address, handshake.advertised_port);
    } else {
        print_verbose("Handshake for {} was not meant for this node ({})", handshake.target_address, local_address);
        return;
    }

    Stub &stub = get_idle_stub();

    const sockaddr_in peer_address = make_sockaddr_in(source_socket_address.sin_addr, handshake.advertised_port);
    connect_stub(stub, peer_address);

    stub.send_heartbeat();

    if (stub.try_receive()) {
        handle_stub_connection_established(stub);
    }
}

void Connection_Manager::handle(const sockaddr_in &address, std::span<const std::byte> payload) {
    if (address.sin_addr == local_address.sin_addr) {
        print_verbose("Ignoring {}-byte from this node ({})", payload.size(), local_address.sin_addr);
        return;
    }

    if (same_size<Broadcast>(payload)) {
        handle_broadcast(address, payload);
    } else if (same_size<Handshake>(payload)) {
        handle_handshake(address, payload);
    } else {
        throw std::runtime_error(std::format("Unexpected payload received from {} ({} bytes)", address, payload.size()));
    }
}

void Connection_Manager::prime() {
    while (true) {
        if (auto opt = socket.receive_from()) {
            auto &[buffer, address] = *opt;
            handle(address, buffer);
        } else {
            break;
        }
    }
}

void Connection_Manager::handle_ui_events() {
    print_debug("Connection event received (desktop only)");
    while (true) {
        auto batch = events_in.pull();

        if (batch.empty()) {
            break;
        }

        auto event_handlers = lib::overloads{
            [this](Connection_Settings_Changed &connection_settings_changed) {
                can_connect_automatically = connection_settings_changed.can_connect_automatically;
                if (can_connect_automatically) {
                    print_info("Can connect automatically");
                } else {
                    print_info("Can't connect automatically");
                }
            },
            [this](Disconnected_Internal &disconnected) {
                sockaddr_in peer_address = disconnected.socket.remote_address();
                if (auto it = std::ranges::find_if(stubs, [&](Stub &stub) { return stub.connected_to(peer_address.sin_addr); }); it != stubs.end()) {
                    Stub &stub = *it;
                    stub.to_idle_from_connected(std::move(disconnected.socket));
                    events_out->push(Disconnected{ disconnected.connection_identifier });
                } else {
                    throw std::runtime_error("Could not find a stub that matches the socket in a Disconnected event");
                }
            }
        };

        std::ranges::for_each(batch, [&event_handlers](auto &&event) { std::visit(event_handlers, std::forward<decltype(event)>(event)); });
    }
}

void Connection_Manager::handle_stub_socket_event(Stub &stub) {
    if (stub.try_receive()) {
        print_info("Receive succeeded on {}", stub);
        handle_stub_connection_established(stub);
    } else {
        print_error("Receive failed on {}", stub);
        throw std::runtime_error("Did not expect receive to fail");
    }
}

void Connection_Manager::handle_stub_heartbeat_event(Stub &stub) {
    if (!stub.stale()) {
        stub.send_heartbeat();
    } else {
        handle_stale_stub(stub);
    }
}

void Connection_Manager::loop() {
    using enum Wait_Object;

    prime();
    while (true) {
        lib::wait_handle wait_handle = wait_pool.wait();
        if (auto it = wait_map.find(wait_handle); it != wait_map.end()) {
            auto &variant = (*it).second;
            if (std::holds_alternative<Wait_Object>(variant)) {
                Wait_Object wait_object = std::get<Wait_Object>(variant);
                switch (wait_object) {
                case Socket:
                    print_verbose("Received on broadcast socket");
                    prime();
                    break;
                case Broadcast:
                    broadcast_repeater.reset();
                    do_broadcast();
                    break;
                case Event:
                    handle_ui_events();
                    break;
                case Stop:
                    print_debug("Stop event triggered");
                    goto STOP;
                default:
                    throw std::runtime_error("Unexpected wait result");
                }
            } else if (std::holds_alternative<Stub_Heartbeat_Event>(variant)) {
                Stub &stub = *std::get<Stub_Heartbeat_Event>(variant).stub;
                handle_stub_heartbeat_event(stub);
            } else if (std::holds_alternative<Stub_Socket_Event>(variant)) {
                Stub &stub = *std::get<Stub_Socket_Event>(variant).stub;
                handle_stub_socket_event(stub);
            }
        }
    }
STOP:;
    print_debug("Connection Manager finished");
}

void Connection_Manager::print_wait_map() {
    for (auto &wait_map_entry : wait_map) {
        auto &variant = wait_map_entry.second;
        if (std::holds_alternative<Wait_Object>(variant)) {
            const Wait_Object wait_object = std::get<Wait_Object>(variant);
            std::string_view string;
            using enum Wait_Object;
            switch (wait_object) {
            case Socket: string = "Socket"; break;
            case Broadcast: string = "Broadcast"; break;
            case Event: string = "Event"; break;
            case Stop: string = "Stop"; break;
            default: string = "INVALID";
            }
            print_error("Wait object {}", string);
        } else if (std::holds_alternative<Stub_Socket_Event>(variant)) {
            const auto &event = std::get<Stub_Socket_Event>(variant);
            print_error("Stub socket event for {}", *event.stub);
        } else if (std::holds_alternative<Stub_Heartbeat_Event>(variant)) {
            const auto &event = std::get<Stub_Heartbeat_Event>(variant);
            print_error("Stub heartbeat event for {}", *event.stub);
        } else {
            throw std::runtime_error("Unrecognised variant");
        }
    }
}

Stub &Connection_Manager::get_idle_stub() {
    auto it = std::ranges::find_if(stubs, [](Stub &stub) { return stub.idle(); });

    if (it != stubs.end()) {
        Stub &stub = *it;
        print_verbose("Found idle stub: {}", stub);
        return stub;
    }

    Stub &stub = stubs.emplace_back(local_address);
    assert(stub.idle());
    return stub;
}

void Connection_Manager::do_broadcast() {
    Stub &stub = get_idle_stub();
    uint16_t advertised_port = stub.local_port();
    Broadcast broadcast{ advertised_port };
    send(lib::wrap(broadcast));
}

Connection_Manager::Connection_Manager(const Init &init, Application_Events *events_out) :
    service_port{ init.service_port },
    local_address{ init.local_address },
    broadcast_address{ init.remote_address },
    events_out{ events_out } {
    if constexpr (FLIP_ADDRESS_CHECKS) {
        print_error("FLIP_ADDRESS_CHECKS is enabled");
    }

    print_info("Initialising connection manager");

    {
        using enum Wait_Object;
        wait_map[wait_pool.add(socket)] = Socket;
        wait_map[wait_pool.add(broadcast_repeater)] = Broadcast;
        wait_map[wait_pool.add(events_in.synchronisation_handle())] = Event;
    }

    socket.set_broadcast();
    broadcast_repeater.arm(BROADCAST_PERIOD);

    {
        sockaddr_in listen_address = make_sockaddr_in({ INADDR_ANY }, service_port);
        print_debug("Binding connection manager to {}", listen_address);
        socket.bind(listen_address);
    }

    print_info("Kicking off connection manager thread");

    thread = lib::jthread{ Connection_Manager::thread_entry_point, this, "Sync Conn Mgr" };

    print_info("Returning from Connection Manager constructor");
}

lib::threads::return_type Connection_Manager::thread_entry_point(lib::threads::argument_type argument) {
    Connection_Manager *connection_manager = reinterpret_cast<Connection_Manager *>(argument);
    connection_manager->wait_map[connection_manager->wait_pool.add(connection_manager->thread.stop_token())] = Wait_Object::Stop;
    connection_manager->loop();
    print_info("Returning from Connection Manager thread");
    return {};
}

void Connection_Manager::send(std::span<const std::byte> buffer) {
    socket.send_to(buffer, broadcast_address);
    print_verbose("Sent {} bytes to {}", buffer.size(), broadcast_address);
}

#pragma endregion