#pragma once

// 双人联机的消息协议。
//
// 所有消息都是纯文本，格式为：
//     <类型> <负载>
// 类型和负载之间只有一个空格；负载内部可以再包含空格
//（例如状态快照里的日志），解析时只按第一个空格切分。
//
// 选择纯文本而不是二进制的原因：
//   1. 调试时可以直接打印出来看，出问题容易定位；
//   2. 状态快照直接复用 CoopState::encode() 的文本结果，
//      不需要再写一套二进制序列化；
//   3. 局域网带宽完全够用，一帧状态只有几 KB。

#include <cstdint>
#include <string>

namespace coop {

// 协议版本。两端版本不一致时直接拒绝配对，
// 避免新旧客户端因为字段不同而把数据解释错。
constexpr int kProtocolVersion = 1;

// 默认监听端口。选一个不常用的端口，减少和其他软件冲突的概率。
constexpr std::uint16_t kDefaultPort = 9527;

// 消息类型（放在类型字段里的字面量）。
//   客户端 → 房主：HELLO / ROLE / READY / COMMAND / BYE
//   房主 → 客户端：WELCOME / START / STATE / REJECT / BYE
namespace msg {
// 客户端连上后第一件事：告诉房主自己的协议版本。
constexpr const char* kHello = "HELLO";
// 房主确认加入，负载是分配给客人的玩家编号（本游戏固定为 1）。
constexpr const char* kWelcome = "WELCOME";
// 客户端发送一条操作指令，负载是下面的命令文本。
constexpr const char* kCommand = "COMMAND";
// 房主广播完整状态快照，负载是 CoopState::encode() 的结果。
constexpr const char* kState = "STATE";
// 房主宣布冒险开始。
constexpr const char* kStart = "START";
// 房主拒绝加入，负载是原因说明。
constexpr const char* kReject = "REJECT";
// 任一方主动断开。
constexpr const char* kBye = "BYE";
}  // namespace msg

// 客户端可以发给房主的操作指令。
// 房主收到后会先校验"是不是轮得到你操作"，
// 不合法就忽略，并通过下一帧的状态快照把真实状态发给客户端。
namespace cmd {
// 选择角色，负载是 TowerRole 的数值。
constexpr const char* kRole = "ROLE";
// 切换准备状态，负载 0 或 1。
constexpr const char* kReady = "READY";
// 打出手牌中第 N 张牌（N 从 0 开始）。
constexpr const char* kPlay = "PLAY";
// 结束当前玩家的回合。
constexpr const char* kEnd = "END";
// 在地图上进入第 N 列节点。
constexpr const char* kEnter = "ENTER";
// 在营火休息。
constexpr const char* kRest = "REST";
// 选牌界面选择第 N 张候选牌。
constexpr const char* kPick = "PICK";
// 选牌界面跳过。
constexpr const char* kSkip = "SKIP";
}  // namespace cmd

// 一条已经拆好类型的消息。
struct Message {
    std::string type;     // 例如 "STATE"
    std::string payload;  // 类型之后的全部内容，可能为空
};

// 把类型和负载拼成一条可发送的消息。
inline std::string makeMessage(const std::string& type,
                               const std::string& payload = std::string()) {
    if (payload.empty()) return type;
    return type + " " + payload;
}

// 把收到的原始文本拆成类型和负载。
// 只按第一个空格切分，保证负载里的空格原样保留。
inline Message parseMessage(const std::string& raw) {
    const std::size_t space = raw.find(' ');
    if (space == std::string::npos) {
        return Message{raw, std::string()};
    }
    return Message{raw.substr(0, space), raw.substr(space + 1)};
}

// 把字符串安全地转成整数。
// 协议里的数字全部走这里，避免直接 stoi 在收到脏数据时抛异常。
inline bool parseNumber(const std::string& text, int& value) {
    if (text.empty()) return false;
    try {
        std::size_t used = 0;
        const int parsed = std::stoi(text, &used);
        // 必须整串都是数字，拒绝 "3abc" 这种半截内容。
        if (used != text.size()) return false;
        value = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

// 拼一条带单个数字负载的消息，例如 "PLAY 3"。
inline std::string makeNumberMessage(const std::string& type, int value) {
    return type + " " + std::to_string(value);
}

}  // namespace coop
