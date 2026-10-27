#include "connection.hpp"

#include "application/application.hpp"
#include "lib/win32.hpp"

Receive_Resources::Receive_Resources(size_t size, HANDLE event) : buffer(size), overlapped({ .hEvent = event }) {
    wsabuf = get_wsabuf(buffer);
}

Send_Resources::Send_Resources(std::span<const std::byte> payload) : buffer(payload) {
    wsabuf = get_wsabuf(buffer);
}

std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right) {
    uint32_t left_value = std::byteswap(left.sin_addr.S_un.S_addr);
    uint32_t right_value = std::byteswap(right.sin_addr.S_un.S_addr);
    return left_value <=> right_value;
}

bool same_address(const sockaddr_in &left, const sockaddr_in &right) {
    return (left.sin_addr.S_un.S_addr == right.sin_addr.S_un.S_addr) && (left.sin_port == right.sin_port);
}

Receive_From_Resources::Receive_From_Resources(size_t buffer_size, HANDLE receive_event) : size(buffer_size), receive_event(receive_event) {
    reset();
}

void Receive_From_Resources::reset() {
    buffer.clear();
    buffer.resize(size);
    overlapped = {};
    overlapped.hEvent = receive_event;
    wsabuf = get_wsabuf(buffer);
    flags = 0;
    byte_count = 0;
    from = {};
    from_len = sizeof(from);
}

WSABUF get_wsabuf(std::span<const std::byte> span) {
    WSABUF wsabuf = {};
    wsabuf.buf = (CHAR *)span.data();
    wsabuf.len = (ULONG)span.size();
    return wsabuf;
}

std::string in_string(sockaddr_in &address) {
    std::wstring wide_string(22, L'\0');
    DWORD wide_string_size = static_cast<DWORD>(wide_string.size());

    if (WSAAddressToStringW(reinterpret_cast<sockaddr *>(&address), sizeof(sockaddr_in), NULL, wide_string.data(), &wide_string_size) != 0) {
        w32::error_wsa("WSAAddressToStringW");
    }

    wide_string.resize(wide_string_size);
    std::string string = utf::convert(wide_string);
    return string;
}

sockaddr_in in_name(SOCKET &socket) {
    sockaddr_in name = {};
    int namelen = sizeof(name);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&name), &namelen) == SOCKET_ERROR) {
        w32::error_wsa("getsockname");
    }
    return name;
}

std::optional<sockaddr_in> in_peer(SOCKET &socket) {
    sockaddr_in name = {};
    int namelen = sizeof(name);
    if (getpeername(socket, reinterpret_cast<sockaddr *>(&name), &namelen) == SOCKET_ERROR) {
        if (int error_code = WSAGetLastError(); error_code == WSAENOTCONN) {
            return std::nullopt;
        } else {
            w32::error_wsa("getsockname");
        }
    }
    return name;
}

std::string in_name_string(SOCKET &socket) {
    sockaddr_in name = in_name(socket);
    std::string string = in_string(name);
    return string;
}

std::string in_peer_string(SOCKET &socket) {
    if (std::optional<sockaddr_in> name_opt = in_peer(socket)) {
        std::string string = in_string(*name_opt);
        return string;
    } else {
        return "(not connected)";
    }
}

[[nodiscard]] std::vector<Adapter_Info> get_adapter_infos() {
    ULONG buffer_size = 15'000;
    std::vector<std::byte> buffer(buffer_size);
    while (true) {
        ULONG result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_DNS_SERVER, NULL, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &buffer_size);
        switch (result) {
        case ERROR_SUCCESS:
            std::println("Got adapter addresses");
            goto GOT_ADAPTER_ADDRESSES;
        case ERROR_NOT_ENOUGH_MEMORY:
            std::println("Failed to get adapter addresses due to not enough memory; buffer can hold {} bytes but {} is needed", buffer.size(), buffer_size);
            buffer.resize(buffer_size);
            break;
        default:
            w32::error("GetAdaptersAddresses");
        }
    }
