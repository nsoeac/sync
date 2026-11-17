#include "connection.hpp"

#include <common/encoding/encoding.hpp>
#include <common/log/log.hpp>
#include <common/wrapper.hpp>

Adapter_Info::Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast) : unicast(unicast), broadcast(broadcast) {}

#if defined(_MSC_VER)

[[nodiscard]] Adapter_Info get_adapter_info() {
    ULONG buffer_size = 15'000;
    std::vector<std::byte> buffer(buffer_size);
    while (true) {
        ULONG result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_DNS_SERVER, NULL, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &buffer_size);
        switch (result) {
        case ERROR_SUCCESS:
            print_verbose("Got adapter addresses");
            goto GOT_ADAPTER_ADDRESSES;
        case ERROR_NOT_ENOUGH_MEMORY:
            print_verbose("Failed to get adapter addresses due to not enough memory; buffer can hold {} bytes but {} is needed", buffer.size(), buffer_size);
            buffer.resize(buffer_size);
            break;
        default:
            w32::error("GetAdaptersAddresses");
        }
    }
GOT_ADAPTER_ADDRESSES:;

    size_t adapter_count = 0;
    PIP_ADAPTER_ADDRESSES adapter = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
    while (adapter != nullptr) {
        if (adapter->FriendlyName == nullptr) {
            throw std::runtime_error("Missing adapter friendly name");
        }

        if (adapter->Description == nullptr) {
            throw std::runtime_error("Missing adapter description");
        }

        std::string friendly_name = utf::convert(adapter->FriendlyName);
        std::string description = utf::convert(adapter->Description);

        bool has_valid_flags = !(adapter->ReceiveOnly | adapter->NoMulticast);
        bool has_valid_interface = (adapter->IfType == IF_TYPE_ETHERNET_CSMACD) || (adapter->IfType == IF_TYPE_IEEE80211);
        bool has_valid_status = adapter->OperStatus == IfOperStatusUp;

        print_verbose("Adapter {}: {} ({})", adapter_count, friendly_name, description);

        if (!has_valid_flags) {
            print_verbose("\tHas invalid flags");
        } else if (!has_valid_interface) {
            print_verbose("\tHas invalid interface");
        } else if (!has_valid_status) {
            print_verbose("\tHas invalid status");
        } else {
            PIP_ADAPTER_UNICAST_ADDRESS_LH socket_address = adapter->FirstUnicastAddress;
            while (socket_address != nullptr) {
                if (socket_address->Address.iSockaddrLength != sizeof(SOCKADDR_IN)) {
                    throw std::runtime_error("Expected IPv4 address");
                }

                SOCKADDR_IN unicast_address;
                std::memcpy(&unicast_address, socket_address->Address.lpSockaddr, sizeof(unicast_address));

                uint32_t mask = std::byteswap(0xFF'FF'FF'FF >> socket_address->OnLinkPrefixLength);
                SOCKADDR_IN broadcast_address = unicast_address;
                broadcast_address.sin_addr.S_un.S_addr |= mask;

                print_verbose("\tUnicast {}", unicast_address);
                print_verbose("\tBroadcast {}", broadcast_address);

                Adapter_Info adapter_info{ unicast_address, broadcast_address };
                return adapter_info;
                // socket_address = socket_address->Next;
            }
        }

        adapter_count++;
        adapter = adapter->Next;
    }

    throw std::runtime_error("No adapter found");
}

#else

