#pragma once
#include "RunState.h"
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

// 一局已经结束的游戏记录，保存独立的状态快照，不影响当前存档
struct RunRecord {
    long long endedAt = 0;  // 游戏结束时的 Unix 时间戳（秒）
    RunState state;         // 游戏结束时的完整状态
};

// 判断一局游戏是否已经结束：通关，或者在战斗中死亡
inline bool runFinished(const RunState& state) {
    return state.campaign.complete || (state.view == RunState::Fight && state.hp == 0);
}

// 历史游戏记录的管理结构
struct RunArchive {
    static constexpr std::size_t kMaxRecords = 10;
    static constexpr std::size_t kMaxArchiveBytes = 450000;

    unsigned long long revision = 0;  // 历史记录的版本号
    std::vector<RunRecord> records;   // 历史记录数组，最新记录在前，最多保存十条

    // 判断指定 runId 对应的游戏是否已经被保存
    bool contains(unsigned long long id) const {
        for (const auto& record : records) {
            if (record.state.runId == id) {
                return true;
            }
        }
        return false;
    }

    // 将一局已经结束的游戏添加到历史记录
    bool add(const RunState& state, long long endedAt) {
        // 拒绝无编号、状态非法、尚未结束、结束时间非法或重复的游戏记录
        if (!state.runId || !state.valid() || !runFinished(state) || endedAt <= 0 ||
            contains(state.runId)) {
            return false;
        }

        // 将新记录插入数组开头，保证最新记录排在最前面
        records.insert(records.begin(), RunRecord{endedAt, state});

        // 如果超过十条记录，删除末尾最旧的一条
        if (records.size() > kMaxRecords) {
            records.pop_back();
        }

        ++revision;  // 历史记录发生修改，版本号加一
        return true;
    }

    // 序列化：将历史记录对象转换为字符串，便于保存到文件
    std::string encode() const {
        std::ostringstream out;  // 输出字符串流

        // 写入文件标识、格式版本号、历史记录版本号和记录数量
        out << "CARDTOWER_HISTORY 1 " << revision << ' ' << records.size() << '\n';

        // 每条记录包含结束时间和序列化后的游戏状态
        // quoted 用引号包裹字符串，并处理其中的引号和转义字符
        for (const auto& record : records) {
            out << record.endedAt << ' ' << std::quoted(record.state.encode()) << '\n';
        }

        out << "END";      // 写入文件结束标识
        return out.str();  // 返回完整的历史记录字符串
    }

    // 反序列化：将保存的字符串恢复为历史记录对象
    static bool decode(const std::string& data, RunArchive& out) {
        if (data.size() > kMaxArchiveBytes) {
            return false;  // 防止读取过大的异常数据
        }

        // 整份历史都通过校验后才更新 out，避免坏记录覆盖上一次可用的历史。
        RunArchive candidate;
        std::istringstream in(data);  // 输入字符串流
        std::string magic, end;       // 文件开头和结尾的标识
        int version = 0;              // 文件格式版本号
        std::size_t count = 0;        // 历史记录数量

        // 读取文件头，检查格式、版本号和记录数量是否合法
        if (!(in >> magic >> version >> candidate.revision >> count) ||
            magic != "CARDTOWER_HISTORY" || version != 1 || count > kMaxRecords) {
            return false;
        }

        // 逐条读取历史游戏记录
        for (std::size_t i = 0; i < count; ++i) {
            RunRecord record;
            std::string snapshot;  // 保存序列化后的游戏状态

            // 检查结束时间、游戏状态、游戏编号、结束条件和重复记录
            if (!(in >> record.endedAt >> std::quoted(snapshot)) || record.endedAt <= 0 ||
                !RunState::decode(snapshot, record.state) || !record.state.runId ||
                !runFinished(record.state) || candidate.contains(record.state.runId)) {
                return false;
            }

            candidate.records.push_back(record);  // 保存成功解析的记录
        }

        // 检查文件结束标识是否正确
        if (!(in >> end) || end != "END") {
            return false;
        }

        // 跳过剩余空白字符，确保 END 后没有其他异常数据
        in >> std::ws;
        if (!in.eof()) {
            return false;
        }

        // 所有数据均通过检查后，才将临时对象赋值给输出对象
        out = candidate;
        return true;
    }
};

// 将结束时间的 Unix 时间戳转换为便于显示的日期字符串
inline std::string recordDate(long long epoch) {
    // 加上 8 小时，将 UTC 时间转换为北京时间，不受电脑时区设置影响
    const std::time_t adjusted = static_cast<std::time_t>(epoch + 8 * 60 * 60);

    // 将时间戳转换为包含年月日、时分秒的时间结构
    const auto* date = std::gmtime(&adjusted);
    if (!date) {
        return "";
    }

    // 将时间格式化为“年-月-日 时:分”
    char result[32];
    std::strftime(result, sizeof(result), "%Y-%m-%d %H:%M", date);
    return result;
}