GOT_ADAPTER_ADDRESSES:;

    std::vector<Adapter_Info> result;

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

        std::println("Adapter {}: {} ({})", adapter_count, friendly_name, description);

        if (!has_valid_flags) {
            std::println("\tHas invalid flags");
        } else if (!has_valid_interface) {
            std::println("\tHas invalid interface");
        } else if (!has_valid_status) {
            std::println("\tHas invalid status");
        } else {
            std::println("\tIs valid with a {}-byte MTU", adapter->Mtu);

            PIP_ADAPTER_UNICAST_ADDRESS_LH socket_address = adapter->FirstUnicastAddress;
            while (socket_address != nullptr) {
                assert(socket_address->Address.iSockaddrLength == sizeof(sockaddr_in));
                sockaddr_in unicast_address = *reinterpret_cast<sockaddr_in *>(socket_address->Address.lpSockaddr);
                std::println("\tUnicast {}", in_string(unicast_address));

                uint32_t mask = std::byteswap(0xFF'FF'FF'FF >> socket_address->OnLinkPrefixLength);
                sockaddr_in broadcast_address = unicast_address;
                broadcast_address.sin_addr.S_un.S_addr |= mask;

                std::println("\tBroadcast {}", in_string(broadcast_address));

                Adapter_Info adapter_info = {};
                adapter_info.broadcast_address = broadcast_address;
                adapter_info.unicast_address = unicast_address;
                adapter_info.mtu = adapter->Mtu;
                result.push_back(adapter_info);

                socket_address = socket_address->Next;
            }
        }

        adapter_count++;
        adapter = adapter->Next;
    }

    return result;
}

void set_timer(w32::handle &timer, const LARGE_INTEGER &due, LONG period = 0) {
    if (SetWaitableTimer(timer.base(), &due, period, NULL, NULL, FALSE) == 0) {
        w32::error("SetWaitableTimer");
    }
}

bool is_set(HANDLE &event) {
    if (DWORD result = WaitForSingleObject(event, 0); result == WAIT_OBJECT_0) {
        return true;
    } else if (result == WAIT_TIMEOUT) {
        return false;
    } else {
        w32::error("WaitForSingleObject");
    }
}

#pragma region Connection
Connection::Connection(Wrapper *wrapper) :
    wrapper(wrapper) {
    wait_objects[Receive_Event] = w32::event(true, false);
    wait_objects[Stop_Event] = w32::event(true, false);
    wait_objects[Interrupt_Socket_Event] = w32::event(false, false);

    if ((wait_objects[Heartbeat_Timer] = CreateWaitableTimerW(NULL, FALSE, NULL)) == NULL) {
        w32::error("CreateWaitableTimerW");
    }
    if ((wait_objects[Peer_Heartbeat_Timer] = CreateWaitableTimerW(NULL, FALSE, NULL)) == NULL) {
        w32::error("CreateWaitableTimerW");
    }
    if ((wait_objects[Request_Missing_Packets_Timer] = CreateWaitableTimerW(NULL, FALSE, NULL)) == NULL) {
        w32::error("CreateWaitableTimerW");
    }

    if ((socket = WSASocketW(HINTS.ai_family, HINTS.ai_socktype, HINTS.ai_protocol, NULL, 0, WSA_FLAG_OVERLAPPED)) == INVALID_SOCKET) {
        w32::error_wsa("WSASocketW");
    }
}

void Connection::cleanup() {
    if (socket != INVALID_SOCKET) {
        if (closesocket(socket) == 0) {
            socket = INVALID_SOCKET;
        } else {
            w32::error_wsa("closesocket");
        }
    }
}

Connection::~Connection() {
    cleanup();
}

void Connection::on_connected() {
    status_ = Status::Connected;

    std::println("Connected to {} (MTU: {} bytes)", in_string(remote_address), mtu);

    set_timer(wait_objects[Heartbeat_Timer], RELATIVE_DUE_NOW, HEARTBEAT_PERIOD);
    set_timer(wait_objects[Request_Missing_Packets_Timer], REQUEST_MISSING_PACKETS_RELATIVE_DUE, HEARTBEAT_PERIOD);

    w32::set(wait_objects[Interrupt_Socket_Event]);

    wrapper->message_manager.on_connected(mtu);
}