[[nodiscard]] std::string stringify_siocgifflags(unsigned flags) {
    std::string string;

    auto add_flag = [&](int flag, std::string_view flag_name) {
        if (flags & flag) {
            if (string.empty()) string = flag_name;
            else string += std::format(", {}", flag_name);
            flags &= ~flag;
        }
    };

    add_flag(IFF_UP, "IFF_UP");
    add_flag(IFF_BROADCAST, "IFF_BROADCAST");
    add_flag(IFF_DEBUG, "IFF_DEBUG");
    add_flag(IFF_LOOPBACK, "IFF_LOOPBACK");
    add_flag(IFF_POINTOPOINT, "IFF_POINTOPOINT");
    add_flag(IFF_RUNNING, "IFF_RUNNING");
    add_flag(IFF_NOARP, "IFF_NOARP");
    add_flag(IFF_PROMISC, "IFF_PROMISC");
    add_flag(IFF_NOTRAILERS, "IFF_NOTRAILERS");
    add_flag(IFF_ALLMULTI, "IFF_ALLMULTI");
    add_flag(IFF_MASTER, "IFF_MASTER");
    add_flag(IFF_SLAVE, "IFF_SLAVE");
    add_flag(IFF_MULTICAST, "IFF_MULTICAST");
    add_flag(IFF_PORTSEL, "IFF_PORTSEL");
    add_flag(IFF_AUTOMEDIA, "IFF_AUTOMEDIA");
    add_flag(IFF_DYNAMIC, "IFF_DYNAMIC");
    add_flag(IFF_LOWER_UP, "IFF_LOWER_UP");
    add_flag(IFF_DORMANT, "IFF_DORMANT");
    add_flag(IFF_ECHO, "IFF_ECHO");
    return string;
}

[[nodiscard]] Adapter_Info get_adapter_info() {
    print_debug("Finding broadcast address");

    ifaddrs *interface = nullptr;
    if (getifaddrs(&interface) == -1) {
        ndk::error("getifaddrs");
    }

    unsigned int required_flags = IFF_UP | IFF_RUNNING | IFF_BROADCAST;
    unsigned int invalid_flags = IFF_LOOPBACK | IFF_NOARP;

    while (interface != nullptr) {
        bool is_ipv4 = interface->ifa_addr->sa_family == AF_INET;
        bool has_valid_flags = ((interface->ifa_flags & required_flags) == required_flags) && !(interface->ifa_flags & invalid_flags);

        if (!is_ipv4) {
            print_debug("Interface {} is not IPv4", interface->ifa_name);
            goto NEXT_INTERFACE;
        } else if (!has_valid_flags) {
            print_debug("Interface {} lacks required flags or has invalid flags", interface->ifa_name);
            goto NEXT_INTERFACE;
        } else {
            print_debug("Interface: {}", interface->ifa_name);
        }

        {
            sockaddr_in unicast_address = {};
            std::memcpy(&unicast_address, interface->ifa_addr, sizeof(sockaddr_in));

            char *address_string = inet_ntoa(unicast_address.sin_addr);
            print_debug("\tAddress: {}", address_string);

            std::string interface_flags = stringify_siocgifflags(interface->ifa_flags);
            print_debug("\tFlags: {}", interface_flags);

            sockaddr_in mask_address = {};
            std::memcpy(&mask_address, interface->ifa_netmask, sizeof(sockaddr_in));
            sockaddr_in broadcast_address = unicast_address;
            uint32_t mask = 0;
            std::memcpy(&mask, &mask_address.sin_addr, sizeof(mask));
            broadcast_address.sin_addr.s_addr |= ~mask;

            Adapter_Info adapter_info{ unicast_address, broadcast_address };
            freeifaddrs(interface);
            return adapter_info;
        }

    NEXT_INTERFACE:;
        interface = interface->ifa_next;
    }

    throw std::runtime_error("No suitable interface found");
}

#endif

std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right) {
    uint32_t left_value;
    uint32_t right_value;
    std::ranges::copy_backward(lib::wrap(left.sin_addr), lib::writable_wrap(left_value).end());
    std::ranges::copy_backward(lib::wrap(right.sin_addr), lib::writable_wrap(right_value).end());
    return left_value <=> right_value;
}

bool operator==(const sockaddr_in &left, const sockaddr_in &right) {
    if ((left.sin_family != AF_INET) || (right.sin_family != AF_INET)) {
        throw std::runtime_error("Can't compare non-IPv4 sockaddr_in");
    }
    return std::memcmp(&left.sin_addr, &right.sin_addr, sizeof(left.sin_addr)) == 0;
}

