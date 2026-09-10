#include "connection.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <linux/in.h>

#include "utility.hpp"

#include <sys/epoll.h>
#include <sys/eventfd.h>

Message::Message(int64_t message_index, int64_t other, std::span<const std::byte> payload_) :
    payload(payload_.begin(), payload_.end()),
    message_index(message_index),
    other(other) {
    assert(message_index >= 0);
    assert(payload.size() > 0);

    packet_count = (payload.size() / PAYLOAD_SIZE) + (((payload.size() % PAYLOAD_SIZE) > 0) ? 1 : 0);
    unhandled_packet_indices.resize(packet_count);
    std::iota(unhandled_packet_indices.begin(), unhandled_packet_indices.end(), 0);
}

void Connection::send_data(std::vector<const std::byte> payload) {
    int64_t message_index = get_next_message_index();
    Message message(message_index, 0, payload);

    std::scoped_lock lock(send_mutex);
    for (int64_t i = 0; i < message.packet_count; i++) {
        message.write_packet_to_buffer(i, send_buffer);

        while (true) {
            print_debug("Waiting for epoll write event");

            epoll_event event = {};
            if (epoll_wait(send_epoll, &event, 1, -1) == -1) {
                throw_linux("epoll_wait");
            }
            switch (event.data.u32) {
            case EPOLL_EVENT_SHUTDOWN:
                print_debug("Shutdown event received while writing");
                goto SHUTDOWN;
            case EPOLL_EVENT_CLIENT_WRITABLE: {
                print_debug("Client socket is writable");
                size_t bytes_written = write(client_socket, send_buffer.data(), send_buffer.size());
                if (bytes_written == -1) {
                    throw_linux("write");
                } else if (bytes_written < send_buffer.size()) {
                    throw std::runtime_error(std::format("Expected to write {} bytes but wrote {} instead", send_buffer.size(), bytes_written));
                } else if (bytes_written > send_buffer.size()) {
                    throw std::runtime_error(std::format("Unidentified return value from write: {}", bytes_written));
                }
                break;
            }
            case EPOLL_EVENT_HANDSHAKE_READABLE: {
                print_debug("Received on handshake socket");
                std::vector<std::byte> packet = read_handshake_packet();
                connect_client_socket();
                break;
            }
            default:
                throw std::runtime_error(std::format("Unexpected epoll event user data: {}", event.data.u32));
            }
        }
        if (write(client_socket, send_buffer.data(), send_buffer.size()) == -1) {

        }
    }
    SHUTDOWN:;
}

int64_t Connection::get_next_message_index() {
    int64_t message_index = next_message_index;
    next_message_index++;
    return message_index;
}

void Connection::start(std::string port_) {
    if (started) {
        throw std::runtime_error("Connection is already started");
    } else {
        started = true;
    }
    port = port_;
    thread = std::thread(&Connection::thread_function, this);
}

[[nodiscard]] std::vector<std::byte> Connection::read_client_packet() {
    std::vector<std::byte> buffer(PACKET_SIZE);
    buffer.resize(0);
    while (true) {
        int bytes_read = recv(client_socket, buffer.data() + buffer.size(), PACKET_SIZE - buffer.size(), 0);
        if (bytes_read > 0) {
            print_debug("Received %d bytes from packet for client socket", bytes_read);
            buffer.resize(buffer.size() + bytes_read);
        } else if (bytes_read == 0) {
            goto FINISHED;
        } else if (bytes_read == -1) {
            switch (errno) {
            case EAGAIN:
                goto FINISHED;
                break;
            default:
                throw_linux("recv");
            }
        }
    }

FINISHED:
    print_info("Finished reading buffer with %zu bytes for client socket", buffer.size());

    return buffer;
}

[[nodiscard]] std::vector<std::byte> Connection::read_handshake_packet() {
    socklen_t source_address_size = sizeof(client_address);
    std::vector<std::byte> buffer(PACKET_SIZE);
    buffer.resize(0);
    while (true) {
        int bytes_read = recvfrom(handshake_socket, buffer.data(), buffer.size(), 0, &client_address, &source_address_size);
        if (bytes_read > 0) {
            print_debug("Received %d bytes from packet for handshake socket", bytes_read);
            buffer.resize(buffer.size() + bytes_read);
        } else if (bytes_read == 0) {
            goto FINISHED;
        } else if (bytes_read == -1) {
            switch (errno) {
            case EAGAIN:
                goto FINISHED;
            default:
                throw_linux("recv");
            }
        }
    }

FINISHED:
    print_info("Finished reading buffer with %zu bytes for handshake socket", buffer.size());

    return buffer;
}

