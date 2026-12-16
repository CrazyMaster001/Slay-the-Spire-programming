#pragma once

// 双人联机的会话层。
//
// 这一层负责"谁说话、说什么"，不负责游戏规则本身：
//   - 房主（Host）：监听端口，接受一位客人；自己持有一份真正的 CoopState，
//                   收到客人的操作指令后校验并执行，再把新状态广播出去。
//   - 客人（Guest）：发起连接，把操作指令发给房主；
//                    自己不跑任何规则，只把收到的快照解出来用于显示。
//
// 为什么采用"房主权威"：
//   如果两端各自算一遍战斗，随机数、结算顺序、浮点差异都可能让两边算出
//   不同的血量。让房主一个人算、客人只照着显示，就不存在这种分歧。
//   代价是客人的画面会比房主慢一个网络往返（局域网内通常 1~5 毫秒）。
//
// 所有网络操作都是非阻塞的，必须每帧调用 update() 驱动，
// 不能阻塞在 recv 上，否则游戏画面会卡住。

#include "CoopNet.h"
#include "CoopProtocol.h"
#include "CoopState.h"

#include <chrono>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace coop {

// 本机在这场联机里的身份。
enum class NetRole {
    None,   // 还没建立任何连接
    Host,   // 房主：玩家 0
    Guest   // 客人：玩家 1
};

// 连接的阶段。
enum class SessionState {
    Idle,        // 未启动
    Listening,   // 房主正在等客人连入
    Searching,   // 正在局域网查找指定房间号
    Connecting,  // 客人正在连接房主
    Handshake,   // 已连上，正在交换版本信息
    Ready,       // 握手完成，进入大厅
    Closed       // 已断开
};

class CoopSession {
public:
    // 清空所有连接与会话状态，回到未启动。
    void reset();

    // 房主：在指定端口创建房间并开始监听。
    bool host(std::uint16_t port);

    const std::string& roomCode() const { return code_; }
    bool joinRoom(const std::string& code, std::uint16_t port = kDefaultPort);

    // 客人：连接指定地址。
    // 这是一个非阻塞连接，真正的结果要在之后的 update() 里才能知道。
    bool join(const std::string& address, std::uint16_t port);

    // 每帧调用：驱动连接、收发消息。
    void update();

    // 主动断开。会先给对方发一条 BYE，让对方能立刻回到房间界面。
    void close();

    // ==================== 状态查询 ====================

    NetRole role() const { return role_; }
    SessionState sessionState() const { return session_; }
    const std::string& statusText() const { return status_; }

    // 本机局域网地址，用于在界面上告诉另一位玩家该连哪个 IP。
    std::string localIp() const { return localAddress(); }

    // 是否已经有对端连接（可以收发消息）。
    bool connected() const { return peer_.valid(); }

    // 客人是否已经收到过至少一份有效快照。
    bool hasRemoteState() const { return hasRemote_; }

    // 界面应该显示的状态。
    // 房主看自己的权威状态，客人看房主发来的快照，
    // 这样界面代码只需要拿这一个引用，不用区分身份。
    const CoopState& view() const {
        return role_ == NetRole::Host ? state_ : remote_;
    }

    // 本机是玩家 0 还是玩家 1。
    int myPlayerIndex() const {
        return role_ == NetRole::Host ? 0 : 1;
    }

    // ==================== 操作接口 ====================
    //
    // 这些函数由界面直接调用，内部会根据身份分流：
    //   房主：校验后直接改 state_，并立刻广播快照；
    //   客人：先在快照副本上试算一次，确认合法才把指令发给房主。
    //         客人本地不做任何真实改动，等房主的快照回来再刷新画面。
    // 这样即使客人作弊改本地数据，也影响不了房主那边的真实状态。

    bool chooseRole(TowerRole role);
    bool setReady(bool ready);
    bool playCard(int handIndex, std::string& reason);
    bool endTurn();
    bool enterNode(int column);
    bool rest();
    bool pickReward(int index);
    bool skipReward();