Broadcast::Broadcast(std::span<const std::byte> buffer) {
    assert(buffer.size() == sizeof(Broadcast));
    std::memcpy(this, buffer.data(), sizeof(Broadcast));
}

Broadcast::Broadcast(uint16_t port) : port{ port } {}

bool is_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Broadcast);
}

Handshake_Broadcast::Handshake_Broadcast(std::span<const std::byte> buffer) {
    assert(buffer.size() == sizeof(Handshake_Broadcast));
    std::memcpy(this, buffer.data(), sizeof(Handshake_Broadcast));
}

Handshake_Broadcast::Handshake_Broadcast(const sockaddr_in &socket_local_address) {
    port = ntohs(socket_local_address.sin_port);
    std::memcpy(octets, &socket_local_address.sin_addr, sizeof(octets));
}

sockaddr_in Handshake_Broadcast::address() const {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    static_assert(sizeof(address.sin_addr) == sizeof(octets));
    std::memcpy(&address.sin_addr, octets, sizeof(octets));
    return address;
}

bool is_handshake_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Handshake_Broadcast);
}

bool is_acknowledgement_packet(std::span<const std::byte> buffer) {
    return (buffer.size() == sizeof(Acknowledgement_Packet)) && (std::to_integer<uint8_t>(buffer[0]) == 1);
}

bool is_heartbeat(std::span<const std::byte> buffer) {
    return (buffer.size() == 8) && std::ranges::all_of(buffer, [](uint8_t value) { return value == UINT8_MAX; }, [](std::byte byte) { return std::to_integer<uint8_t>(byte); });
}

Message_Received::Message_Received(std::vector<std::byte> &&buffer) : buffer{ std::move(buffer) } {}

Connected::Connected(sockaddr_in address) : address{ address } {}

#if defined(_MSC_VER)
Connection_Manager::Synchronisation::Synchronisation(Connection_Manager *connection_manager) :
    wait_objects{
        connection_manager->socket.synchronisation_handle(),
        connection_manager->broadcast_repeater.base(),
        connection_manager->connection_cooldown_timer.base(),
        connection_manager->events.synchronisation_handle(),
        connection_manager->client_intends_to_disconnect_event.base(),
        connection_manager->wrapper->stop_event.base(),
    } {}

Connection_Manager::Wait_Object Connection_Manager::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(w32::wait_for_multiple_objects(wait_objects));
    return result;
}

Connection::Synchronisation::Synchronisation(Connection *connection) :
    wait_objects{
        connection->socket.synchronisation_handle(),
        connection->interrupt_socket_event.base(),
        connection->heartbeat_repeater.base(),
        connection->peer_heartbeat_timer.base(),
        connection->request_missing_packets_repeater.base(),
        connection->stop_event.base()
    } {}

Connection::Wait_Object Connection::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(w32::wait_for_multiple_objects(wait_objects));
    return result;
}
#else
Connection::Synchronisation::Synchronisation(Connection *connection) {
    using enum Wait_Object;
    epoll.add(connection->stop_event.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Stop_Event) });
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

Connection_Manager::Synchronisation::Synchronisation(Connection_Manager *connection_manager) {
    using enum Wait_Object;
    epoll.add(connection_manager->wrapper->stop_event.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Stop_Event) });
    epoll.add(connection_manager->socket.base(), EPOLLIN | EPOLLET, { .u32 = std::underlying_type_t<Wait_Object>(Receive_Event) });
    epoll.add(connection_manager->broadcast_repeater.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Broadcast_Timer) });
    epoll.add(connection_manager->connection_cooldown_timer.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Connection_Cooldown) });
    epoll.add(connection_manager->client_intends_to_disconnect_event.base(), EPOLLIN, { .u32 = std::underlying_type_t<Wait_Object>(Client_Intends_To_Disconnect) });
}

Connection::Wait_Object Connection::Synchronisation::wait() {
    Wait_Object result = static_cast<Wait_Object>(epoll.wait().data.u32);
    return result;
}
#endif