void Connection::connect(sockaddr_in peer_address_, uint16_t mtu_) {
    if (!wrapper->connection_manager.reset_connection_cooldown()) {
        std::println("Not connecting to {} because of connection cooldown", in_string(peer_address_));
        return;
    }

    remote_address = peer_address_;
    mtu = mtu_;

    if (WSAConnect(socket, reinterpret_cast<sockaddr *>(&remote_address), sizeof(remote_address), NULL, NULL, NULL, NULL) == SOCKET_ERROR) {
        w32::error_wsa("WSAConnect");
    }

    std::println("Connected to {} (as the lower address)", in_string(remote_address));
}

void Connection::disconnect() {
    if (status_ == Status::Unbound) {
        throw std::runtime_error("Shouldn't disconnect when not bound");
    } else if (status_ != Status::Connected) {
        std::println("Not disconnecting; not connected");
        return;
    }

    constexpr sockaddr unspecified_address = {};
    if (::connect(socket, &unspecified_address, sizeof(unspecified_address)) == SOCKET_ERROR) {
        std::println("Failed to disconnect socket");
        w32::error("connect");
    }

    status_ = Status::Listening;

    if (CancelWaitableTimer(wait_objects[Heartbeat_Timer].base()) == 0) {
        w32::error("CancelWaitableTimer");
    }
    if (CancelWaitableTimer(wait_objects[Request_Missing_Packets_Timer].base()) == 0) {
        w32::error("CancelWaitableTimer");
    }
}

void Connection::bind() {
    local_address = {};
    local_address.sin_family = AF_INET;
    local_address.sin_addr.S_un.S_addr = INADDR_ANY;

    if (::bind(socket, reinterpret_cast<sockaddr *>(&local_address), sizeof(local_address)) == SOCKET_ERROR) {
        w32::error_wsa("bind");
    }

    socklen_t address_length = sizeof(local_address);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&local_address), &address_length) == SOCKET_ERROR) {
        w32::error_wsa("getsockname");
    }

    std::println("Bound connection socket to {}", in_string(local_address));

    status_ = Status::Listening;
}

DWORD Connection::thread_entry(LPVOID thread_parameter) {
    Connection_Thread_Resources &resources = *reinterpret_cast<Connection_Thread_Resources *>(thread_parameter);
    resources.connection->wait_objects[Stop_Event] = resources.stop_event;
    resources.connection->mtu = resources.mtu;

    resources.connection->bind();

    {
        std::scoped_lock lock(resources.mutex);
        resources.resources_used = true;
    }
    resources.cv.notify_all();

    resources.connection->loop();
    return 0;
}

void Connection::send(std::span<const std::byte> payload) {
    Send_Resources resources(payload);
    if (WSASend(socket, &resources.wsabuf, 1, &resources.bytes_sent, 0, NULL, NULL) != 0) {
        w32::error_wsa("WSASend");
    }
}

Connection::Status Connection::status() {
    return status_;
}

uint16_t Connection::local_port() {
    return local_address.sin_port;
}

void Connection::send_heartbeat() {
    std::vector<std::byte> packet(sizeof(uint64_t)); // TODO: Don't allocate every time.
    std::ranges::fill(packet, std::byte(-1));
    send(packet);
}