    // 房主专用：两人都准备好后开始冒险。
    bool startAdventure();

private:
    // 处理一条从对端收到的原始消息。
    void handleMessage(const std::string& raw);

    // 房主处理客人发来的操作指令。
    // 每条指令都会在这里做"是不是轮得到你"的权威校验。
    void handleCommand(const std::string& payload);

    // 把消息放进发送队列并尽量立刻发出。
    void sendToPeer(const std::string& message);

    // 房主把当前状态编码后广播给客人。
    void broadcastState();

    // 记录断开原因并进入 Closed。
    void fail(const std::string& reason);

    NetRole role_ = NetRole::None;
    SessionState session_ = SessionState::Idle;

    using Clock = std::chrono::steady_clock;
    Clock::time_point deadline_{};
    Clock::time_point nextSearch_{};
    RoomDiscovery discovery_;
    std::string code_;
    std::uint16_t port_ = 0;
    bool connectHost(const std::string& address);

    // 房主的监听套接字。
    TcpSocket listener_;

    // 与对端的连接。房主在 accept 之后填入，客人在 connect 时创建。
    TcpSocket peer_;

    // 负责加长度前缀、切分消息。
    MessageChannel channel_;

    // 房主侧的权威状态。
    CoopState state_;

    // 客人侧收到的最近一份快照。
    CoopState remote_;
    bool hasRemote_ = false;

    // 状态栏文字，直接显示给玩家看。
    std::string status_;
};

// ==================== 实现 ====================

inline void CoopSession::reset() {
    peer_.close();
    listener_.close();
    discovery_.close();
    code_.clear();
    channel_.reset();

    role_ = NetRole::None;
    session_ = SessionState::Idle;
    state_ = CoopState();
    remote_ = CoopState();
    hasRemote_ = false;
    status_.clear();
}

inline bool CoopSession::host(std::uint16_t port) {
    reset();

    if (!initNetwork()) {
        fail("网络初始化失败");
        return false;
    }

    if (!listener_.listenOn(port)) {
        fail("无法监听端口 " + std::to_string(port) + "，可能已被占用");
        return false;
    }

    role_ = NetRole::Host;
    session_ = SessionState::Listening;
    port_ = port;
    if (discovery_.open(port, true)) {
        static std::mt19937 rng(std::random_device{}());
        code_ = std::to_string(std::uniform_int_distribution<int>(100000, 999999)(rng));
        status_ = "等待另一位玩家加入";
    } else {
        status_ = "房间号服务不可用，请用房主 IP 加入";
    }
    return true;
}

inline bool CoopSession::joinRoom(const std::string& code, std::uint16_t port) {
    reset();
    if (!validRoomCode(code)) {
        fail("请输入 6 位数字房间号");
        return false;
    }
    if (!initNetwork() || !discovery_.open(port, false)) {
        fail("无法查找房间，请改用房主 IP 加入");
        return false;
    }
    role_ = NetRole::Guest;
    session_ = SessionState::Searching;
    code_ = code;
    port_ = port;
    status_ = "正在查找房间 " + code;
    const auto now = Clock::now();
    deadline_ = now + std::chrono::seconds(5);
    nextSearch_ = now + std::chrono::milliseconds(150);
    discovery_.search(code_, true);  // 同机双开无需向局域网广播。
    return true;
}

inline bool CoopSession::join(const std::string& address, std::uint16_t port) {
    reset();
    if (!initNetwork()) {
        fail("网络初始化失败");
        return false;
    }
    port_ = port;
    return connectHost(address);
}

inline bool CoopSession::connectHost(const std::string& address) {
    discovery_.close();
    deadline_ = Clock::now() + std::chrono::seconds(8);
    if (!peer_.connectTo(address, port_)) {
        fail("目标地址无效：" + address);
        return false;
    }

    role_ = NetRole::Guest;
    session_ = SessionState::Connecting;
    status_ = "正在连接 " + address + ":" + std::to_string(port_);
    return true;
}

