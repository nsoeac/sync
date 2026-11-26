#include "connection.hpp"

#include <common/log/log.hpp>
#include <common/meta.hpp>
#include <common/networking.hpp>

static_assert(!std::movable<Connection>);
static_assert(!std::movable<Connection_Manager>);

template <typename T, std::ranges::sized_range R>
static bool same_size(const R &range) {
    return (range.size() * sizeof(typename R::value_type)) == sizeof(T);
}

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
    identifier{ connection_ready.connection_identifier },
    events_out{ events },
    message_manager{ connection_ready.connection_identifier },
    socket{ std::move(connection_ready.socket) } {
    using enum Wait_Object;
    wait_pool.add(static_cast<uint32_t>(Socket), socket);
    wait_pool.add(static_cast<uint32_t>(Heartbeat), heartbeat_repeater);
    wait_pool.add(static_cast<uint32_t>(Peer_Timeout), peer_heartbeat_timer);
    wait_pool.add(static_cast<uint32_t>(Missing_Packets), request_missing_packets_repeater);
    wait_pool.add(static_cast<uint32_t>(Message_Manager), message_manager.messages_out.synchronisation_handle());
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
    print_verbose("Sending {}-byte message to other client", buffer.size());
    std::scoped_lock lock{ send_mutex };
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
            break;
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
}

void Connection::send(std::span<const std::byte> buffer) {
    message_manager.messages_in.push(lib::mm::msg::Send{ std::vector<std::byte>{ buffer.begin(), buffer.end() } });
}

bool Connection::timed_out() const {
    return timed_out_;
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

void Connection_Manager::add_stub_to_wait_pool(Stub &stub) {
    lib::wait_handle wait_handle = wait_pool.add(stub.socket_synchronisation_handle());
    auto result = wait_map.try_emplace(wait_handle, stub.remote_address().sin_addr);

    if (result.second) {
        print_info("{} added to wait map", stub);
    } else {
        print_error("Tried to add duplicate address {} to wait map", stub.remote_address().sin_addr);
        throw std::runtime_error("Stub is already in wait map");
    }
}

void Connection_Manager::remove_stub_from_wait_pool(lib::wait_handle wait_handle, Stub &stub) {
    print_info("Removing {} from wait pool", stub);

    wait_pool.remove(wait_handle);
    auto it = wait_map.find(wait_handle);

    if (it == wait_map.end()) {
        print_error("Tried to remove stub {} from wait map but it wasn't there", stub);
        throw std::runtime_error("Invalid state");
    }

    auto &pair = *it;
    in_addr address = std::get<in_addr>(pair.second);

    if (address != stub.remote_address().sin_addr) {
        print_error("Bad mapping in wait map; address {} returned for stub {}", address, stub);
        throw std::runtime_error("Invalid state");
    }

    wait_map.erase(it);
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
    Stub &stub = get_free_stub();

    sockaddr_in peer_address = broadcast.peer_socket_address(source_socket_address);
    stub.connect(peer_address);

    Handshake handshake{ stub.local_port(), peer_address.sin_addr };
    send(lib::wrap(handshake));

    if (stub.try_receive()) {
        print_info("First receive succeeded on {}", stub);
        events_out->push(Connection_Ready{ next_connection_identifier++, stub.mark_connected_and_get_socket() });
    } else {
        print_info("First receive did not succeed on {}; adding it to wait pool", stub);
        add_stub_to_wait_pool(stub);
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

    if (handshake.target_address != local_address.sin_addr) {
        print_verbose("Handshake for {} was not meant for this node ({})", handshake.target_address, local_address);
        return;
    }

    print_info("Received handshake from {} advertising port {}", source_socket_address, handshake.advertised_port);

    const sockaddr_in peer_address = make_sockaddr_in(source_socket_address.sin_addr, handshake.advertised_port);

    Stub &stub = get_free_stub();
    stub.connect(peer_address);
    stub.send_heartbeat();
    if (stub.try_receive()) {
        print_info("First receive succeeded on {}", stub);
        events_out->push(Connection_Ready{ next_connection_identifier++, stub.mark_connected_and_get_socket() });
    } else {
        print_info("First receive did not succeed on {}; adding it to wait pool", stub);
        add_stub_to_wait_pool(stub);
    }
}

void Connection_Manager::handle(const sockaddr_in &address, std::span<const std::byte> buffer) {
    if (address.sin_addr == local_address.sin_addr) {
        print_verbose("Ignoring {}-byte from this node ({})", buffer.size(), local_address.sin_addr);
        return;
    }

    if (same_size<Broadcast>(buffer)) {
        handle_broadcast(address, buffer);
    } else if (same_size<Handshake>(buffer)) {
        handle_handshake(address, buffer);
    } else {
        throw std::runtime_error(std::format("Unexpected handshake received from {} ({} bytes)", address, buffer.size()));
    }
}

void Connection_Manager::prime() {
    while (true) {
        if (auto opt = socket.receive_from()) {
            auto &[address, buffer] = *opt;
            handle(address, buffer);
        } else {
            break;
        }
    }
}

void Connection_Manager::handle_ui_events() {
#if defined(_MSC_VER)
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
                    std::println("Can connect automatically");
                } else {
                    std::println("Can't connect automatically");
                }
            },
            [](auto &) {
                throw std::runtime_error("Unhandled event");
            }
        };

        std::ranges::for_each(batch, [&event_handlers](auto &&event) { std::visit(event_handlers, std::forward<decltype(event)>(event)); });
    }
