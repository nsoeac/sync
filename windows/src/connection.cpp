#include "connection.hpp"

#include "message_manager/message_manager.hpp"

#include "lib/lib.hpp"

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
    return left.sin_addr.S_un.S_addr == right.sin_addr.S_un.S_addr;
}

Receive_From_Resources::Receive_From_Resources(size_t buffer_size, HANDLE receive_event) : size(buffer_size), receive_event(receive_event), buffer(buffer_size), overlapped({ .hEvent = receive_event }) {
    wsabuf = get_wsabuf(buffer);
}

void Receive_From_Resources::reset() {
    buffer.clear();
    buffer.resize(size);
    overlapped = {};
    overlapped.hEvent = receive_event;
    wsabuf = get_wsabuf(buffer);
    flags = 0;
    bytes_received = 0;
    from = {};
    from_len = sizeof(from);
}

WSABUF get_wsabuf(std::span<const std::byte> span) {
    WSABUF wsabuf = {};
    wsabuf.buf = (CHAR *)span.data();
    wsabuf.len = (ULONG)span.size();
    return wsabuf;
}

std::string sockaddr_in_to_string(sockaddr_in &address) {
    std::wstring wide_string(22, L'\0');
    DWORD wide_string_size = static_cast<DWORD>(wide_string.size());

    if (WSAAddressToStringW(reinterpret_cast<sockaddr *>(&address), sizeof(sockaddr_in), NULL, wide_string.data(), &wide_string_size) != 0) {
        THROW_WSA(WSAAddressToStringW);
    }

    wide_string.resize(wide_string_size);
    std::string string = convert(wide_string);
    return string;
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
            THROW_WIN32(GetAdaptersAddresses);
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

        std::string friendly_name = convert(adapter->FriendlyName);
        std::string description = convert(adapter->Description);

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
                std::println("\tUnicast {}", sockaddr_in_to_string(unicast_address));

                uint32_t mask = std::byteswap(0xFF'FF'FF'FF >> socket_address->OnLinkPrefixLength);
                sockaddr_in broadcast_address = unicast_address;
                broadcast_address.sin_addr.S_un.S_addr |= mask;

                std::println("\tBroadcast {}", sockaddr_in_to_string(broadcast_address));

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

void reset_timer(HANDLE timer, LONG due) {
    LARGE_INTEGER converted_due = { .QuadPart = -due };
    if (SetWaitableTimer(timer, &converted_due, 0, NULL, NULL, FALSE) == 0) {
        THROW_WIN32(SetWaitableTimer);
    }
}

template <typename T, typename U>
void reset_periodic_timer(HANDLE timer, LONG due, std::chrono::duration<T, U> period) {
    LARGE_INTEGER converted_due = { .QuadPart = -due };
    LONG converted_period = static_cast<LONG>(std::chrono::duration_cast<std::chrono::milliseconds>(period).count());
    if (SetWaitableTimer(timer, &converted_due, converted_period, NULL, NULL, FALSE) == 0) {
        THROW_WIN32(SetWaitableTimer);
    }
}

#pragma region Connection
Connection::Connection(struct Message_Manager *message_manager, Connection_Manager *connection_manager) :
    message_manager(message_manager),
    connection_manager(connection_manager) {
    if ((wait_objects[Receive_Event] = CreateEventW(NULL, FALSE, FALSE, NULL)) == NULL) {
        THROW_WIN32(CreateEventW);
    }
    if ((wait_objects[Stop_Event] = CreateEventW(NULL, TRUE, FALSE, NULL)) == NULL) {
        THROW_WIN32(CreateEventW);
    }
    if ((wait_objects[Interrupt_Socket_Event] = CreateEventW(NULL, TRUE, FALSE, NULL)) == NULL) {
        THROW_WIN32(CreateEventW);
    }

    if ((wait_objects[Heartbeat_Timer] = CreateWaitableTimerW(NULL, TRUE, NULL)) == NULL) {
        THROW_WIN32(CreateWaitableTimerW);
    }
    if ((wait_objects[Peer_Heartbeat_Timer] = CreateWaitableTimerW(NULL, TRUE, NULL)) == NULL) {
        THROW_WIN32(CreateWaitableTimerW);
    }
    if ((wait_objects[Request_Missing_Packets_Timer] = CreateWaitableTimerW(NULL, FALSE, NULL)) == NULL) {
        THROW_WIN32(CreateWaitableTimerW);
    }

    if ((socket = WSASocketW(HINTS.ai_family, HINTS.ai_socktype, HINTS.ai_protocol, NULL, 0, WSA_FLAG_OVERLAPPED)) == INVALID_SOCKET) {
        THROW_WSA(WSASocketW);
    }
}

void Connection::cleanup() {
    close_handle(wait_objects[Receive_Event]);
    close_handle(wait_objects[Stop_Event]);
    close_handle(wait_objects[Interrupt_Socket_Event]);
    close_handle(wait_objects[Heartbeat_Timer]);
    close_handle(wait_objects[Peer_Heartbeat_Timer]);
    close_handle(wait_objects[Request_Missing_Packets_Timer]);

    if ((socket != INVALID_SOCKET) && (closesocket(socket) == 0)) {
        socket = INVALID_SOCKET;
    } else {
        THROW_WSA(closesocket);
    }
}

Connection::~Connection() {
    cleanup();
}

void Connection::on_connected() {
    status_ = Status::Connected;

    std::println("Connected to {} (MTU: {} bytes)", sockaddr_in_to_string(remote_address), mtu);

    reset_timer(wait_objects[Heartbeat_Timer], HEARTBEAT_PERIOD);
    reset_periodic_timer(wait_objects[Request_Missing_Packets_Timer], REQUEST_MISSING_PACKETS_DUE, REQUEST_MISSING_PACKETS_PERIOD);

    if (SetEvent(wait_objects[Interrupt_Socket_Event]) == 0) {
        THROW_WIN32(SetEvent);
    }

    message_manager->on_connect(mtu);
}

void Connection::connect(sockaddr_in peer_address_, uint16_t mtu_) {
    if (!connection_manager->reset_connection_cooldown()) {
        std::println("Not connecting to {} because of connection cooldown", sockaddr_in_to_string(peer_address_));
        return;
    }

    remote_address = peer_address_;
    mtu = mtu_;

    if (WSAConnect(socket, reinterpret_cast<sockaddr *>(&remote_address), sizeof(remote_address), NULL, NULL, NULL, NULL) == SOCKET_ERROR) {
        THROW_WSA(WSAConnect);
    }

    std::vector<std::byte> buffer(sizeof(Broadcast));
    Broadcast broadcast;
    broadcast.mtu = mtu;
    broadcast.port = ntohs(local_address.sin_port);
    Writer writer(buffer);
    writer.put(&broadcast, sizeof(broadcast));
    send(buffer);

    on_connected();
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
        THROW_WIN32(::connect);
    }

    status_ = Status::Listening;

    if (CancelWaitableTimer(wait_objects[Heartbeat_Timer]) == 0) {
        THROW_WIN32(CancelWaitableTimer);
    }
    if (CancelWaitableTimer(wait_objects[Request_Missing_Packets_Timer]) == 0) {
        THROW_WIN32(CancelWaitableTimer);
    }
}

void Connection::bind(uint16_t mtu_) {
    mtu = mtu_;
    local_address = {};
    local_address.sin_family = AF_INET;
    local_address.sin_addr.S_un.S_addr = INADDR_ANY;

    if (::bind(socket, reinterpret_cast<sockaddr *>(&local_address), sizeof(local_address)) == SOCKET_ERROR) {
        THROW_WSA(bind);
    }

    socklen_t address_length = sizeof(local_address);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&local_address), &address_length) == SOCKET_ERROR) {
        THROW_WSA(getsockname);
    }

    std::println("Bound connection socket to {}", sockaddr_in_to_string(local_address));

    status_ = Status::Listening;

    thread = std::thread(&Connection::thread_function, this);
}

