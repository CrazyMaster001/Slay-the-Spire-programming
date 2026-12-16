#pragma once

// 双人联机使用的跨平台 TCP 联机与 UDP 房间发现。
//
// 设计目标：
//   1. 只依赖系统自带的 socket API，不引入任何第三方网络库；
//   2. Windows 走 Winsock2，macOS/Linux 走 POSIX socket，用宏区分；
//   3. 全部使用非阻塞套接字，由游戏主循环每帧轮询驱动，
//      不创建后台线程。这样网络收发和游戏状态永远在同一个线程里，
//      不会出现两个线程同时改战斗数据的情况，省掉整套锁。
//
// 典型用法：
//   房主：TcpSocket server;
//         server.listenOn(9527);
//         每帧 auto guest = server.accept();  // 没有新连接时返回无效套接字
//   客人：TcpSocket client;
//         client.connectTo("192.168.1.10", 9527);   // 发起非阻塞连接
//         每帧 if (client.hasConnected()) { ... }   // 连接完成后才能收发
//
// 发送和接收都通过 MessageChannel：它负责加长度前缀，
// 并把 TCP 字节流重新切成一条条完整的消息，避免"半包"问题。

#include <cstdint>
#include <string>
#include <vector>

namespace coop {

// socket 句柄统一用 intptr_t 保存。
// Windows 的 SOCKET 本身是 UINT_PTR，转成 intptr_t 后
// INVALID_SOCKET 恰好等于 -1，和其他平台判断方式一致。
using SocketHandle = std::intptr_t;

// 进程内只需调用一次：
// Windows 下它负责 WSAStartup/WSAStartup 的配对，
// 其他平台是空操作。返回值表示网络库是否可用。
bool initNetwork();
void shutdownNetwork();

// 实际可用的局域网地址，优先显示无线网和以太网。离线时列表为空。
std::vector<std::string> localAddresses();
std::string localAddress();
bool validIPv4(const std::string& address);
bool validRoomCode(const std::string& code);

// UDP 只用于把房间号解析为房主的来源 IP，游戏数据仍走 TCP。
class RoomDiscovery {
public:
    RoomDiscovery() = default;
    ~RoomDiscovery() { close(); }
    RoomDiscovery(const RoomDiscovery&) = delete;
    RoomDiscovery& operator=(const RoomDiscovery&) = delete;

    bool open(std::uint16_t port, bool hosting);
    void close();
    void search(const std::string& code, bool localOnly);
    void respond(const std::string& code);
    std::string findHost(const std::string& code);

private:
    SocketHandle fd_ = -1;
    std::uint16_t port_ = 0;
};

// 一条 TCP 连接，或者一个监听端口。
// 只负责字节收发，不关心消息内容。
class TcpSocket {
public:
    TcpSocket() = default;
    ~TcpSocket();

    // 句柄是独占资源，禁止拷贝；移动时把句柄所有权转移过去，
    // 被移动走的对象变回无效状态，析构时不会重复关闭。
    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;
    TcpSocket(TcpSocket&& other) noexcept;
    TcpSocket& operator=(TcpSocket&& other) noexcept;

    // 作为房主：绑定端口并开始监听。
    // 端口被占用或权限不足时返回 false。
    bool listenOn(std::uint16_t port);

    // 作为房主：取出一个已经完成握手的连接。
    // 没有新连接时返回一个无效套接字（valid() 为 false），不会阻塞。
    TcpSocket accept();

    // 作为客人：向指定地址发起连接。
    // 这里是非阻塞连接：函数立刻返回，真正的结果要之后用 hasConnected() 查询。
    // 地址格式非法、端口非法时直接返回 false。
    bool connectTo(const std::string& host, std::uint16_t port);

    // 非阻塞连接的完成状态。
    // 连接还在进行中时返回 false；连接成功返回 true；
    // 连接失败会把套接字关闭，此后 valid() 为 false。
    bool hasConnected();

    // 发送字节。
    // 返回本次实际写入的字节数；0 或 -1 表示当前发不出去
    //（对方接收缓冲区满或连接出错），由调用方稍后重试。
    int sendBytes(const void* data, int size);

    // 接收字节。
    // 返回读到的字节数；0 表示对方正常关闭了连接；
    // -1 表示当前没有数据可读或出现错误。
    int receiveBytes(void* buffer, int size);

    bool valid() const { return fd_ != kInvalidHandle; }
    void close();

private:
    static const SocketHandle kInvalidHandle = static_cast<SocketHandle>(-1);

    SocketHandle fd_ = kInvalidHandle;
    // 标记这是一个尚未完成的非阻塞连接，
    // hasConnected() 据此决定是去查询连接结果还是直接返回成功。
    bool connecting_ = false;
};

// 把 TCP 字节流封装成"一条一条消息"的通道。
//
// 每条消息的线格式是：4 字节大端长度 + 消息正文。
// 为什么加长度前缀：TCP 是字节流，一次 recv 可能只收到半条消息，
// 也可能一次收到一条半。有了长度前缀才能准确切分。
class MessageChannel {
public:
    // 把一条消息放进发送队列。队列内部会拼成连续字节，
    // 下一次 flush 时尽量全部发出。
    void queue(const std::string& message);

    // 把发送队列里尚未发出的数据尽量写进套接字。
    // 发不完的留到下次继续，不会丢。
    void flush(TcpSocket& socket);

    // 从套接字读入新数据，并返回本次凑齐的全部完整消息。
    // 不足一条消息的尾巴会留在内部缓冲区，等下次继续拼。
    // 如果读到了对方的正常关闭，会把 closed 置为 true，
    // 调用方据此回到房间界面。closed 可以传 nullptr 表示不关心。
    std::vector<std::string> receive(TcpSocket& socket, bool* closed = nullptr);

    // 是否还有没发完的数据。
    bool hasPendingOutgoing() const { return outgoingSent_ < outgoing_.size(); }

    // 断线重连时清空所有中间状态。
    void reset();

private:
    std::string outgoing_;               // 待发送的完整字节流
    std::size_t outgoingSent_ = 0;       // 已经发出去的前缀长度
    std::string incoming_;               // 已收到但还没凑成完整消息的字节
};

}  // namespace coop