Connection_Manager::Init_State::Init_State(Wrapper_Base *wrapper, uint16_t service_port, sockaddr_in local_address, sockaddr_in remote_address) : wrapper(wrapper), service_port(service_port), local_address(local_address), remote_address(remote_address) {}

Connection_Manager::Init_State create_connection_manager_init_state(Wrapper_Base *wrapper, uint16_t service_port) {
    Adapter_Info adapter_info = get_adapter_info();
    sockaddr_in broadcast_address = adapter_info.broadcast;
    broadcast_address.sin_port = htons(service_port);
    Connection_Manager::Init_State state{ wrapper, service_port, adapter_info.unicast, broadcast_address };
    return state;
}

#pragma region Connection
Connection::Connection(Wrapper_Base *wrapper, const sockaddr_in &local_address) :
    wrapper{ wrapper },
    message_manager{ this },
    sync{ this } {
    print_debug("Binding connection to local address so we can get a port");
    assert(local_address.sin_port == 0);
    socket.bind(local_address);

    print_debug("Connection constructor finished; bound to {}", socket.local_address());
}

Connection::~Connection() {
    stop_event.signal();
    thread.join();
}

void Connection::on_connected() {
    print_debug("Connected to {}", socket.remote_address());

    wrapper->connection_manager.on_connected();

    heartbeat_repeater.arm(HEARTBEAT_PERIOD);
    request_missing_packets_repeater.arm(HEARTBEAT_PERIOD);
    peer_heartbeat_timer.arm(TIMEOUT_DURATION);
}

void Connection::connect(sockaddr_in remote_address) {
    print_debug("Connection is connecting");
    socket.connect(remote_address);
    thread = lib::thread{ Connection::thread_entry, this, "Sync Conn" };
}

void Connection::disconnect() {
    heartbeat_repeater.disarm();
    request_missing_packets_repeater.disarm();
    peer_heartbeat_timer.disarm();
    message_manager.reset();
    wrapper->connection_manager.client_intends_to_disconnect_event.signal();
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
    wrapper->connection_events.push(Message_Received{ std::move(buffer) });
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
            message_manager.receive(buffer);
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
        case Stop_Event:
            print_debug("Stop received for Connection");
            goto FINISHED;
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
            message_manager.request_missing_packets();
            break;
        default:
            throw std::runtime_error(std::format("Unhandled wait result {}", std::underlying_type_t<Wait_Object>(wait_index)));
        }
    }
FINISHED:;
}

void Connection::send_application_data(std::span<const std::byte> buffer) {
    message_manager.send_application_data(buffer);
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
        case Client_Intends_To_Disconnect:
            print_debug("Client intends to disconnect");
            client_intends_to_disconnect_event.reset();
            connection.stop_event.signal();
            connection.thread.join();
            connection.stop_event.reset();
            on_disconnected();
            print_debug("Finished handling disconnect");
            break;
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

Connection_Manager::Connection_Manager(const Init_State &init_state) :
    wrapper{ init_state.wrapper },
    service_port{ init_state.service_port },
    local_address{ init_state.local_address },
    broadcast_address{ init_state.remote_address },
    sync{ this },
    connection{ init_state.wrapper, init_state.local_address } {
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

    // TODO: Start the connection thread when there's something to connect to.
    // connection_thread = lib::thread{ Connection::thread_entry, &connection, "Sync Conn" };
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

void Connection_Manager::on_connected() {
    awaiting_connection_confirmation = false;
    broadcast_repeater.disarm();

    wrapper->connection_events.push(Connected{ connection.socket.remote_address() });
}

void Connection_Manager::on_disconnected() {
    connection_cooldown_timer.disarm();
    awaiting_connection_confirmation = false;
    broadcast_repeater.arm(HEARTBEAT_PERIOD);

    wrapper->connection_events.push(Disconnected{});
}

void Connection_Manager::send_application_data(std::span<const std::byte> buffer) {
    connection.send_application_data(buffer);
}

#pragma endregion