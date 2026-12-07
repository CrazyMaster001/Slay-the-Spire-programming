#pragma once
#include "RunState.h"
#include <ctime>
#include <iomanip>

// A finished run is a snapshot, independent of the active save slots.
struct RunRecord {
    long long endedAt = 0;
    RunState state;
};

inline bool runFinished(const RunState& state) {
    return state.campaign.complete || (state.view == RunState::Fight && state.hp == 0);
}

struct RunArchive {
    unsigned long long revision = 0;
    std::vector<RunRecord> records; // newest first, at most ten

    bool contains(unsigned long long id) const {
        for (const auto& record : records) if (record.state.runId == id) return true;
        return false;
    }
    bool add(const RunState& state, long long endedAt) {
        if (!state.runId || !state.valid() || !runFinished(state) ||
            endedAt <= 0 || contains(state.runId)) return false;
        records.insert(records.begin(), RunRecord{endedAt, state});
        if (records.size() > 10) records.pop_back();
        ++revision;
        return true;
    }
    std::string encode() const {
        std::ostringstream out;
        out << "CARDTOWER_HISTORY 1 " << revision << ' ' << records.size() << '\n';
        for (const auto& r : records) out << r.endedAt << ' ' << std::quoted(r.state.encode()) << '\n';
        out << "END";
        return out.str();
    }
    static bool decode(const std::string& data, RunArchive& out) {
        if (data.size() > 450000) return false;
        RunArchive candidate; std::istringstream in(data); std::string magic,end;
        int version=0; std::size_t count=0;
        if (!(in >> magic >> version >> candidate.revision >> count) ||
            magic!="CARDTOWER_HISTORY" || version!=1 || count>10) return false;
        for (std::size_t i=0;i<count;++i) {
            RunRecord r;std::string snapshot;
            if (!(in >> r.endedAt >> std::quoted(snapshot)) || r.endedAt<=0 ||
                !RunState::decode(snapshot,r.state) || !r.state.runId ||
                !runFinished(r.state) || candidate.contains(r.state.runId)) return false;
            candidate.records.push_back(r);
        }
        if (!(in >> end) || end!="END") return false;
        in >> std::ws; if (!in.eof()) return false;
        out=candidate;return true;
    }
};

inline std::string recordDate(long long epoch) {
    // Display in the user's China time, independent of the host time zone.
    std::time_t adjusted=static_cast<std::time_t>(epoch+8*60*60);
    auto date=std::gmtime(&adjusted);if(!date)return "";
    char result[32];std::strftime(result,sizeof(result),"%Y-%m-%d %H:%M",date);
    return result;
}