#else
    throw std::runtime_error("Unexpected UI event on this platform for Connection Manager");
#endif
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
            } else if (std::holds_alternative<in_addr>(variant)) {
                const in_addr &address = std::get<in_addr>(variant);
                auto find_it = std::ranges::find_if(stubs, [&](const Stub &stub) { return stub.associated_with(address); });

                if (find_it == stubs.end()) {
                    throw std::runtime_error("Invalid state");
                }

                Stub &stub = *find_it;
                if (stub.try_receive()) {
                    print_error("Receive succeeded on {}", stub);
                } else {
                    print_error("Receive failed on {}", stub);
                    throw std::runtime_error("Did not expect receive to fail");
                }

                print_info("Connected successfully to {}", stub.remote_address());

                remove_stub_from_wait_pool(wait_handle, stub);
                events_out->push(Connection_Ready{ next_connection_identifier++, stub.mark_connected_and_get_socket() });
            }
        }
    }
STOP:;
    print_debug("Connection Manager finished");
}

void Connection_Manager::print_wait_map() {
    for (auto &wait_map_entry : wait_map) {
        if (std::holds_alternative<Wait_Object>(wait_map_entry.second)) {
            const Wait_Object wait_object = std::get<Wait_Object>(wait_map_entry.second);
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
        } else {
            const in_addr &address = std::get<in_addr>(wait_map_entry.second);
            print_error("Address {} for stub", address);
        }
    }
}

Stub &Connection_Manager::get_free_stub() {
    auto remove_stub_if_stale = [&](Stub &stub) {
        using map_pair = decltype(wait_map)::value_type;

        auto is_stub_wait_handle = [&](map_pair &pair) {
            if (std::holds_alternative<in_addr>(pair.second)) {
                const in_addr &address = std::get<in_addr>(pair.second);
                if (address == stub.remote_address().sin_addr) {
                    return true;
                }
            }

            return false;
        };

        if (stub.stale()) {
            auto it = std::ranges::find_if(wait_map, is_stub_wait_handle);

            if (it == wait_map.end()) {
                print_error("Stub {} could not be found in wait map; map is currently", stub);
                print_wait_map();
                throw std::runtime_error("Unexpected missing stub wait handle in wait map");
            }

            map_pair &pair = *it;
            remove_stub_from_wait_pool(pair.first, stub);
            stub.disconnect();
        }
    };

    print_verbose("Removing stale stubs");
    std::ranges::for_each(stubs, remove_stub_if_stale);

    auto it = std::ranges::find_if(stubs, [](Stub &stub) { return stub.can_connect(); });

    if (it != stubs.end()) {
        Stub &stub = *it;
        print_verbose("Free stub bound to {} found; returning it", stub.local_address());
        return *it;
    }

    Stub &stub = stubs.emplace_back(local_address);
    assert(stub.can_connect());
    return stub;
}

void Connection_Manager::do_broadcast() {
    Stub &stub = get_free_stub();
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