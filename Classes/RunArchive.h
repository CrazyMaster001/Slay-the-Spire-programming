// 防止本头文件在同一编译单元中被重复包含。
#pragma once
// 引入 RunState 的完整定义，历史记录需要存储它的值。
#include "RunState.h"
// 提供时间戳类型、gmtime 与 strftime 时间转换函数。
#include <ctime>
// 提供 std::quoted，处理引号与字符串转义。
#include <iomanip>
// 提供字符串输入流和输出流。
#include <sstream>
// 提供 std::string 类型。
#include <string>
// 提供用于保存历史记录的动态数组 vector。
#include <vector>

// 一局已经结束的游戏记录，保存独立的状态快照，不影响当前存档
// 定义一局结束后的历史记录。
struct RunRecord {
    // 默认结束时间为0，表示未设置有效结束时间。
    long long endedAt = 0; // 游戏结束时的 Unix 时间戳（秒）
    // 保留完整的一局状态对象，独立于当前正在进行的存档。
    RunState state; // 游戏结束时的完整状态
// 结束历史记录结构体。
};

// 判断一局游戏是否已经结束：通关，或者在战斗中死亡
// 通过常量引用读取对局，不复制也不修改状态。
inline bool runFinished(const RunState& state) {
    // 冒险通关，或当前是战斗界面且生命归零，任一成立即结束。
    return state.campaign.complete || (state.view == RunState::Fight && state.hp == 0);
// 结束对局完成条件判断。
}

// 历史游戏记录的管理结构
// 管理多局历史记录及其读写操作。
struct RunArchive {
    // 历史记录数量的编译期常量上限为10。
    static constexpr std::size_t kMaxRecords = 10;
    // 历史数据字符串最多允许450000字节，用来限制异常输入大小。
    static constexpr std::size_t kMaxArchiveBytes = 450000;
    // revision 是无符号的历史修改计数，初始为0。
    unsigned long long revision = 0; // 历史记录的版本号
    // records 保存 RunRecord 对象，新记录放在前面。
    std::vector<RunRecord> records; // 历史记录数组，最新记录在前，最多保存十条

    // 判断指定 runId 对应的游戏是否已经被保存
    // 传入唯一的游戏编号，const 表示只查找不改历史。
    bool contains(unsigned long long id) const {
        // 依次读取每条记录的常量引用，避免复制完整状态。
        for (const auto& record : records) {
            // 比较已保存的 runId 与目标编号。
            if (record.state.runId == id) {
                // 相同即表示该局已存档，立即返回true。
                return true;
            // 结束编号匹配判断。
            }
        // 结束记录遍历。
        }
        // 遍历全部记录仍没找到，返回false。
        return false;
    // 结束查重函数。
    }

    // 将一局已经结束的游戏添加到历史记录
    // 尝试保存一局游戏和它的结束时间。
    bool add(const RunState& state, long long endedAt) {
        // 拒绝无编号、状态非法、尚未结束、结束时间非法或重复的游戏记录
        // 拒绝编号为0、游戏状态无效、尚未结束或时间戳非正数的情况。
        if (!state.runId || !state.valid() || !runFinished(state) || endedAt <= 0 ||
            // 再检查该编号此前是否已经保存；任一条件失败便进入拒绝分支。
            contains(state.runId)) {
            // 直接返回false，历史记录保持不变。
            return false;
        // 结束新增记录的校验。
        }

        // 将新记录插入数组开头，保证最新记录排在最前面
        // 根据结束时间、状态生成 RunRecord，插入 vector 的首部。
        records.insert(records.begin(), RunRecord{endedAt, state});

        // 如果超过十条记录，删除末尾最旧的一条
        // 如果记录数量已经超出固定上限。
        if (records.size() > kMaxRecords) {
            // 删除最后一个记录，即最早插入的那条。
            records.pop_back();
        // 结束记录数量限制。
        }

        // 每次成功添加记录，历史版本号增加1，便于识别更新。
        ++revision; // 历史记录发生修改，版本号加一
        // 标记添加成功。
        return true;
    // 结束新增记录函数。
    }

    // 序列化：将历史记录对象转换为字符串，便于保存到文件
    // 把当前历史转换成字符串；只读原对象。
    std::string encode() const {
        // 创建字符串输出流，后续可用 << 拼接各种数据。
        std::ostringstream out; // 输出字符串流

        // 写入文件标识、格式版本号、历史记录版本号和记录数量
        // 写入格式标识 CARDTOWER_HISTORY、格式版本1、revision、记录数及换行。
        out << "CARDTOWER_HISTORY 1 " << revision << ' ' << records.size() << '\n';

        // 每条记录包含结束时间和序列化后的游戏状态
        // quoted 用引号包裹字符串，并处理其中的引号和转义字符
        // 按数组顺序逐条读取历史记录。
        for (const auto& record : records) {
            // 先写秒级结束时间，再把该局 encode 结果用 quoted 包起来并换行。
            out << record.endedAt << ' ' << std::quoted(record.state.encode()) << '\n';
        // 结束记录序列化循环。
        }

        // 写 END 作为整份历史的结束标志。
        out << "END"; // 写入文件结束标识
        // str() 取出流中全部文本并返回。
        return out.str(); // 返回完整的历史记录字符串
    // 结束历史编码。
    }