inline void CoopSession::update() {
    if (session_ == SessionState::Idle || session_ == SessionState::Closed) {
        return;
    }

    const auto now = Clock::now();
    if (session_ == SessionState::Searching) {
        const auto host = discovery_.findHost(code_);
        if (!host.empty()) {
            connectHost(host);
        } else if (now >= deadline_) {
            fail("未找到房间，请核对房间号和局域网，或输入房主 IP");
        } else if (now >= nextSearch_) {
            discovery_.search(code_, false);
            nextSearch_ = now + std::chrono::milliseconds(700);
        }
        return;
    }
    if ((session_ == SessionState::Connecting || session_ == SessionState::Handshake) &&
        now >= deadline_) {
        fail("连接超时，请检查两台设备是否在同一局域网");
        return;
    }

    // 房主：在监听阶段每帧检查有没有新连接。
    if (role_ == NetRole::Host && session_ == SessionState::Listening) {
        if (!code_.empty()) discovery_.respond(code_);
        TcpSocket incoming = listener_.accept();
        if (incoming.valid()) {
            peer_ = std::move(incoming);
            deadline_ = now + std::chrono::seconds(8);
            channel_.reset();
            session_ = SessionState::Handshake;
            status_ = "客人已连接，正在握手";
        }
        return;
    }

    // 客人：等待非阻塞连接完成。
    if (role_ == NetRole::Guest && session_ == SessionState::Connecting) {
        if (peer_.hasConnected()) {
            // IP 直连沿用原协议，房间号加入时再次确认房间没有被重建。
            const auto suffix = code_.empty() ? std::string() : " " + code_;
            sendToPeer(makeMessage(msg::kHello, std::to_string(kProtocolVersion) + suffix));
            session_ = SessionState::Handshake;
            status_ = "已连接，等待房主确认";
        } else if (!peer_.valid()) {
            fail("连接失败，请确认对方已经创建房间");
        }
        return;
    }

    // 已经建立的连接：收消息、回消息。
    if (!peer_.valid()) {
        fail("连接已断开");
        return;
    }

    bool closed = false;
    const auto messages = channel_.receive(peer_, &closed);
    for (const auto& raw : messages) {
        handleMessage(raw);
        // 处理某条消息时可能已经主动断开，后续消息就不用再处理了。
        if (!peer_.valid()) return;
    }

    channel_.flush(peer_);

    if (closed && peer_.valid()) {
        fail("对方已离开房间");
    }
}

inline void CoopSession::close() {
    if (peer_.valid() && session_ == SessionState::Ready) {
        // 尽力通知对方，发不出去也无所谓，后面会直接关闭套接字。
        sendToPeer(makeMessage(msg::kBye));
    }

    peer_.close();
    listener_.close();
    discovery_.close();
    code_.clear();
    channel_.reset();
    session_ = SessionState::Closed;
    status_ = "已离开房间";
}

inline void CoopSession::fail(const std::string& reason) {
    peer_.close();
    listener_.close();
    discovery_.close();
    code_.clear();
    channel_.reset();
    session_ = SessionState::Closed;
    status_ = reason;
}

inline void CoopSession::sendToPeer(const std::string& message) {
    if (!peer_.valid()) return;
    channel_.queue(message);
    channel_.flush(peer_);
}

inline void CoopSession::broadcastState() {
    if (role_ != NetRole::Host || !peer_.valid()) return;
    sendToPeer(makeMessage(msg::kState, state_.encode()));
}