void Connection::send(std::span<const std::byte> payload) {
    reset_timer(wait_objects[Heartbeat_Timer], HEARTBEAT_PERIOD);

    Send_Resources resources(payload);
    if (WSASend(socket, &resources.wsabuf, 1, &resources.bytes_sent, 0, NULL, NULL) != 0) {
        THROW_WSA(WSASend);
    }
}

Connection::Status Connection::status() {
    std::scoped_lock lock(mutex);
    return status_;
}

uint16_t Connection::local_port() {
    std::scoped_lock lock(mutex);

    if (status_ == Status::Unbound) {
        throw std::runtime_error("Can't get the local port of an unbound socket");
    }

    return local_address.sin_port;
}

void Connection::send_heartbeat() {
    std::println("Sending heartbeat");
    std::vector<std::byte> packet(sizeof(uint64_t)); // TODO: Don't allocate every time.
    std::ranges::fill(packet, std::byte(-1));
    send(packet);
}

void Connection::stop() {
    if (status_ != Status::Unbound) {
        if (SetEvent(wait_objects[Stop_Event]) == 0) {
            THROW_WIN32(SetEvent);
        }

        std::unique_lock lock(mutex);
        cv.wait(lock, [this]() { return status_ == Status::Unbound; });

        if (thread.joinable()) {
            thread.join();
        }
    }
}

