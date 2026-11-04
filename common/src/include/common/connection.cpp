#include "connection.hpp"

#include <common/encoding/encoding.hpp>
#include <common/log/log.hpp>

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