inline void CoopSession::handleMessage(const std::string& raw) {
    const Message message = parseMessage(raw);

    if (message.type == msg::kBye) {
        fail("对方已离开房间");
        return;
    }

    // ---------------- 房主收到客人的消息 ----------------
    if (role_ == NetRole::Host) {
        if (message.type == msg::kHello && session_ == SessionState::Handshake) {
            const auto hello = parseMessage(message.payload);
            if (!hello.payload.empty() && hello.payload != code_) {
                sendToPeer(makeMessage(msg::kReject, "房间号已失效"));
                peer_.close();
                channel_.reset();
                session_ = SessionState::Listening;
                status_ = "等待另一位玩家加入";
                return;
            }
            int version = 0;
            if (!parseNumber(hello.type, version) ||
                version != kProtocolVersion) {
                // 版本不一致时直接拒绝，避免双方用不同格式互相误解。
                sendToPeer(makeMessage(msg::kReject, "协议版本不一致"));
                fail("对方协议版本不一致");
                return;
            }

            discovery_.close();
            listener_.close();
            sendToPeer(makeMessage(msg::kWelcome, "1"));
            session_ = SessionState::Ready;
            status_ = "客人已加入房间";
            // 立刻把大厅状态发过去，让客人看到双方的选角情况。
            broadcastState();
            return;
        }

        if (message.type == msg::kCommand && session_ == SessionState::Ready) {
            handleCommand(message.payload);
            return;
        }

        return;
    }

    // ---------------- 客人收到房主的消息 ----------------
    if (message.type == msg::kWelcome) {
        session_ = SessionState::Ready;
        status_ = "已加入房间";
        return;
    }

    if (message.type == msg::kReject) {
        fail("被拒绝：" + message.payload);
        return;
    }

    if (message.type == msg::kState) {
        CoopState next;
        if (CoopState::decode(message.payload, next)) {
            remote_ = next;
            hasRemote_ = true;
        }
        // 解不出来的快照直接丢弃，保留上一份有效状态，
        // 比把界面刷成半截数据要安全。
        return;
    }
}

inline void CoopSession::handleCommand(const std::string& payload) {
    const Message command = parseMessage(payload);
    int value = 0;

    // 客人对应玩家 1。所有需要"轮到谁"的操作都在这里统一校验，
    // 不满足就静默忽略，随后广播的状态会让客人自己看到真实情况。
    if (command.type == cmd::kPlay) {
        if (parseNumber(command.payload, value) && state_.isPlayerTurn(1)) {
            std::string reason;
            state_.playCard(value, reason);
        }
    } else if (command.type == cmd::kEnd) {
        if (state_.isPlayerTurn(1)) {
            state_.endTurn();
        }
    } else if (command.type == cmd::kEnter) {
        if (parseNumber(command.payload, value)) {
            state_.enterNode(value);
        }
    } else if (command.type == cmd::kRest) {
        state_.rest();
    } else if (command.type == cmd::kPick) {
        if (parseNumber(command.payload, value) &&
            state_.phase == CoopState::Reward &&
            state_.rewardActor == 1) {
            state_.pickReward(1, value);
        }
    } else if (command.type == cmd::kSkip) {
        if (state_.phase == CoopState::Reward &&
            state_.rewardActor == 1) {
            state_.skipReward(1);
        }
    } else if (command.type == cmd::kRole) {
        if (parseNumber(command.payload, value)) {
            state_.chooseRole(1, static_cast<TowerRole>(value));
        }
    } else if (command.type == cmd::kReady) {
        if (parseNumber(command.payload, value)) {
            state_.setReady(1, value != 0);
        }
    }

    broadcastState();
}

// ==================== 操作接口实现 ====================

inline bool CoopSession::chooseRole(TowerRole role) {
    if (role_ == NetRole::Host) {
        if (!state_.chooseRole(0, role)) return false;
        broadcastState();
        return true;
    }

    // 客人：已经收到快照时先在副本上试算，确认合法再发；
    // 还没收到快照时也允许发送——选角色只依赖角色编号本身，
    // 不依赖当前局面，发给房主做最终校验即可。
    if (hasRemote_) {
        CoopState probe = remote_;
        if (!probe.chooseRole(1, role)) return false;
    }
    sendToPeer(makeMessage(
        msg::kCommand,
        makeNumberMessage(cmd::kRole, static_cast<int>(role))));
    return true;
}