    // 反序列化：将保存的字符串恢复为历史记录对象
    // 静态解码函数；读取 data 后，成功才写入引用参数 out。
    static bool decode(const std::string& data, RunArchive& out) {
        // 在解析之前检查原始字符串字节数是否超出上限。
        if (data.size() > kMaxArchiveBytes) {
            // 数据过大直接失败，避免继续解析异常输入。
            return false; // 防止读取过大的异常数据
        // 结束长度检查。
        }

        // 整份历史都通过校验后才更新 out，避免坏记录覆盖上一次可用的历史。
        // 先构造临时历史对象，成功之前不破坏调用者的 out。
        RunArchive candidate;
        // 将输入字符串包装成流，方便使用 >> 依次读取字段。
        std::istringstream in(data); // 输入字符串流
        // 分别存放文件开头及结束标识。
        std::string magic, end; // 文件开头和结尾的标识
        // 用 version 保存从文本中读到的文件格式版本。
        int version = 0; // 文件格式版本号
        // 用无符号 size_t 保存待读取的记录数。
        std::size_t count = 0; // 历史记录数量

        // 读取文件头，检查格式、版本号和记录数量是否合法
        // 读取标识、文件格式版本、修改版本号与数量；若提取失败就拒绝。
        if (!(in >> magic >> version >> candidate.revision >> count) ||
            // 再次验证标识、版本是否正确，并限制记录数量不超过10。
            magic != "CARDTOWER_HISTORY" || version != 1 || count > kMaxRecords) {
            // 文件头错误时立即返回false。
            return false;
        // 结束文件头校验。
        }

        // 逐条读取历史游戏记录
        // 根据文件头声明的记录数量，循环读取每一局。
        for (std::size_t i = 0; i < count; ++i) {
            // 暂存本轮读取的历史记录对象。
            RunRecord record;
            // 暂存这一局带引号的状态字符串。
            std::string snapshot; // 保存序列化后的游戏状态

            // 检查结束时间、游戏状态、游戏编号、结束条件和重复记录
            // 读取结束时间和 quoted 状态串；读取失败或时间非正就拒绝。
            if (!(in >> record.endedAt >> std::quoted(snapshot)) || record.endedAt <= 0 ||
                // 调用 RunState::decode 还原状态，并要求游戏具有非零编号。
                !RunState::decode(snapshot, record.state) || !record.state.runId ||
                // 该局必须确实结束，且临时历史中不能有重复编号。
                !runFinished(record.state) || candidate.contains(record.state.runId)) {
                // 只要任一项不合格，整份文件解析失败。
                return false;
            // 结束单条记录检查。
            }

            // 记录有效，将它按文件中的顺序追加到临时历史尾部。
            candidate.records.push_back(record); // 保存成功解析的记录
        // 结束所有记录的读取。
        }

        // 检查文件结束标识是否正确
        // 接下来必须能读取 END 标志，且内容与 END 完全一致。
        if (!(in >> end) || end != "END") {
            // 缺少结束标志或标志错误，返回false。
            return false;
        // 结束 END 校验。
        }

        // 跳过剩余空白字符，确保 END 后没有其他异常数据
        // std::ws 消耗流中剩余的空白字符。
        in >> std::ws;
        // 若还未至文件末尾，则说明 END 后仍有其他内容。
        if (!in.eof()) {
            // 存在多余非空白内容，拒绝该历史数据。
            return false;
        // 结束尾部校验。
        }

        // 所有数据均通过检查后，才将临时对象赋值给输出对象
        // 所有验证完成后，将完整临时历史复制给调用者的输出对象。
        out = candidate;
        // 返回true，表示整份历史已完整恢复。
        return true;
    // 结束反序列化函数。
    }
// 结束 RunArchive 结构体。
};

// 将结束时间的 Unix 时间戳转换为便于显示的日期字符串
// 接收以秒为单位的 Unix 时间戳，返回格式化字符串。
inline std::string recordDate(long long epoch) {
    // 加上 8 小时，将 UTC 时间转换为北京时间，不受电脑时区设置影响
    // 加28800秒再转换为 time_t，让接下来的 UTC 转换对应北京时间。
    const std::time_t adjusted = static_cast<std::time_t>(epoch + 8 * 60 * 60);

    // 将时间戳转换为包含年月日、时分秒的时间结构
    // gmtime 得到年月日等时间字段的指针，auto 推导其指针类型。
    const auto* date = std::gmtime(&adjusted);
    // 如果时间转换失败，date 为 nullptr。
    if (!date) {
        // 返回空字符串表示无法显示有效日期。
        return "";
    // 结束时间转换失败分支。
    }

    // 将时间格式化为“年-月-日 时:分”
    // 分配32字节字符数组用来存放日期字符串和结束符。
    char result[32];
    // 格式化成年-月-日 时:分（24小时制），最多写入缓冲区容量。
    std::strftime(result, sizeof(result), "%Y-%m-%d %H:%M", date);
    // 返回日期字符数组构造出的 std::string。
    return result;
// 结束时间格式化函数。
}
