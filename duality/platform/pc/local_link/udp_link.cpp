#include "duality/platform/pc/local_link/udp_link.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

constexpr uint16_t FIRST_HOST_PORT = 47810;
constexpr int HOST_PORTS = 16; // games hosting at once on this PC
constexpr int FORGET_UPDATES = 60; // a host silent this long has closed
constexpr int REPEAT_UPDATES = 15; // a search or a join is asked again every quarter of a second

// A message: "DLOC", the game's id (4, little-endian), kind, player, then the kind's payload.
constexpr uint8_t MAGIC[4] = {'D', 'L', 'O', 'C'};
constexpr int HEADER_BYTES = 10;
constexpr int MAX_MESSAGE_BYTES = HEADER_BYTES + UdpLink::MAX_PACKET_BYTES;

enum Kind : uint8_t
{
    FindHosts,
    HostHere, // payload: players, most players, the name
    Join,
    Accepted, // player: the client's number
    Refused,
    Leave,
    Data
};

int openLinks = 0;

bool startSockets()
{
#ifdef _WIN32
    static const bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
#else
    return true;
#endif
}

void closeSocket(intptr_t id)
{
#ifdef _WIN32
    closesocket(SOCKET(id));
#else
    ::close(int(id));
#endif
}

bool setNonBlocking(intptr_t id)
{
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(SOCKET(id), FIONBIO, &on) == 0;
#else
    return fcntl(int(id), F_SETFL, fcntl(int(id), F_GETFL, 0) | O_NONBLOCK) == 0;
#endif
}

// After a failed recvfrom: whether another call may still find a packet. Windows reports a packet we
// sent to a port nobody has open as an error of the next receive.
bool receiveMayGoOn()
{
#ifdef _WIN32
    const int error = WSAGetLastError();
    return error == WSAECONNRESET || error == WSAEMSGSIZE;
#else
    return false;
#endif
}

sockaddr_in loopback(uint16_t port)
{
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return address;
}

} // namespace

bool UdpLink::anyOpen() { return openLinks > 0; }

bool UdpLink::open(uint16_t port)
{
    if (!startSockets())
        return false;
#ifdef _WIN32
    const SOCKET id = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (id == INVALID_SOCKET)
        return false;
#else
    const int id = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (id < 0)
        return false;
#endif
    const sockaddr_in address = loopback(port);
    if (::bind(id, reinterpret_cast<const sockaddr *>(&address), sizeof address) != 0 || !setNonBlocking(intptr_t(id)))
    {
        closeSocket(intptr_t(id));
        return false;
    }
    socket_ = intptr_t(id);
    openLinks++;
    return true;
}

bool UdpLink::host(const char *name, int maxPlayers, uint32_t gameId)
{
    close();
    for (int i = 0; i < HOST_PORTS && socket_ == -1; i++)
        open(uint16_t(FIRST_HOST_PORT + i));
    if (socket_ == -1)
        return false;
    state_ = State::Hosting;
    gameId_ = gameId;
    std::snprintf(name_, sizeof name_, "%s", name);
    maxPlayers_ = std::clamp(maxPlayers, 1, MAX_PLAYERS);
    connected_ = 1;
    return true;
}

bool UdpLink::search(uint32_t gameId)
{
    close();
    if (!open(0))
        return false;
    state_ = State::Searching;
    gameId_ = gameId;
    return true;
}

bool UdpLink::join(const FoundHost &found)
{
    if (state_ != State::Searching && state_ != State::Refused)
        return false;
    state_ = State::Joining;
    ports_[0] = found.address;
    updatesUntilRepeat_ = 0;
    return true;
}

void UdpLink::close()
{
    if (socket_ != -1)
    {
        if (state_ == State::Hosting)
        {
            for (int player = 1; player < MAX_PLAYERS; player++)
                if (connected_ >> player & 1)
                    sendDatagram(ports_[player], Leave, 0, nullptr, 0);
        }
        else if (state_ == State::Joined || state_ == State::Joining)
            sendDatagram(ports_[0], Leave, uint8_t(localPlayer_), nullptr, 0);
        closeSocket(socket_);
        openLinks--;
    }
    socket_ = -1;
    state_ = State::Closed;
    joiningAllowed_ = true;
    localPlayer_ = 0;
    connected_ = 0;
    foundCount_ = 0;
    updatesUntilRepeat_ = 0;
}