void Connection::handle(Receive_From_Resources &resources) {
    resources.buffer.resize(resources.byte_count);

    using enum Status;
    switch (status_) {
    case Connected: {
        if (is_acknowledgement_packet(resources.buffer)) {
            print_debug("Acknowledgement packet received");
            wrapper->application.on_connected();
        } else {
            set_timer(wait_objects[Peer_Heartbeat_Timer], TIMEOUT_RELATIVE_DUE);
            if (!is_heartbeat(resources.buffer)) {
                wrapper->message_manager.receive(resources.buffer);
            }
        }
        break;
    }
    case Listening: {
        if (is_acknowledgement_packet(resources.buffer) || is_handshake_broadcast(resources.buffer)) {
            print_debug("Ignoring acknowledgemenet/handshake packet on connection object");
            break;
        }

        if (!wrapper->connection_manager.reset_connection_cooldown()) {
            std::println("Not connecting to {} because of connection cooldown", in_string(resources.from));
            return;
        }

        if (resources.byte_count != sizeof(Broadcast)) {
            throw std::runtime_error(std::format("Expected {} bytes while unconnected but got {}", sizeof(Broadcast), resources.byte_count));
        }

        Broadcast broadcast{ resources.buffer };
        remote_address = resources.from; // The packet will be from 'socket 2' so it will already have the port.

        if (WSAConnect(socket, reinterpret_cast<sockaddr *>(&remote_address), sizeof(remote_address), NULL, NULL, NULL, NULL) == SOCKET_ERROR) {
            w32::error_wsa("WSAConnect");
        }

        on_connected();
        break;
    }
    default:
        throw std::runtime_error("Invalid status for handling");
    }

    resources.reset();
}

void Connection::prime(Receive_From_Resources &resources) {
    while (true) {
        using enum Status;
        switch (status_) {
        case Connected: {
            if (int result = WSARecv(socket, &resources.wsabuf, 1, &resources.byte_count, &resources.flags, &resources.overlapped, NULL); result == 0) {
                assert(is_set(resources.overlapped.hEvent));
                handle(resources);
                goto PRIME_ANOTHER;
            } else if (result == SOCKET_ERROR) {
                int error_code = WSAGetLastError();
                if (error_code == WSA_IO_PENDING) {
                    goto PRIMED;
                } else {
                    w32::error_code("WSARecv", error_code);
                }
            } else {
                throw std::runtime_error("Invalid recv");
            }
        }
        case Listening: {
            if (int result = WSARecvFrom(socket, &resources.wsabuf, 1, &resources.byte_count, &resources.flags, reinterpret_cast<sockaddr *>(&resources.from), &resources.from_len, &resources.overlapped, NULL); result == 0) {
                assert(is_set(resources.overlapped.hEvent));
                resources.buffer.resize(resources.byte_count);
                handle(resources);
                goto PRIME_ANOTHER;
            } else if (result == SOCKET_ERROR) {
                int error_code = WSAGetLastError();
                if (error_code == WSA_IO_PENDING) {
                    goto PRIMED;
                } else {
                    w32::error_code("WSARecvFrom", error_code);
                }
            } else {
                throw std::runtime_error("Invalid recvfrom");
            }
        }
        default:
            throw std::runtime_error("Invalid status for receiving");
        }
    PRIME_ANOTHER:;
    }
PRIMED:;
}

void Connection::loop() {
    assert(status_ == Status::Listening);
    Receive_From_Resources resources(mtu, wait_objects[Receive_Event].base());
    prime(resources);
    while (true) {
        DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), reinterpret_cast<HANDLE *>(wait_objects.data()), FALSE, INFINITE);
        bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
        if (!wait_succeeded) {
            w32::error("WaitForMultipleObjects");
        }

        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        switch (wait_index) {
        case Receive_Event: {
            if (WSAGetOverlappedResult(socket, &resources.overlapped, &resources.byte_count, FALSE, &resources.flags) == TRUE) {
                handle(resources);
                prime(resources);
            } else {
                w32::error_wsa("WSAGetOverlappedResult");
            }
            break;
        }
        case Stop_Event:
            std::println("Stop received for Connection");
            goto STOP_RECEIVED;
        case Interrupt_Socket_Event: {
            std::println("Listening interrupted; assuming now connected and switching to waiting for a connect result");

            if (CancelIo(reinterpret_cast<HANDLE>(socket)) == 0) {
                w32::error("CancelIo");
            }

            prime(resources);
            break;
        }
        case Heartbeat_Timer: {
            if (status_ == Status::Connected) {
                send_heartbeat();
            }
            break;
        }
        case Peer_Heartbeat_Timer:
            std::println("Peer timed out");

            if (CancelIo(reinterpret_cast<HANDLE>(socket)) == 0) {
                w32::error("CancelIo");
            }

            disconnect();
            prime(resources);
            break;
        case Request_Missing_Packets_Timer:
            wrapper->message_manager.request_missing_packets();
            set_timer(wait_objects[Request_Missing_Packets_Timer], REQUEST_MISSING_PACKETS_RELATIVE_DUE);
            break;
        default:
            throw std::runtime_error(std::format("Unhandled wait result {}", wait_index));
        }
    }
