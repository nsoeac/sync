#include "connection.hpp"

#include <common/encoding/encoding.hpp>
#include <common/log/log.hpp>
#include <common/wrapper.hpp>

using namespace std::chrono_literals;

struct Broadcast {
    uint16_t port = 0; // In host byte-order.

    Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Broadcast));
    }

    Broadcast(uint16_t port) : port{ port } {}
};

struct Handshake_Broadcast {
    uint16_t port;
    uint8_t octets[4];

    Handshake_Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Handshake_Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Handshake_Broadcast));
    }

    Handshake_Broadcast(const sockaddr_in &socket_local_address) {
        port = ntohs(socket_local_address.sin_port);
        std::memcpy(octets, &socket_local_address.sin_addr, sizeof(octets));
    }

    sockaddr_in address() const {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        static_assert(sizeof(address.sin_addr) == sizeof(octets));
        std::memcpy(&address.sin_addr, octets, sizeof(octets));
        return address;
    }
};

struct Acknowledgement_Packet {
    uint8_t acknowledgement = 1;
};

static_assert(sizeof(Broadcast) != sizeof(Handshake_Broadcast));
static_assert(sizeof(Handshake_Broadcast) != sizeof(Acknowledgement_Packet));

[[nodiscard]] static bool is_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Broadcast);
}

[[nodiscard]] static bool is_handshake_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Handshake_Broadcast);
}

[[nodiscard]] static bool is_acknowledgement_packet(std::span<const std::byte> buffer) {
    return (buffer.size() == sizeof(Acknowledgement_Packet)) && (std::to_integer<uint8_t>(buffer[0]) == 1);
}

[[nodiscard]] static bool is_heartbeat(std::span<const std::byte> buffer) {
    return (buffer.size() == 8) && std::ranges::all_of(buffer, [](uint8_t value) { return value == UINT8_MAX; }, [](std::byte byte) { return std::to_integer<uint8_t>(byte); });
}

static constexpr auto HEARTBEAT_PERIOD = 100ms;
static constexpr auto TIMEOUT_DURATION = 1s;

Connection_Settings_Changed::Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}

Message_Received::Message_Received(std::vector<std::byte> &&buffer) : buffer{ std::move(buffer) } {}

Connected::Connected(sockaddr_in address) : address{ address } {}

#if defined(_MSC_VER)
Connection_Manager::Synchronisation::Synchronisation(Connection_Manager *connection_manager, lib::handle_type stop_event_handle) :
    wait_objects{
        connection_manager->socket.synchronisation_handle(),
        connection_manager->broadcast_repeater.base(),
        connection_manager->connection_cooldown_timer.base(),
        connection_manager->events.synchronisation_handle(),
        connection_manager->connection_events.synchronisation_handle(),
        stop_event_handle,
    } {}

Connection_Manager::Wait_Object Connection_Manager::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(w32::wait_for_multiple_objects(wait_objects));
    return result;
}

Connection::Synchronisation::Synchronisation(Connection *connection, lib::handle_type stop_event_handle) :
    wait_objects{
        connection->socket.synchronisation_handle(),
        connection->interrupt_socket_event.base(),
        connection->heartbeat_repeater.base(),
        connection->peer_heartbeat_timer.base(),
        connection->request_missing_packets_repeater.base(),
        stop_event_handle,
        connection->message_manager.messages_out.synchronisation_handle(),
    } {}

Connection::Wait_Object Connection::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(w32::wait_for_multiple_objects(wait_objects));
    return result;
}
#else
Connection::Synchronisation::Synchronisation(Connection *connection, lib::handle_type stop_event_handle) {
    using enum Wait_Object;
    epoll.add(stop_event_handle, EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Stop_Event) });
    epoll.add(connection->socket.base(), EPOLLIN | EPOLLET, { .u32 = std::underlying_type_t<Wait_Object>(Receive_Event) });
    epoll.add(connection->interrupt_socket_event.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Interrupt_Socket_Event) });
    epoll.add(connection->heartbeat_repeater.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Heartbeat_Repeater) });
    epoll.add(connection->peer_heartbeat_timer.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Peer_Heartbeat_Timer) });
    epoll.add(connection->request_missing_packets_repeater.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Request_Missing_Packets_Repeater) });
}