void Connection::handle_receive(Receive_From_Resources &resources) {
    if (resources.buffer.size() == sizeof(uint64_t)) {
        if (std::ranges::all_of(resources.buffer, [](std::byte value) { return value == std::byte(-1); })) {
            std::println("Heartbeat received");
        } else {
            throw std::runtime_error("Expected an 8-byte heartbeat but values did not match");
        }
    } else {
        message_manager->receive(resources.buffer);
    }
}

void Connection::handle_receive_from(Receive_From_Resources &resources) {
    if (!connection_manager->reset_connection_cooldown()) {
        std::println("Not connecting to {} because of connection cooldown", sockaddr_in_to_string(resources.from));
        return;
    }

    if (resources.bytes_received != sizeof(Broadcast)) {
        throw std::runtime_error(std::format("Expected {} bytes while unconnected but got {}", sizeof(Broadcast), resources.bytes_received));
    }

    Reader reader(resources.buffer);
    Broadcast broadcast;
    reader.get(&broadcast, sizeof(broadcast));

    remote_address = resources.from; // The packet will be from 'socket 2' so it will already have the portl.

    if (WSAConnect(socket, reinterpret_cast<sockaddr *>(&remote_address), sizeof(remote_address), NULL, NULL, NULL, NULL) == SOCKET_ERROR) {
        THROW_WSA(WSAConnect);
    }

    on_connected();
}

void Connection::prime_recv(Receive_From_Resources &resources) {
    int receive_result = 0;
    while (true) {
        if ((receive_result = WSARecv(socket, &resources.wsabuf, 1, &resources.bytes_received, &resources.flags, &resources.overlapped, NULL)) == 0) {
            reset_timer(wait_objects[Peer_Heartbeat_Timer], TIMEOUT_PERIOD);

            resources.buffer.resize(resources.bytes_received);
            handle_receive(resources);
            resources.reset();
        } else if (receive_result == SOCKET_ERROR) {
            int error_code = WSAGetLastError();
            if (error_code == WSA_IO_PENDING) {
                break;
            } else {
                THROW_WSA_CODE(WSARecvFrom, error_code);
            }
        }
    }
}

void Connection::prime_recvfrom(Receive_From_Resources &resources) {
    int receive_result = 0;
    while (true) {
        if ((receive_result = WSARecvFrom(socket, &resources.wsabuf, 1, &resources.bytes_received, &resources.flags, reinterpret_cast<sockaddr *>(&resources.from), &resources.from_len, &resources.overlapped, NULL)) == 0) {
            reset_timer(wait_objects[Peer_Heartbeat_Timer], TIMEOUT_PERIOD);
            resources.buffer.resize(resources.bytes_received);

            handle_receive_from(resources);

            resources.reset();
            break;
        } else if (receive_result == SOCKET_ERROR) {
            int error_code = WSAGetLastError();
            if (error_code == WSA_IO_PENDING) {
                break;
            } else {
                THROW_WSA_CODE(WSARecvFrom, error_code);
            }
        }
    }
}