STOP_RECEIVED:;
    {
        std::scoped_lock lock(mutex);
        status_ = Status::Unbound;
    }
    cv.notify_all();
}
#pragma endregion

#pragma region Connection_Manager
void Connection_Manager::handle_receive(Receive_From_Resources &resources) {
    if (resources.from_len != sizeof(sockaddr_in)) {
        throw std::runtime_error("Received non-IPv4 packet on broadcast socket");
    }

    if (is_broadcast(resources.buffer)) {
        Broadcast broadcast{ resources.buffer };
        if (adapter_info.unicast_address > resources.from) {
            sockaddr_in peer_address = resources.from;
            peer_address.sin_port = htons(broadcast.port);

            // Connect.

            uint16_t minimum_mtu = std::min(broadcast.mtu, PACKET_SIZE);
            connection.connect(peer_address, minimum_mtu);

            // Send handshake broadcast.

            Handshake_Broadcast handshake{ connection.local_port(), PACKET_SIZE, peer_address.sin_addr.S_un.S_addr };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&handshake), sizeof(handshake) };
            send(send_buffer);

            print_debug(std::format("Handshake broadcast sent advertising port {} MTU {} for peer address {}.{}.{}.{}", handshake.port, handshake.mtu, handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3]));
        } else {
            print_verbose(std::format("Not connecting to peer {} on port {} as their address is higher", in_string(resources.from), broadcast.port));
        }
    } else if (is_handshake_broadcast(resources.buffer)) {
        Handshake_Broadcast handshake{ resources.buffer };

        uint32_t handshake_address;
        static_assert(sizeof(handshake_address) == sizeof(handshake.address));
        std::memcpy(&handshake_address, handshake.address, sizeof(handshake_address));

        if (handshake_address == adapter_info.unicast_address.sin_addr.S_un.S_addr) {
            if (resources.from < adapter_info.unicast_address) {
                throw std::runtime_error(std::format("Unexpected handshake packet from {} whose IP address is lower than this device's ({})", in_string(resources.from), in_string(adapter_info.unicast_address)));
            }

            sockaddr_in peer_address = resources.from;
            peer_address.sin_port = htons(handshake.port);
            uint16_t minimum_mtu = std::min(handshake.mtu, PACKET_SIZE);

            print_debug(std::format("Connecting to {} as whose address is higher", in_string(peer_address)));
            connection.connect(peer_address, minimum_mtu);
            wrapper->application.on_connected();

            print_debug(std::format("Sending acknowledgement", in_string(resources.from)));
            Acknowledgement_Packet ack;
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&ack), sizeof(ack) };
            connection.send(send_buffer);
        } else {
            throw std::runtime_error(std::format("Unhandled peer address other than the one for this device: {}.{}.{}.{} (this is {})", handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3], in_string(adapter_info.unicast_address)));
        }
    } else {
        throw std::runtime_error(std::format("Unexpected buffer size on broadcast socket: {} bytes", resources.buffer.size()));
    }

    sockaddr_in peer_address = {};
    std::memcpy(&peer_address, &resources.from, sizeof(sockaddr_in));
    std::string peer_address_string = in_string(peer_address);

    Broadcast broadcast{ resources.buffer };
    if (adapter_info.unicast_address > peer_address) {
        sockaddr_in peer_application_address = peer_address;
        peer_application_address.sin_port = htons(broadcast.port);
        connection.connect(peer_application_address, std::min(static_cast<uint16_t>(adapter_info.mtu), broadcast.mtu));
    } else {
        std::println("Received broadcast from peer {} advising to use port {}, but peer's address is higher than this node {}", peer_address_string, broadcast.port, in_string(adapter_info.unicast_address));
    }

    resources.reset();
}