Connection_Manager::Wait_Object Connection_Manager::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(epoll.wait().data.u32);
    return result;
}

Connection_Manager::Synchronisation::Synchronisation(Connection_Manager *connection_manager, lib::handle_type stop_event_handle) {
    using enum Wait_Object;
    epoll.add(stop_event_handle, EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Stop_Event) });
    epoll.add(connection_manager->socket.base(), EPOLLIN | EPOLLET, { .u32 = std::underlying_type_t<Wait_Object>(Receive_Event) });
    epoll.add(connection_manager->broadcast_repeater.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Broadcast_Timer) });
    epoll.add(connection_manager->connection_cooldown_timer.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Connection_Cooldown) });
    epoll.add(connection_manager->connection_events.synchronisation_handle(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Interconnection_Event) });
}

Connection::Wait_Object Connection::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(epoll.wait().data.u32);
    return result;
}
#endif

Connection_Manager::Init::Init(uint16_t service_port, sockaddr_in local_address, sockaddr_in remote_address) : service_port(service_port), local_address(local_address), remote_address(remote_address) {}

Connection_Manager::Init create_connection_manager_init(uint16_t service_port) {
    Adapter_Info adapter_info = get_adapter_info();
    sockaddr_in broadcast_address = adapter_info.broadcast;
    broadcast_address.sin_port = htons(service_port);
    Connection_Manager::Init init{ service_port, adapter_info.unicast, broadcast_address };
    return init;
}

#pragma region Connection
Connection::Connection(const sockaddr_in &local_address, detail::Interconnection_Events *events, lib::handle_type stop_event_handle) :
    events{ events },
    sync{ this, stop_event_handle } {
    print_debug("Binding connection to local address so we can get a port");
    assert(local_address.sin_port == 0);
    socket.bind(local_address);

    print_debug("Connection constructor finished; bound to {}", socket.local_address());
}

Connection::~Connection() {
    thread.join();
}

void Connection::on_connected() {
    print_debug("Connected to {}", socket.remote_address());

    events->push<Connected>({ *peer_address });

    heartbeat_repeater.arm(HEARTBEAT_PERIOD);
    request_missing_packets_repeater.arm(HEARTBEAT_PERIOD);
    peer_heartbeat_timer.arm(TIMEOUT_DURATION);
}

void Connection::connect(sockaddr_in remote_address) {
    print_debug("Connection is connecting");
    socket.connect(remote_address);
    peer_address = remote_address;
    message_manager.set();
    thread = lib::thread{ Connection::thread_entry, this, "Sync Conn" };
}

void Connection::disconnect() {
    heartbeat_repeater.disarm();
    request_missing_packets_repeater.disarm();
    peer_heartbeat_timer.disarm();
    message_manager.reset();

    events->push<Disconnected>({});
}

// TODO: Start thread.
lib::threads::return_type Connection::thread_entry(lib::threads::argument_type thread_parameter) {
    Connection &connection = *reinterpret_cast<Connection *>(thread_parameter);
    connection.loop();
    return 0;
}

void Connection::send_heartbeat() {
    static constexpr uint64_t HEARTBEAT = static_cast<uint64_t>(-1);
    send(lib::wrap(HEARTBEAT));
}

void Connection::handle_completed_message(std::vector<std::byte> &&buffer) {
    events->push(Message_Received{ std::move(buffer) });
}

void Connection::send(std::span<const std::byte> buffer) {
    print_verbose("Sending {}-byte message to other client", buffer.size());
    std::scoped_lock lock{ send_mutex };
    socket.send(buffer);
}