void Connection::thread_function() {
    assert(status_ == Status::Listening);
    Receive_From_Resources resources(mtu, wait_objects[Receive_Event]);
    prime_recvfrom(resources);
    while (true) {
        DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), wait_objects.data(), FALSE, INFINITE);
        bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
        if (!wait_succeeded) {
            THROW_WIN32(WaitForMultipleObjects);
        }

        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        switch (wait_index) {
        case Receive_Event: {
            if (WSAGetOverlappedResult(socket, &resources.overlapped, &resources.bytes_received, FALSE, &resources.flags) == TRUE) {
                reset_timer(wait_objects[Peer_Heartbeat_Timer], TIMEOUT_PERIOD);
                resources.buffer.resize(resources.bytes_received);

                if (status_ == Status::Listening) {
                    handle_receive_from(resources);
                } else if (status_ == Status::Connected) {
                    handle_receive(resources);
                } else {
                    throw std::runtime_error("Unexpected status");
                }

                resources.reset();

                prime_recv(resources);
            } else {
                THROW_WSA(WSAGetOverlappedResult);
            }
            break;
        }
        case Stop_Event:
            goto STOP_RECEIVED;
        case Interrupt_Socket_Event: {
            std::println("Listening interrupted; assuming now connected and switching to waiting for a connect result");

            if (ResetEvent(wait_objects[Interrupt_Socket_Event]) == 0) {
                THROW_WIN32(ResetEvent);
            }

            assert(status_ == Status::Connected);
            prime_recv(resources);
            break;
        }
        case Heartbeat_Timer: {
            if (status_ == Status::Connected) {
                send_heartbeat();
            } else {
                std::println("Not sending heartbeat");
            }
            break;
        }
        case Peer_Heartbeat_Timer:
            disconnect();
            break;
        case Request_Missing_Packets_Timer:
            message_manager->request_missing_packets();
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
    if (same_address(resources.from, adapter_info.unicast_address)) {
        return;
    }

    if (resources.bytes_received != sizeof(Broadcast)) {
        throw std::runtime_error(std::format("Received invalid number of bytes on broadcast socket: {}", resources.bytes_received));
    }

    if (resources.from_len != sizeof(sockaddr_in)) {
        throw std::runtime_error("Received non-IPv4 packet on broadcast socket");
    }

    sockaddr_in peer_address = {};
    std::memcpy(&peer_address, &resources.from, sizeof(sockaddr_in));
    std::string peer_address_string = sockaddr_in_to_string(peer_address);

    Reader reader({ resources.buffer.begin(), resources.bytes_received });
    Broadcast broadcast;
    reader.get(&broadcast, sizeof(broadcast));

    if (adapter_info.unicast_address > peer_address) {
        sockaddr_in peer_application_address = peer_address;
        peer_application_address.sin_port = htons(broadcast.port);
        connection.connect(peer_application_address, std::min(static_cast<uint16_t>(adapter_info.mtu), broadcast.mtu));
    } else {
        std::println("Received broadcast from peer {} advising to use port {}, but peer's address is higher than this node {}", peer_address_string, broadcast.port, sockaddr_in_to_string(adapter_info.unicast_address));
    }

    resources.reset();
}

void Connection_Manager::thread_function() {
    Receive_From_Resources resources(adapter_info.mtu, received_event);

    auto prime_receive = [this](Receive_From_Resources &resources) {
        int receive_result = 0;
        while (true) {
            if ((receive_result = WSARecvFrom(socket, &resources.wsabuf, 1, &resources.bytes_received, &resources.flags, reinterpret_cast<sockaddr *>(&resources.from), &resources.from_len, &resources.overlapped, NULL)) == 0) {
                handle_receive(resources);
            } else if (receive_result == SOCKET_ERROR) {
                int error_code = WSAGetLastError();
                if (error_code == WSA_IO_PENDING) {
                    break;
                } else {
                    THROW_WSA_CODE(WSARecvFrom, error_code);
                }
            }
        }
    };

    std::array<HANDLE, 3> wait_objects = {
        received_event,
        broadcast_timer,
        stop_event,
    };

    prime_receive(resources);

    while (true) {
        DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), wait_objects.data(), FALSE, INFINITE);
        bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
        if (!wait_succeeded) {
            THROW_WIN32(WaitForMultipleObjects);
        }

        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        HANDLE wait_object = wait_objects[wait_index];
        if (wait_object == received_event) {
            if (WSAGetOverlappedResult(socket, &resources.overlapped, &resources.bytes_received, FALSE, &resources.flags) == TRUE) {
                handle_receive(resources);
                prime_receive(resources);
                continue;
            } else {
                THROW_WSA(WSAGetOverlappedResult);
            }
        } else if (wait_object == broadcast_timer) {
            if (connection.status() == Connection::Status::Connected) {
                continue;
            }

            std::vector<std::byte> buffer(sizeof(Broadcast));
            Writer writer(buffer);
            Broadcast broadcast;
            broadcast.mtu = static_cast<uint16_t>(adapter_info.mtu);
            broadcast.port = ntohs(connection.local_port());
            writer.put(&broadcast, sizeof(broadcast));

            send(buffer);
        } else if (wait_object == stop_event) {
            break;
        } else {
            throw "Unhandled wait result";
        }
    }
}