inline bool CoopSession::setReady(bool ready) {
    if (role_ == NetRole::Host) {
        if (!state_.setReady(0, ready)) return false;
        broadcastState();
        return true;
    }

    // 与选角色同理：准备状态只依赖"自己有没有选好角色"，
    // 没有快照时直接交给房主判断。
    if (hasRemote_) {
        CoopState probe = remote_;
        if (!probe.setReady(1, ready)) return false;
    }
    sendToPeer(makeMessage(
        msg::kCommand,
        makeNumberMessage(cmd::kReady, ready ? 1 : 0)));
    return true;
}

inline bool CoopSession::playCard(int handIndex, std::string& reason) {
    const int me = myPlayerIndex();

    if (role_ == NetRole::Host) {
        if (!state_.isPlayerTurn(me)) {
            reason = "还没轮到你行动";
            return false;
        }
        if (!state_.playCard(handIndex, reason)) return false;
        broadcastState();
        return true;
    }

    if (!hasRemote_) {
        reason = "还没有收到房主的状态";
        return false;
    }
    // 客人本地试算只是为了给出准确的失败原因，
    // 真正的结果以房主广播回来的快照为准。
    CoopState probe = remote_;
    if (!probe.isPlayerTurn(me)) {
        reason = "还没轮到你行动";
        return false;
    }
    if (!probe.playCard(handIndex, reason)) return false;

    sendToPeer(makeMessage(
        msg::kCommand,
        makeNumberMessage(cmd::kPlay, handIndex)));
    return true;
}

inline bool CoopSession::endTurn() {
    const int me = myPlayerIndex();

    if (role_ == NetRole::Host) {
        if (!state_.isPlayerTurn(me)) return false;
        if (!state_.endTurn()) return false;
        broadcastState();
        return true;
    }

    if (!hasRemote_ || !remote_.isPlayerTurn(me)) return false;
    sendToPeer(makeMessage(msg::kCommand, cmd::kEnd));
    return true;
}

inline bool CoopSession::enterNode(int column) {
    if (role_ == NetRole::Host) {
        if (!state_.enterNode(column)) return false;
        broadcastState();
        return true;
    }

    if (!hasRemote_ || remote_.phase != CoopState::Map) return false;
    sendToPeer(makeMessage(
        msg::kCommand,
        makeNumberMessage(cmd::kEnter, column)));
    return true;
}

inline bool CoopSession::rest() {
    if (role_ == NetRole::Host) {
        if (!state_.rest()) return false;
        broadcastState();
        return true;
    }

    if (!hasRemote_ || remote_.phase != CoopState::Camp) return false;
    sendToPeer(makeMessage(msg::kCommand, cmd::kRest));
    return true;
}

inline bool CoopSession::pickReward(int index) {
    const int me = myPlayerIndex();

    if (role_ == NetRole::Host) {
        if (!state_.pickReward(me, index)) return false;
        broadcastState();
        return true;
    }

    if (!hasRemote_ || remote_.phase != CoopState::Reward ||
        remote_.rewardActor != me) {
        return false;
    }
    sendToPeer(makeMessage(
        msg::kCommand,
        makeNumberMessage(cmd::kPick, index)));
    return true;
}

inline bool CoopSession::skipReward() {
    const int me = myPlayerIndex();

    if (role_ == NetRole::Host) {
        if (!state_.skipReward(me)) return false;
        broadcastState();
        return true;
    }

    if (!hasRemote_ || remote_.phase != CoopState::Reward ||
        remote_.rewardActor != me) {
        return false;
    }
    sendToPeer(makeMessage(msg::kCommand, cmd::kSkip));
    return true;
}

inline bool CoopSession::startAdventure() {
    if (role_ != NetRole::Host) return false;
    if (!state_.allReady()) {
        status_ = "还有玩家没有准备好";
        return false;
    }
    if (!state_.startAdventure()) return false;
    broadcastState();
    return true;
}

}  // namespace coop