void Connection::handle(std::span<std::byte> buffer) {
    if (is_acknowledgement_packet(buffer)) {
        print_debug("Acknowledgement packet received");
        on_connected();
    } else {
        peer_heartbeat_timer.arm(TIMEOUT_DURATION);
        if (!is_heartbeat(buffer)) {
            if (buffer.size() < sizeof(lib::mm::Packet_Header)) {
                throw std::runtime_error(std::format("Can't handle {}-byte message from other client because that's smaller than a packet header ({} bytes)", buffer.size(), sizeof(lib::mm::Packet_Header)));
            }
            message_manager.messages_in.push(lib::mm::msg::Receive{ std::vector<std::byte>{ buffer.begin(), buffer.end() } });
        }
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
    auto overloads = Overloads{
        [this](lib::mm::msg::Send &event) {
            print_debug("Handling {}-byte send request from message manager", event.buffer.size());
            send(event.buffer);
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
        Wait_Object wait_index = sync.wait();
        switch (wait_index) {
        case Receive_Event:
            print_verbose("Received on Connection object");
            prime();
            break;
        case Interrupt_Socket_Event:
            print_debug("Listening interrupted; assuming now connected and switching to waiting for a connect result");
            socket.cancel();
            prime();
            break;
        case Heartbeat_Repeater:
            heartbeat_repeater.reset();
            print_verbose("Heartbeat repeater triggered");
            send_heartbeat();
            break;
        case Peer_Heartbeat_Timer:
            print_debug("Peer timed out");
            socket.cancel();
            disconnect();
            goto FINISHED;
        case Request_Missing_Packets_Repeater:
            request_missing_packets_repeater.reset();
            print_verbose("Request missing packets repeater triggered");
            message_manager.messages_in.push(lib::mm::msg::Request_Missing_Packets{});
            break;
        case Stop_Event:
            print_debug("Stop received for Connection");
            goto FINISHED;
        case Message_Manager: {
            auto batch = message_manager.messages_out.pull();
            for (auto &variant : batch) {
                std::visit(overloads, variant);
            }
            break;
        }
        default:
            throw std::runtime_error(std::format("Unhandled wait result {}", std::underlying_type_t<Wait_Object>(wait_index)));
        }
    }
FINISHED:;
}

void Connection::send_application_data(std::span<const std::byte> buffer) {
    message_manager.messages_in.push(lib::mm::msg::Send{ std::vector<std::byte>{ buffer.begin(), buffer.end() } });
}
#pragma endregion

#pragma region Connection_Manager
void Connection_Manager::handle(const sockaddr_in &address, std::span<const std::byte> buffer) {
    if (address == local_address) {
        print_verbose("Ignoring broadcast from this address");
        return;
    }

    if (connection_cooldown_timer.armed()) {
        print_info("Ignoring broadcast from {} due to connection cooldown", address);
        return;
    }

    if (is_broadcast(buffer)) {
        Broadcast broadcast{ buffer };
        if (address < local_address) {
            // If the sender's IP addres is lower than ours, connect our socket to them and then send a handshake broadcast. We then await a response on the connection
            // The peer's connection socket's local port is in the broadcast.

            // Connect the socket to the peer.

            sockaddr_in peer_address = address;
            peer_address.sin_port = htons(broadcast.port);
            connection.connect(peer_address);
            awaiting_connection_confirmation = true;

            // Send handshake broadcast.

            sockaddr_in connect_address = connection.socket.local_address();
            print_debug("Sending handshake broadcast advertising local address {}", connect_address);
            Handshake_Broadcast handshake{ connect_address };
            send(lib::wrap(handshake));

            // Set the cooldown timer so we disconnect in case the peer doesn't respond.

            connection_cooldown_timer.arm(TIMEOUT_DURATION);
        } else {
            print_verbose("Not connecting to peer {} on port {} as their address is higher (ours is {})", address, broadcast.port, local_address);
        }
    } else if (is_handshake_broadcast(buffer)) {
        Handshake_Broadcast handshake{ buffer };
        if (handshake.address() > local_address) {
            // If the sender's IP address is higher than ours, they will have connected to our connection socket.
            // We can connect ours to theirs which they are advertising in the handshake, and then send them an acknowledgement.
            // Note we don't set awaiting_connection_confirmation because from our perspective we are already connected.

            sockaddr_in peer_address = address;
            peer_address.sin_port = htons(handshake.port);

            print_debug("Connecting to {} whose address is higher", peer_address);
            connection.connect(peer_address);
            connection.on_connected();

            print_debug("Sending acknowledgement to {}", address);
            connection.send(lib::wrap(Acknowledgement_Packet{}));
            connection_cooldown_timer.disarm();
        } else {
            throw std::runtime_error(std::format("Unexpected handshake packet from {} whose IP address is lower than this device's ({})", address, local_address));
        }
    } else {
        throw std::runtime_error(std::format("Unexpected broadcast received from {} ({} bytes)", address, buffer.size()));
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

void Connection_Manager::loop() {
    auto interconnection_event_handlers = Overloads{
        [this](const Connected &event) {
            on_connected(event.address);
        },
        [this](const Disconnected &) {
            on_disconnected();
        },
        [this](Message_Received &event) {
            application_events->push<Message_Received>({ std::move(event.buffer) });
        },
        [](const auto &) {
            throw std::runtime_error("Unexpected interconnection event");
        }
    };

    using enum Wait_Object;
    prime();
    while (true) {
        Wait_Object wait_index = sync.wait();
        switch (wait_index) {
        case Receive_Event:
            print_verbose("Connection Manager event triggered");
            prime();
            break;
        case Broadcast_Timer:
            print_verbose("Broadcast timer triggered");
            broadcast_repeater.reset();
            do_broadcast();
            break;
        case Connection_Cooldown:
            print_debug("Connection cooldown timer triggered");
            if (awaiting_connection_confirmation) {
                connection.disconnect();
            }
            connection_cooldown_timer.disarm();
            break;
        case Interconnection_Event: {

            auto batch = connection_events.pull();

            for (Connection_Event &event : batch) {
                std::visit(interconnection_event_handlers, event);
            }

            break;
        }
        case Event: {
#if defined(_MSC_VER)
            print_debug("Connection event received (desktop only)");
            while (true) {
                auto batch = events.pull();

                if (batch.empty()) {
                    break;
                }

                auto event_handlers = Overloads{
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
            break;
#else
            throw std::runtime_error("Unexpected UI event on this platform for Connection Manager");
#endif
        }
        case Stop_Event:
            print_debug("Stop event triggered");
            goto STOP;
        default:
            throw std::runtime_error("Unexpected wait result");
        }
    }
STOP:;
    print_debug("Connection Manager finished");
}

void Connection_Manager::do_broadcast() {
    uint16_t broadcast_port = ntohs(connection.socket.local_address().sin_port);
    Broadcast broadcast{ broadcast_port };
    send(lib::wrap(broadcast));
}

Connection_Manager::Connection_Manager(const Init &init, Connection_Events *connection_events, lib::handle_type stop_event_handle) :
    application_events{ connection_events },
    service_port{ init.service_port },
    local_address{ init.local_address },
    broadcast_address{ init.remote_address },
    sync{ this, stop_event_handle },
    connection{ init.local_address, &this->connection_events, connection_stop_event.base() } {
    print_info("Initialising connection manager");

    socket.set_broadcast();
    broadcast_repeater.arm(HEARTBEAT_PERIOD);

    {
        sockaddr_in listen_address{};
        listen_address.sin_addr = in_addr{ INADDR_ANY };
        listen_address.sin_family = AF_INET;
        listen_address.sin_port = htons(service_port);
        print_debug("Binding connection manager to {}", listen_address);
        socket.bind(listen_address);
    }

    print_info("Kicking off connection manager thread");

    thread = lib::thread{ Connection_Manager::thread_entry_point, this, "Sync Conn Mgr" };

    print_info("Returning from Connection Manager constructor");
}

Connection_Manager::~Connection_Manager() {
    connection_stop_event.signal();
}

lib::threads::return_type Connection_Manager::thread_entry_point(lib::threads::argument_type argument) {
    Connection_Manager &connection_manager = *reinterpret_cast<Connection_Manager *>(argument);
    connection_manager.loop();
    print_info("Returning from Connection Manager thread");
    return {};
}

void Connection_Manager::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock{ send_mutex };
    socket.send_to(buffer, broadcast_address);
    print_verbose("Sent {} bytes to {}", buffer.size(), broadcast_address);
}

void Connection_Manager::on_connected(sockaddr_in peer_address) {
    awaiting_connection_confirmation = false;
    broadcast_repeater.disarm();

    application_events->push<Connected>({ peer_address });
}

void Connection_Manager::on_disconnected() {
    print_debug("Client intends to disconnect");
    connection_stop_event.signal();
    connection.thread.join();
    connection_stop_event.reset();

    connection_cooldown_timer.disarm();
    awaiting_connection_confirmation = false;
    broadcast_repeater.arm(HEARTBEAT_PERIOD);

    application_events->push(Disconnected{});

    print_debug("Finished handling disconnect");
}

void Connection_Manager::send_application_data(std::span<const std::byte> buffer) {
    connection.send_application_data(buffer);
}

#pragma endregion