void Connection_Manager::loop() {
    Receive_From_Resources resources(adapter_info.mtu, wait_objects[Receive_Event].base());

    auto prime_receive = [this](Receive_From_Resources &resources) {
        int receive_result = 0;
        while (true) {
            if ((receive_result = WSARecvFrom(socket, &resources.wsabuf, 1, &resources.byte_count, &resources.flags, reinterpret_cast<sockaddr *>(&resources.from), &resources.from_len, &resources.overlapped, NULL)) == 0) {
                handle_receive(resources);
            } else if (receive_result == SOCKET_ERROR) {
                int error_code = WSAGetLastError();
                if (error_code == WSA_IO_PENDING) {
                    break;
                } else {
                    w32::error_code("WSARecvFrom", error_code);
                }
            }
        }
    };

    prime_receive(resources);
    std::println("Receiving on {} to {}", in_name_string(socket), in_peer_string(socket));
    while (true) {
        DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), reinterpret_cast<HANDLE *>(wait_objects.data()), FALSE, INFINITE);
        bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
        if (!wait_succeeded) {
            w32::error("WaitForMultipleObjects");
        }

        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        switch (wait_index) {
        case Receive_Event: {
            std::println("Received on broadcast socket");
            if (WSAGetOverlappedResult(socket, &resources.overlapped, &resources.byte_count, FALSE, &resources.flags) == TRUE) {
                if (reset_connection_cooldown()) {
                    // The cooldown timer is set so we can connect.
                    handle_receive(resources);
                    prime_receive(resources);
                } else {
                    std::println("Can't connect as connection cooldown timer is active");
                }
                continue;
            } else {
                w32::error_wsa("WSAGetOverlappedResult");
            }
            break;
        }
        case Stop_Event:
            goto STOP;
        case Broadcast_Timer: {
            if (connection.status() == Connection::Status::Connected) {
                continue;
            }

            uint16_t broadcast_port;
            {
                std::scoped_lock connection_lock(connection.mutex);
                if (connection.status() == Connection::Status::Unbound) {
                    std::println("Assuming stop event has been set and exiting");
                    return;
                }
                broadcast_port = ntohs(connection.local_port());
            }

            Broadcast broadcast{ broadcast_port, static_cast<uint16_t>(adapter_info.mtu) };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&broadcast), sizeof(broadcast) };
            send(send_buffer);
            break;
        }
        case Event: {
            std::println("Connection event received");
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

                std::ranges::for_each(batch, [&event_handlers](auto &event) { std::visit(event_handlers, event); });
            }
            break;
        }
        default:
            throw std::runtime_error("Unexpected wait result");
        }
    }
STOP:;
    std::println("Connection manager finished");
}

bool Connection_Manager::reset_connection_cooldown() {
    DWORD wait_result = WaitForSingleObject(connection_cooldown_timer.base(), 0);
    if (wait_result != WAIT_OBJECT_0) {
        if (wait_result == WAIT_TIMEOUT) {
            return false;
        } else {
            w32::error("WaitForSingleObject");
        }
    }

    set_timer(connection_cooldown_timer, TIMEOUT_RELATIVE_DUE);
    return true;
}

Connection_Manager::Connection_Manager(Wrapper *wrapper) :
    wrapper(wrapper),
    connection(wrapper) {
    try {
        if ((socket = WSASocketW(HINTS.ai_family, HINTS.ai_socktype, HINTS.ai_protocol, NULL, 0, WSA_FLAG_OVERLAPPED)) == INVALID_SOCKET) {
            w32::error_wsa("WSASocketW");
        }

        BOOL broadcast_option = TRUE;
        if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char *>(&broadcast_option), sizeof(broadcast_option)) == SOCKET_ERROR) {
            w32::error_wsa("setsockopt");
        }

        wait_objects[Receive_Event] = w32::event(true, false);

        if (connection_cooldown_timer = CreateWaitableTimerW(NULL, TRUE, NULL); connection_cooldown_timer == NULL) {
            w32::error("CreateWaitableTimerW");
        }
        if (wait_objects[Broadcast_Timer] = CreateWaitableTimerW(NULL, FALSE, NULL); wait_objects[Broadcast_Timer] == NULL) {
            w32::error("CreateWaitableTimerW");
        }
        wait_objects[Event] = events.semaphore;

        set_timer(connection_cooldown_timer, RELATIVE_DUE_NOW); // Set the cooldown timer immediately so that we can accept connections.
        set_timer(wait_objects[Broadcast_Timer], RELATIVE_DUE_NOW, BROADCAST_TIMER_PERIOD);
    } catch (std::exception e) {
        std::println("Failed to initialise Connection_Manager object");
        cleanup();
        throw;
    }
}