void UdpLink::disconnect(int player)
{
    if (state_ != State::Hosting || player <= 0 || player >= MAX_PLAYERS || !(connected_ >> player & 1))
        return;
    sendDatagram(ports_[player], Leave, 0, nullptr, 0);
    connected_ &= uint16_t(~(1u << player));
}

void UdpLink::forgetSilentHosts()
{
    for (int i = foundCount_ - 1; i >= 0; i--)
        if (++foundSilence_[i] > FORGET_UPDATES)
        {
            foundCount_--;
            found_[i] = found_[foundCount_];
            foundSilence_[i] = foundSilence_[foundCount_];
        }
}

void UdpLink::addFound(uint16_t port, const uint8_t *payload, int size)
{
    int at = 0;
    while (at < foundCount_ && found_[at].address != port)
        at++;
    if (at == MAX_FOUND_HOSTS)
        return;
    if (at == foundCount_)
        foundCount_++;
    FoundHost &host = found_[at];
    host.address = port;
    host.players = payload[0];
    host.maxPlayers = payload[1];
    const int nameBytes = std::min(size - 2, MAX_NAME_BYTES);
    std::memcpy(host.name, payload + 2, size_t(nameBytes));
    host.name[nameBytes] = 0;
    foundSilence_[at] = 0;
}

void UdpLink::update()
{
    if (state_ == State::Searching)
        forgetSilentHosts();
    if ((state_ != State::Searching && state_ != State::Joining) || updatesUntilRepeat_-- > 0)
        return;
    updatesUntilRepeat_ = REPEAT_UPDATES - 1;
    if (state_ == State::Joining)
        sendDatagram(ports_[0], Join, 0, nullptr, 0);
    else
        for (int i = 0; i < HOST_PORTS; i++)
            sendDatagram(uint16_t(FIRST_HOST_PORT + i), FindHosts, 0, nullptr, 0);
}

void UdpLink::sendDatagram(uint16_t toPort, uint8_t kind, uint8_t player, const uint8_t *payload, int size)
{
    uint8_t message[MAX_MESSAGE_BYTES];
    std::memcpy(message, MAGIC, sizeof MAGIC);
    for (int i = 0; i < 4; i++)
        message[4 + i] = uint8_t(gameId_ >> (8 * i));
    message[8] = kind;
    message[9] = player;
    if (size > 0)
        std::memcpy(message + HEADER_BYTES, payload, size_t(size));
    const sockaddr_in address = loopback(toPort);
    // A failed send is a lost packet.
#ifdef _WIN32
    ::sendto(SOCKET(socket_), reinterpret_cast<const char *>(message), HEADER_BYTES + size, 0,
             reinterpret_cast<const sockaddr *>(&address), sizeof address);
#else
    (void)!::sendto(int(socket_), message, size_t(HEADER_BYTES + size), 0,
                    reinterpret_cast<const sockaddr *>(&address), sizeof address);
#endif
}

bool UdpLink::sendFrame(const uint8_t *data, int size)
{
    if (state_ != State::Hosting)
        return sendMessage(0, data, size);
    for (int player = 1; player < MAX_PLAYERS; player++)
        if (connected_ >> player & 1)
            sendMessage(player, data, size);
    return true;
}

bool UdpLink::sendMessage(int toPlayer, const uint8_t *data, int size)
{
    const bool reachable = state_ == State::Hosting ? toPlayer > 0 && toPlayer < MAX_PLAYERS
                                                    : state_ == State::Joined && toPlayer == 0;
    if (!reachable || !(connected_ >> toPlayer & 1) || size < 0 || size > MAX_PACKET_BYTES)
        return false;
    sendDatagram(ports_[toPlayer], Data, uint8_t(localPlayer_), data, size);
    return true;
}

