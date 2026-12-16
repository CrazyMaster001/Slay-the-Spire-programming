#include "CoopNet.h"

// 平台相关的头文件和初始化：
//   Windows 需要 winsock2.h + ws2tcpip.h，并链接 ws2_32.lib；
//   其他平台用 POSIX 的 socket / netdb / unistd。
#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  include <iphlpapi.h>
#  pragma comment(lib, "iphlpapi.lib")
// 让 MSVC 自动链接 Winsock 库，省去改工程文件的麻烦。
#  pragma comment(lib, "ws2_32.lib")
using NativeSocket = SOCKET;
#else
#  include <arpa/inet.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <ifaddrs.h>
#  include <net/if.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
using NativeSocket = int;
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace coop {
namespace {

// 把统一句柄转成系统原生句柄。
NativeSocket toNative(SocketHandle handle) {
    return static_cast<NativeSocket>(handle);
}

// 关闭一个原生句柄。
// Windows 用 closesocket，POSIX 用 close，不能混用。
void closeNative(SocketHandle handle) {
    if (handle == static_cast<SocketHandle>(-1)) return;
#if defined(_WIN32)
    closesocket(toNative(handle));
#else
    ::close(toNative(handle));
#endif
}

// 把套接字设为非阻塞。
// Windows 用 ioctlsocket(FIONBIO)，POSIX 用 fcntl(O_NONBLOCK)。
bool setNonBlocking(SocketHandle handle) {
#if defined(_WIN32)
    u_long mode = 1;
    return ioctlsocket(toNative(handle), FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(toNative(handle), F_GETFL, 0);
    if (flags < 0) return false;
    return fcntl(toNative(handle), F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

// Windows 的 errno 需要通过 WSAGetLastError 获取。
int lastSocketError() {
#if defined(_WIN32)
    return WSAGetLastError();
#else
    return errno;
#endif
}

// "暂时没有数据/暂时无法继续"这类错误不是真正的故障，
// 调用方应该过一会儿再试。
bool isWouldBlock(int error) {
#if defined(_WIN32)
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
#else
    return error == EWOULDBLOCK || error == EAGAIN || error == EINPROGRESS;
#endif
}

}  // namespace

bool initNetwork() {
#if defined(_WIN32)
    // WSAStartup 必须在任何 socket 调用之前执行，且每个进程只做一次。
    static bool started = false;
    if (started) return true;
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
    started = true;
    return true;
#else
    // POSIX 平台不需要额外初始化。
    return true;
#endif
}

void shutdownNetwork() {
#if defined(_WIN32)
    WSACleanup();
#endif
}

namespace {
struct LanInterface {
    std::uint32_t ip;
    std::uint32_t mask;
    bool preferred;
};

std::string ipText(std::uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) +
           "." + std::to_string((ip >> 8) & 255) + "." + std::to_string(ip & 255);
}

std::vector<LanInterface> interfaces() {
    std::vector<LanInterface> result;
    auto add = [&](const sockaddr* address, std::uint32_t mask, bool preferred) {
        if (!address || address->sa_family != AF_INET) return;
        const auto ip = ntohl(reinterpret_cast<const sockaddr_in*>(address)->sin_addr.s_addr);
        if (!ip || (ip >> 24) == 127 || (ip >> 24) >= 224) return;
        // 自动分配的链路本地地址排在正常地址之后。
        result.push_back({static_cast<std::uint32_t>(ip), mask,
                          preferred && (ip >> 16) != 0xa9fe});
    };
#if defined(_WIN32)
    ULONG bytes = 15000;
    std::vector<unsigned char> buffer(bytes);
    IP_ADAPTER_ADDRESSES* adapters = nullptr;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for (int retry = 0; retry < 3 && rc == ERROR_BUFFER_OVERFLOW; ++retry) {
        buffer.resize(bytes);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, adapters, &bytes);
    }
    if (rc != NO_ERROR) return {};
    for (auto a = adapters; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK ||
            a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP) continue;
        for (auto u = a->FirstUnicastAddress; u; u = u->Next) {
            const unsigned prefix = u->OnLinkPrefixLength;
            if (!prefix || prefix > 32) continue;
            add(u->Address.lpSockaddr, 0xffffffffu << (32 - prefix),
                a->FirstGatewayAddress != nullptr);
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return {};
    for (auto a = list; a; a = a->ifa_next) {
        const auto flags = a->ifa_flags;
        if (!(flags & IFF_UP) || !(flags & IFF_RUNNING) || !(flags & IFF_BROADCAST) ||
            (flags & (IFF_LOOPBACK | IFF_POINTOPOINT)) || !a->ifa_addr ||
            a->ifa_addr->sa_family != AF_INET || !a->ifa_netmask) continue;
        const std::string name = a->ifa_name;
        const bool physical = name.find("en") == 0 || name.find("eth") == 0 ||
                              name.find("wl") == 0;
        const auto mask = reinterpret_cast<const sockaddr_in*>(a->ifa_netmask);
        add(a->ifa_addr, ntohl(mask->sin_addr.s_addr), physical);
    }
    freeifaddrs(list);
#endif
    std::stable_partition(result.begin(), result.end(),
                          [](const LanInterface& net) { return net.preferred; });
    return result;
}

void sendDatagram(SocketHandle fd, const sockaddr_in& target, const std::string& text) {
    ::sendto(toNative(fd), text.data(), static_cast<int>(text.size()), 0,
             reinterpret_cast<const sockaddr*>(&target), sizeof(target));
}

// 每帧限制收包次数，避免大量无关数据卡住主循环。
template<class OnMatch>
void receiveMatches(SocketHandle fd, const std::string& expected, OnMatch match) {
    if (fd == -1) return;
    for (int i = 0; i < 16; ++i) {
        sockaddr_in source{};
#if defined(_WIN32)
        int size = sizeof(source);
#else
        socklen_t size = sizeof(source);
#endif
        char bytes[64];
        const auto n = ::recvfrom(toNative(fd), bytes, sizeof(bytes), 0,
                                  reinterpret_cast<sockaddr*>(&source), &size);
        if (n < 0) break;
        if (static_cast<std::size_t>(n) == expected.size() &&
            std::memcmp(bytes, expected.data(), expected.size()) == 0 && match(source)) break;
    }
}
}  // namespace

std::vector<std::string> localAddresses() {
    std::vector<std::string> result;
    for (const auto& net : interfaces()) {
        const auto text = ipText(net.ip);
        if (std::find(result.begin(), result.end(), text) == result.end()) result.push_back(text);
    }
    return result;
}

std::string localAddress() {
    const auto addresses = localAddresses();
    return addresses.empty() ? std::string() : addresses.front();
}

bool validIPv4(const std::string& address) {
    if (address.empty() || address.size() > 15 ||
        address.find_first_not_of("0123456789.") != std::string::npos) return false;
    in_addr ip{};
    if (::inet_pton(AF_INET, address.c_str(), &ip) != 1) return false;
    const auto first = ntohl(ip.s_addr) >> 24;
    return first > 0 && first < 224;
}

bool validRoomCode(const std::string& code) {
    return code.size() == 6 && code.find_first_not_of("0123456789") == std::string::npos;
}

bool RoomDiscovery::open(std::uint16_t port, bool hosting) {
    close();
    port_ = port;
    fd_ = static_cast<SocketHandle>(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (fd_ == -1) return false;
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(hosting ? port : 0);
    int enable = 1;
    if (!setNonBlocking(fd_) ||
        (!hosting && ::setsockopt(toNative(fd_), SOL_SOCKET, SO_BROADCAST,
                                  reinterpret_cast<const char*>(&enable), sizeof(enable)) != 0) ||
        ::bind(toNative(fd_), reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
        close();
        return false;
    }
    return true;
}

void RoomDiscovery::close() {
    closeNative(fd_);
    fd_ = -1;
}

void RoomDiscovery::search(const std::string& code, bool localOnly) {
    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(port_);
    const std::string query = "EMBER1 FIND " + code;
    target.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendDatagram(fd_, target, query);
    if (localOnly) return;
    // 按实际网卡的子网掩码广播，不假定网络是 192.168.x.x 或 /24。
    for (const auto& net : interfaces()) {
        if (net.mask == 0 || ~net.mask < 3u) continue;
        target.sin_addr.s_addr = htonl(net.ip | ~net.mask);
        sendDatagram(fd_, target, query);
    }
}

void RoomDiscovery::respond(const std::string& code) {
    receiveMatches(fd_, "EMBER1 FIND " + code, [&](const sockaddr_in& source) {
        sendDatagram(fd_, source, "EMBER1 ROOM " + code);
        return false;
    });
}

std::string RoomDiscovery::findHost(const std::string& code) {
    std::string host;
    receiveMatches(fd_, "EMBER1 ROOM " + code, [&](const sockaddr_in& source) {
        if (ntohs(source.sin_port) != port_) return false;
        host = ipText(ntohl(source.sin_addr.s_addr));
        return true;
    });
    return host;
}

TcpSocket::~TcpSocket() {
    close();
}

TcpSocket::TcpSocket(TcpSocket&& other) noexcept
    : fd_(other.fd_), connecting_(other.connecting_) {
    // 句柄所有权转交之后，源对象必须变回无效状态，
    // 否则两个对象析构时会把同一个句柄关两次。
    other.fd_ = kInvalidHandle;
    other.connecting_ = false;
}

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        connecting_ = other.connecting_;
        other.fd_ = kInvalidHandle;
        other.connecting_ = false;
    }
    return *this;
}

bool TcpSocket::listenOn(std::uint16_t port) {
    close();

    const SocketHandle handle = static_cast<SocketHandle>(
        ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (handle == kInvalidHandle) return false;

    // 允许端口复用：游戏反复创建房间时，上一次的连接可能还停留在
    // TIME_WAIT 状态，没有这个选项会绑定失败。
    int reuse = 1;
    setsockopt(toNative(handle), SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (::bind(toNative(handle), reinterpret_cast<sockaddr*>(&address),
               sizeof(address)) != 0) {
        closeNative(handle);
        return false;
    }

    // 监听队列长度 1 就够：本游戏一局只需要一位客人。
    if (::listen(toNative(handle), 1) != 0) {
        closeNative(handle);
        return false;
    }

    if (!setNonBlocking(handle)) {
        closeNative(handle);
        return false;
    }

    fd_ = handle;
    return true;
}

TcpSocket TcpSocket::accept() {
    TcpSocket result;
    if (!valid()) return result;

    sockaddr_in peer{};
#if defined(_WIN32)
    int length = sizeof(peer);
#else
    socklen_t length = sizeof(peer);
#endif

    const SocketHandle handle = static_cast<SocketHandle>(
        ::accept(toNative(fd_), reinterpret_cast<sockaddr*>(&peer), &length));

    // 监听套接字是非阻塞的，没有新连接时 accept 会失败并返回 would-block。
    // 这不是错误，直接返回无效套接字即可。
    if (handle == kInvalidHandle) return result;

    if (!setNonBlocking(handle)) {
        closeNative(handle);
        return result;
    }

    result.fd_ = handle;
    return result;
}

bool TcpSocket::connectTo(const std::string& host, std::uint16_t port) {
    close();

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    const std::string portText = std::to_string(port);
    if (getaddrinfo(host.c_str(), portText.c_str(), &hints, &result) != 0 ||
        result == nullptr) {
        return false;
    }

    const SocketHandle handle = static_cast<SocketHandle>(
        ::socket(result->ai_family, result->ai_socktype, result->ai_protocol));
    if (handle == kInvalidHandle) {
        freeaddrinfo(result);
        return false;
    }

    if (!setNonBlocking(handle)) {
        closeNative(handle);
        freeaddrinfo(result);
        return false;
    }

    const int rc = ::connect(toNative(handle), result->ai_addr,
                             static_cast<int>(result->ai_addrlen));
    freeaddrinfo(result);

    if (rc == 0) {
        // 局域网内极少数情况下会立刻连上。
        fd_ = handle;
        connecting_ = false;
        return true;
    }

    // 非阻塞 connect 返回"进行中"是正常的，之后用 hasConnected() 查询结果。
    const int error = lastSocketError();
#if defined(_WIN32)
    const bool inProgress = (error == WSAEWOULDBLOCK);
#else
    const bool inProgress = (error == EINPROGRESS);
#endif
    if (!inProgress) {
        closeNative(handle);
        return false;
    }

    fd_ = handle;
    connecting_ = true;
    return true;
}

bool TcpSocket::hasConnected() {
    if (!valid()) return false;
    if (!connecting_) return true;

    // 用 select 的"可写"事件判断连接是否完成：
    // 可写意味着握手结束，再用 SO_ERROR 确认没有失败。
    fd_set writeSet;
    FD_ZERO(&writeSet);
    FD_SET(toNative(fd_), &writeSet);

    timeval timeout{};
    timeout.tv_sec = 0;
    timeout.tv_usec = 0;

    const int ready = ::select(static_cast<int>(fd_) + 1, nullptr, &writeSet,
                               nullptr, &timeout);
    if (ready <= 0) return false;  // 还没连上，或 select 出错

    int error = 0;
#if defined(_WIN32)
    int length = sizeof(error);
    getsockopt(toNative(fd_), SOL_SOCKET, SO_ERROR,
               reinterpret_cast<char*>(&error), &length);
#else
    socklen_t length = sizeof(error);
    getsockopt(toNative(fd_), SOL_SOCKET, SO_ERROR, &error, &length);
#endif

    if (error != 0) {
        // 连接被拒绝（例如对方没开房间），关闭套接字，
        // 调用方看到 valid() 为 false 就知道要退回房间界面。
        close();
        return false;
    }

    connecting_ = false;
    return true;
}

int TcpSocket::sendBytes(const void* data, int size) {
    if (!valid() || data == nullptr || size <= 0) return 0;

#if defined(_WIN32)
    const int written = ::send(toNative(fd_),
                               static_cast<const char*>(data), size, 0);
#else
    // MSG_NOSIGNAL 防止对方断开时进程收到 SIGPIPE 而直接退出。
    const int written = static_cast<int>(
        ::send(toNative(fd_), data, static_cast<std::size_t>(size), MSG_NOSIGNAL));
#endif

    if (written < 0) {
        const int error = lastSocketError();
        if (isWouldBlock(error)) return 0;  // 发送缓冲区满，稍后重试
        return -1;
    }
    return written;
}

int TcpSocket::receiveBytes(void* buffer, int size) {
    if (!valid() || buffer == nullptr || size <= 0) return -1;

#if defined(_WIN32)
    const int read = ::recv(toNative(fd_),
                            static_cast<char*>(buffer), size, 0);
#else
    const int read = static_cast<int>(
        ::recv(toNative(fd_), buffer, static_cast<std::size_t>(size), 0));
#endif

    if (read == 0) return 0;   // 对方正常关闭
    if (read < 0) {
        const int error = lastSocketError();
        if (isWouldBlock(error)) return -1;
        return -1;
    }
    return read;
}

void TcpSocket::close() {
    closeNative(fd_);
    fd_ = kInvalidHandle;
    connecting_ = false;
}

void MessageChannel::queue(const std::string& message) {
    // 先压掉已经全部发完的旧数据，避免缓冲区无限增长。
    if (!hasPendingOutgoing()) {
        outgoing_.clear();
        outgoingSent_ = 0;
    }

    // 长度前缀固定 4 字节、大端序，两端字节序不同也能正确还原。
    const std::uint32_t length = static_cast<std::uint32_t>(message.size());
    char header[4];
    header[0] = static_cast<char>((length >> 24) & 0xFF);
    header[1] = static_cast<char>((length >> 16) & 0xFF);
    header[2] = static_cast<char>((length >> 8) & 0xFF);
    header[3] = static_cast<char>(length & 0xFF);

    outgoing_.append(header, 4);
    outgoing_.append(message);
}

void MessageChannel::flush(TcpSocket& socket) {
    // 一次 flush 尽量把队列发完；发不完就停在这里，下次接着发。
    while (hasPendingOutgoing()) {
        const int written = socket.sendBytes(
            outgoing_.data() + outgoingSent_,
            static_cast<int>(outgoing_.size() - outgoingSent_));

        if (written <= 0) break;  // 发不出去或出错，留到下一帧
        outgoingSent_ += static_cast<std::size_t>(written);
    }

    if (!hasPendingOutgoing()) {
        outgoing_.clear();
        outgoingSent_ = 0;
    }
}

std::vector<std::string> MessageChannel::receive(TcpSocket& socket, bool* closed) {
    std::vector<std::string> messages;
    if (closed != nullptr) *closed = false;

    // 先把套接字里能读到的字节全部读进缓冲区。
    char buffer[4096];
    for (;;) {
        const int read = socket.receiveBytes(buffer, sizeof(buffer));
        if (read == 0) {
            // 对方主动关闭了连接。
            if (closed != nullptr) *closed = true;
            break;
        }
        if (read < 0) break;
        incoming_.append(buffer, static_cast<std::size_t>(read));
        // 读满一次就继续读，直到没有数据为止。
        if (read < static_cast<int>(sizeof(buffer))) break;
    }

    // 再按长度前缀切分。循环处理，一次可能凑齐多条消息。
    std::size_t offset = 0;
    while (incoming_.size() - offset >= 4) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(
            incoming_.data() + offset);
        const std::uint32_t length =
            (static_cast<std::uint32_t>(bytes[0]) << 24) |
            (static_cast<std::uint32_t>(bytes[1]) << 16) |
            (static_cast<std::uint32_t>(bytes[2]) << 8) |
            static_cast<std::uint32_t>(bytes[3]);

        // 上限保护：正常消息不会超过 64KB，
        // 超过说明数据流已经错乱，直接丢弃整个缓冲区。
        if (length > 65536) {
            incoming_.clear();
            return messages;
        }

        // 还不完整，等下一次 receive。
        if (incoming_.size() - offset - 4 < length) break;

        messages.push_back(
            incoming_.substr(offset + 4, static_cast<std::size_t>(length)));
        offset += 4 + static_cast<std::size_t>(length);
    }

    // 把已经消费掉的部分从缓冲区删除，剩下的是半条消息。
    if (offset > 0) incoming_.erase(0, offset);
    return messages;
}

void MessageChannel::reset() {
    outgoing_.clear();
    outgoingSent_ = 0;
    incoming_.clear();
}

}  // namespace coop