Connection_Manager::~Connection_Manager() {
    cleanup();
}

void Connection_Manager::cleanup() {
    if (socket != INVALID_SOCKET) {
        closesocket(socket);
        socket = INVALID_SOCKET;
    }

    port = UINT16_MAX;
}

void Connection_Manager::connect() {
    std::vector<Adapter_Info> adapter_infos = get_adapter_infos();
    adapter_info = adapter_infos.front();
    adapter_info.broadcast_address.sin_port = htons(port);

    sockaddr_in listen_address = {};
    listen_address.sin_family = AF_INET;
    listen_address.sin_addr.S_un.S_addr = INADDR_ANY;
    listen_address.sin_port = port;

    std::println("Binding to {}", in_string(adapter_info.broadcast_address));

    if (::bind(socket, reinterpret_cast<sockaddr *>(&listen_address), sizeof(listen_address)) == SOCKET_ERROR) {
        w32::error_wsa("bind");
    }

    {
        Connection_Thread_Resources resources;
        resources.connection = &connection;
        resources.mtu = static_cast<uint16_t>(adapter_info.mtu);
        resources.stop_event = wait_objects[Stop_Event];
        HANDLE thread_handle = CreateThread(NULL, 0, &Connection::thread_entry, &resources, 0, NULL);
        if (thread_handle == NULL) {
            w32::error("CreateThread");
        }
        connection_thread = std::move(w32::thread{ thread_handle, "Sync Connection Thread" });

        std::unique_lock lock(resources.mutex);
        resources.cv.wait(lock, [&resources]() { return resources.resources_used; });
    }

    loop();
}

DWORD Connection_Manager::thread_entry(LPVOID thread_parameter) {
    Connection_Manager *connection_manager = reinterpret_cast<Connection_Manager *>(thread_parameter);
    connection_manager->connect();
    connection_manager->cleanup();
    return 0;
}

void Connection_Manager::send(std::span<const std::byte> packet_buffer) {
    Send_Resources send_resources(packet_buffer);

    if (WSASendTo(socket, &send_resources.wsabuf, 1, &send_resources.bytes_sent, 0, reinterpret_cast<sockaddr *>(&adapter_info.broadcast_address), sizeof(adapter_info.broadcast_address), NULL, NULL) != 0) {
        w32::error_wsa("WSASend");
    }
}

void Connection_Manager::start(std::string_view port_string_view, w32::handle stop_event) {
    char *port_string_view_end = nullptr;
    long raw_port = std::strtol(port_string_view.data(), &port_string_view_end, 10);
    ptrdiff_t characters_read = port_string_view_end - port_string_view.data();
    if (characters_read != static_cast<ptrdiff_t>(port_string_view.size())) {
        throw std::runtime_error(std::format("strtol read a different number of characters for the port than expected (expected {} and got {})", port_string_view.size(), characters_read));
    }
    if ((raw_port <= 0) || (raw_port > std::numeric_limits<uint16_t>::max())) {
        throw std::runtime_error(std::format("Invalid port: {}", raw_port));
    }
    port = static_cast<uint16_t>(raw_port);
    wait_objects[Stop_Event] = stop_event;

    HANDLE thread_handle = CreateThread(NULL, 0, &Connection_Manager::thread_entry, this, 0, NULL);
    if (thread_handle == NULL) {
        w32::error("CreateThread");
    }
    thread = std::move(w32::thread{ thread_handle, "Sync Connection Manager Thread" });
}
#pragma endregion