bool UdpLink::receive(Packet &packet)
{
    while (socket_ != -1)
    {
        uint8_t message[MAX_MESSAGE_BYTES];
        sockaddr_in from{};
#ifdef _WIN32
        int fromSize = sizeof from;
        const int size = ::recvfrom(SOCKET(socket_), reinterpret_cast<char *>(message), sizeof message, 0,
                                    reinterpret_cast<sockaddr *>(&from), &fromSize);
#else
        socklen_t fromSize = sizeof from;
        const int size = int(::recvfrom(int(socket_), message, sizeof message, 0, reinterpret_cast<sockaddr *>(&from),
                                        &fromSize));
#endif
        if (size < 0)
        {
            if (receiveMayGoOn())
                continue;
            return false;
        }
        if (handle(ntohs(from.sin_port), message, size, packet))
            return true;
    }
    return false;
}

int UdpLink::playerAt(uint16_t port) const
{
    for (int player = 0; player < MAX_PLAYERS; player++)
        if (player != localPlayer_ && (connected_ >> player & 1) && ports_[player] == port)
            return player;
    return -1;
}

void UdpLink::answerJoin(uint16_t fromPort)
{
    int player = playerAt(fromPort); // already in: its answer was lost
    for (int free = 1; player < 0 && joiningAllowed_ && free < maxPlayers_; free++)
        if (!(connected_ >> free & 1))
            player = free;
    if (player < 0)
    {
        sendDatagram(fromPort, Refused, 0, nullptr, 0);
        return;
    }
    connected_ |= uint16_t(1u << player);
    ports_[player] = fromPort;
    sendDatagram(fromPort, Accepted, uint8_t(player), nullptr, 0);
}

// Acts on one message; true if it was data, now in `packet`.
bool UdpLink::handle(uint16_t fromPort, const uint8_t *message, int size, Packet &packet)
{
    if (size < HEADER_BYTES || std::memcmp(message, MAGIC, sizeof MAGIC) != 0)
        return false;
    uint32_t gameId = 0;
    for (int i = 0; i < 4; i++)
        gameId |= uint32_t(message[4 + i]) << (8 * i);
    if (gameId != gameId_)
        return false;
    const uint8_t *payload = message + HEADER_BYTES;
    const int payloadSize = size - HEADER_BYTES;
    const bool fromHost = fromPort == ports_[0];

    switch (message[8])
    {
    case FindHosts:
        if (state_ == State::Hosting && joiningAllowed_)
        {
            uint8_t answer[2 + MAX_NAME_BYTES];
            answer[0] = uint8_t(__builtin_popcount(connected_));
            answer[1] = uint8_t(maxPlayers_);
            const int nameBytes = int(std::strlen(name_));
            std::memcpy(answer + 2, name_, size_t(nameBytes));
            sendDatagram(fromPort, HostHere, 0, answer, 2 + nameBytes);
        }
        return false;
    case HostHere:
        if (state_ == State::Searching && payloadSize >= 2)
            addFound(fromPort, payload, payloadSize);
        return false;
    case Join:
        if (state_ == State::Hosting)
            answerJoin(fromPort);
        return false;
    case Accepted:
        if (state_ == State::Joining && fromHost && message[9] > 0 && message[9] < MAX_PLAYERS)
        {
            state_ = State::Joined;
            localPlayer_ = message[9];
            connected_ = uint16_t(1u | 1u << localPlayer_);
        }
        return false;
    case Refused:
        if (state_ == State::Joining && fromHost)
            state_ = State::Refused;
        return false;
    case Leave:
        if (state_ == State::Hosting)
        {
            if (const int player = playerAt(fromPort); player > 0)
                connected_ &= uint16_t(~(1u << player));
        }
        else if (state_ == State::Joined && fromHost)
        {
            state_ = State::Ended;
            connected_ = 0;
        }
        return false;
    case Data:
    {
        const int player = playerAt(fromPort);
        if (player < 0 || payloadSize > MAX_PACKET_BYTES)
            return false;
        packet.fromPlayer = player;
        packet.size = payloadSize;
        std::memcpy(packet.data, payload, size_t(payloadSize));
        return true;
    }
    default:
        return false;
    }
}