void Connection::receive_loop() {
    print_info("Entering receive loop");

    while (true) {
        epoll_event event = {};

        print_debug("Waiting for epoll event");
        if (epoll_wait(recv_epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            print_debug("Shutdown event received");
            break;
        case EPOLL_EVENT_CLIENT_READABLE: {
            print_debug("Received on client socket");
            std::vector<std::byte> packet = read_client_packet();
            break;
        }
        case EPOLL_EVENT_HANDSHAKE_READABLE: {
            print_debug("Received on handshake socket");
            std::vector<std::byte> packet = read_handshake_packet();
            connect_client_socket();
            break;
        }
        default:
            throw std::runtime_error(std::format("Unexpected epoll event user data: {}", event.data.u32));
        }
    }

    print_info("Receive loop finished");
}

void Connection::connect_client_socket() {
    epoll_event client_readable = { .events = EPOLLIN | EPOLLET, .data.u32 = EPOLL_EVENT_CLIENT_READABLE };

    if (client_socket != -1) {
        print_info("Closing old client socket");

        if (epoll_ctl(recv_epoll, EPOLL_CTL_DEL, client_socket, &client_readable) == -1) {
            throw_linux("epoll_ctl");
        }

        if (close(client_socket) == -1) {
            throw_linux("close");
        }

        client_socket = -1;
    }

    print_debug("Creating client socket");

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    client_socket = socket(hints.ai_family, hints.ai_socktype | SOCK_NONBLOCK, hints.ai_protocol);
    if (client_socket == -1) {
        throw_linux("socket");
    }

    {
        if (epoll_ctl(recv_epoll, EPOLL_CTL_ADD, client_socket, &client_readable) == -1) { throw_linux("epoll_ctl"); }
        epoll_event client_writable = { .events = EPOLLOUT | EPOLLET, .data.u32 = EPOLL_EVENT_CLIENT_WRITABLE };
        if (epoll_ctl(send_epoll, EPOLL_CTL_ADD, client_socket, &client_writable) == -1) { throw_linux("epoll_ctl"); }
    }

    print_debug("Connecting client socket");

    if (connect(client_socket, &client_address, sizeof(client_address)) == -1) {
        throw_linux("connect");
    }

    print_debug("Getting client socket local address");

    sockaddr_in sockname = {};
    socklen_t sockname_length = sizeof(sockname);
    if (getsockname(client_socket, reinterpret_cast<sockaddr *>(&sockname), &sockname_length) != 0) {
        throw_linux("getsockname");
    }

    if (sockname.sin_family != AF_INET) {
        throw std::runtime_error("Expected IPv4 address");
    }

    std::vector<char> sockname_string(INET_ADDRSTRLEN);
    if (inet_ntop(hints.ai_family, &sockname.sin_addr, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == NULL) {
        throw_linux("inet_ntop");
    }

    uint16_t local_port = ntohs(sockname.sin_port);
    print_debug("Client socket local address is %s:%hu; sending port to client", sockname_string.data(), local_port);

    if (sendto(handshake_socket, &local_port, sizeof(local_port), 0, &client_address, sizeof(client_address)) == -1) {
        throw_linux("send");
    }
}

void Connection::thread_function() {
    print_info("Network thread started; creating handshake socket");

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    hints.ai_flags = AI_PASSIVE;
    handshake_socket = socket(hints.ai_family, hints.ai_socktype | SOCK_NONBLOCK, hints.ai_protocol);
    if (handshake_socket == -1) {
        throw_linux("socket");
    }

    print_debug("Getting address info");

    addrinfo *address_info = nullptr;
    if (getaddrinfo(nullptr, port.c_str(), &hints, &address_info) != 0) {
        throw_linux("getaddrinfo");
    }

    print_debug("Binding socket");

    sockaddr_in address = {};
    std::memcpy(&address, address_info->ai_addr, sizeof(sockaddr_in));
    if (bind(handshake_socket, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == -1) {
        throw_linux("bind");
    }

    epoll_event shutdown_event = { .data.u32 = EPOLL_EVENT_SHUTDOWN };
    if (epoll_ctl(send_epoll, EPOLL_CTL_ADD, shutdown_eventfd, &shutdown_event) == -1) { throw_linux("epoll_ctl"); }
    {
        epoll_event handshake_readable = { .events = EPOLLIN | EPOLLET, .data.u32 = EPOLL_EVENT_HANDSHAKE_READABLE };
        if (epoll_ctl(recv_epoll, EPOLL_CTL_ADD, shutdown_eventfd, &shutdown_event) == -1) { throw_linux("epoll_ctl"); }
        if (epoll_ctl(recv_epoll, EPOLL_CTL_ADD, handshake_socket, &handshake_readable) == -1) { throw_linux("epoll_ctl"); }
    }

    receive_loop();
}

void Connection::stop() {
    if (thread.joinable()) {
        thread.join();
    }
}

Connection::Connection() {
    try {
        if ((shutdown_eventfd = eventfd(0, 0)) == -1) {
            throw_linux("eventfd");
        }
        if ((recv_epoll = epoll_create1(0)) == -1) {
            throw_linux("epoll_create");
        }
        if ((send_epoll = epoll_create1(0)) == -1) {
            throw_linux("epoll_create");
        }
    } catch (std::exception e) {
        cleanup();
        throw;
    }
}

void Connection::cleanup() noexcept {
    if (shutdown_eventfd != -1) {
        close(shutdown_eventfd);
        shutdown_eventfd = -1;
    }
    if (recv_epoll != -1) {
        close(recv_epoll);
        recv_epoll = -1;
    }
    if (send_epoll != -1) {
        close(send_epoll);
        send_epoll = -1;
    }
}

Connection::~Connection() {
    cleanup();
}