bool Connection_Manager::reset_connection_cooldown() {
    DWORD wait_result = WaitForSingleObject(connection_cooldown_timer, 0);
    if (wait_result != WAIT_OBJECT_0) {
        if (wait_result == WAIT_TIMEOUT) {
            return false;
        } else {
            THROW_WIN32(WaitForSingleObject);
        }
    }

    FILETIME filetime = {};
    GetSystemTimeAsFileTime(&filetime);
    LARGE_INTEGER filetime_large_integer;
    filetime_large_integer.HighPart = filetime.dwHighDateTime;
    filetime_large_integer.LowPart = filetime.dwLowDateTime;
    filetime_large_integer.QuadPart += CONNECTION_COOLDOWN;
    if (SetWaitableTimer(connection_cooldown_timer, &filetime_large_integer, 0, NULL, NULL, FALSE) == 0) {
        THROW_WIN32(SetWaitableTimer);
    }

    return true;
}

Connection_Manager::Connection_Manager(Message_Manager *message_manager) :
    message_manager(message_manager),
    connection(message_manager, this) {
    try {
        if ((socket = WSASocketW(HINTS.ai_family, HINTS.ai_socktype, HINTS.ai_protocol, NULL, 0, WSA_FLAG_OVERLAPPED)) == INVALID_SOCKET) {
            THROW_WSA(WSASocketW);
        }

        BOOL broadcast_option = TRUE;
        if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char *>(&broadcast_option), sizeof(broadcast_option)) == SOCKET_ERROR) {
            THROW_WSA(setsockopt);
        }

        if ((received_event = CreateEventW(NULL, TRUE, FALSE, NULL)) == NULL) {
            THROW_WIN32(CreateEventW);
        }

        if ((connection_cooldown_timer = CreateWaitableTimerW(NULL, TRUE, NULL)) == NULL) {
            THROW_WIN32(CreateWaitableTimerW);
        }
        if ((broadcast_timer = CreateWaitableTimerW(NULL, FALSE, NULL)) == NULL) {
            THROW_WIN32(CreateWaitableTimerW);
        }

        {
            LARGE_INTEGER now = {};
            now.QuadPart = -1; // Signal now.
            if (SetWaitableTimer(connection_cooldown_timer, &now, 0, NULL, NULL, FALSE) == 0) {
                THROW_WIN32(SetWaitableTimer);
            }
        }
        if (SetWaitableTimer(broadcast_timer, &DUE_TIME, BROADCAST_TIMER_PERIOD, NULL, NULL, FALSE) == 0) {
            THROW_WIN32(SetWaitableTimer);
        }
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
    if (thread.joinable()) {
        thread.join();
    }

    close_handle(connection_cooldown_timer);
    close_handle(broadcast_timer);
    close_handle(received_event);

    if (socket != INVALID_SOCKET) {
        closesocket(socket);
        socket = INVALID_SOCKET;
    }

    port = UINT16_MAX;
    stop_event = NULL;
}

void Connection_Manager::connect(std::string_view port_, HANDLE stop_event_) {
    port = static_cast<uint16_t>(std::atoi(port_.data()));
    stop_event = stop_event_;

    std::vector<Adapter_Info> adapter_infos = get_adapter_infos();
    adapter_info = adapter_infos.front();
    adapter_info.broadcast_address.sin_port = htons(port);

    if (::connect(socket, reinterpret_cast<sockaddr *>(&adapter_info.broadcast_address), sizeof(adapter_info.broadcast_address)) == SOCKET_ERROR) {
        THROW_WSA(bind);
    }

    std::println("Connection manager is connected to {}", sockaddr_in_to_string(adapter_info.broadcast_address));

    connection.bind(static_cast<uint16_t>(adapter_info.mtu));

    thread = std::thread(&Connection_Manager::thread_function, this);
}

void Connection_Manager::send(std::span<const std::byte> packet_buffer) {
    Send_Resources send_resources(packet_buffer);

    std::println("Connection_Manager::send: Sending {} bytes", send_resources.wsabuf.len);

    if (WSASendTo(socket, &send_resources.wsabuf, 1, &send_resources.bytes_sent, 0, reinterpret_cast<sockaddr *>(&adapter_info.broadcast_address), sizeof(adapter_info.broadcast_address), NULL, NULL) != 0) {
        THROW_WSA(WSASend);
    }
}
#pragma endregion