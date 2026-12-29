#pragma once

#include "Character.h"

#include <memory>
#include <string>
#include <vector>

namespace spire {

// 编号写入存档后不能随意修改。
enum class RelicId {
    GuardianBadge = 0,
    PoisonBottle = 1,
    FortitudeCharm = 2,
    FeedbackCoil = 3
};

using RelicLog = std::vector<std::string>;

struct RelicInfo {
    RelicId id;
    std::string name;
    std::string description;
};

class Relic {
public:
    virtual ~Relic() = default;

    // 复制遗物，避免不同 RunState 共享可变对象。
    virtual std::unique_ptr<Relic> clone() const = 0;

    virtual RelicId id() const = 0;
    virtual std::string name() const = 0;
    virtual std::string description() const = 0;

    virtual void onBattleStart(Character&, RelicLog&) {}

    virtual void onCardPlayed(
        Character&,
        const CardDefinition&,
        Combatant*,
        RelicLog&) {}

    virtual void onTurnEnd(Character&, RelicLog&) {}

protected:
    void appendLog(
        RelicLog& log,
        const std::string& message) const;
};

class GuardianBadge final : public Relic {
public:
    // 每场战斗开始时获得的格挡，结算、日志和选角说明共用。
    static constexpr int kStartingBlock = 8;

    std::unique_ptr<Relic> clone() const override {
        return std::unique_ptr<Relic>(new GuardianBadge(*this));
    }

    RelicId id() const override {
        return RelicId::GuardianBadge;
    }

    std::string name() const override {
        return "守护徽章";
    }

    std::string description() const override;

    void onBattleStart(
        Character& owner,
        RelicLog& log) override;
};

class PoisonBottle final : public Relic {
public:
    // 毒牌额外施加的中毒层数，结算、日志和选角说明共用。
    static constexpr int kExtraPoison = 2;

    std::unique_ptr<Relic> clone() const override {
        return std::unique_ptr<Relic>(new PoisonBottle(*this));
    }

    RelicId id() const override {
        return RelicId::PoisonBottle;
    }

    std::string name() const override {
        return "淬毒瓶";
    }

    std::string description() const override;

    void onCardPlayed(
        Character& owner,
        const CardDefinition& card,
        Combatant* target,
        RelicLog& log) override;
};

class FortitudeCharm final : public Relic {
public:
    std::unique_ptr<Relic> clone() const override {
        return std::unique_ptr<Relic>(new FortitudeCharm(*this));
    }

    RelicId id() const override {
        return RelicId::FortitudeCharm;
    }

    std::string name() const override {
        return "坚守护符";
    }

    std::string description() const override;

    void onTurnEnd(
        Character& owner,
        RelicLog& log) override;
};

class FeedbackCoil final : public Relic {
public:
    // 打出格挡牌时追加的格挡，结算、日志和选角说明共用。
    static constexpr int kExtraBlock = 2;

    std::unique_ptr<Relic> clone() const override {
        return std::unique_ptr<Relic>(new FeedbackCoil(*this));
    }

    RelicId id() const override { return RelicId::FeedbackCoil; }
    std::string name() const override { return u8"回流线圈"; }
    std::string description() const override {
        return u8"打出带格挡的牌后，额外获得 " + std::to_string(kExtraBlock) + u8" 点格挡。";
    }

    void onCardPlayed(Character& owner, const CardDefinition& card,
                      Combatant*, RelicLog& log) override {
        if (!owner.isAlive() || card.block <= 0) return;
        owner.gainBlock(kExtraBlock);
        appendLog(log, u8"额外获得 " + std::to_string(kExtraBlock) + u8" 点格挡。");
    }
};
bool isValidRelicId(RelicId id);

const std::vector<RelicId>& allRelicIds();

std::unique_ptr<Relic> createRelic(RelicId id);

class RelicManager {
public:
    RelicManager() = default;

    RelicManager(const RelicManager& other);
    RelicManager& operator=(const RelicManager& other);

    RelicManager(RelicManager&&) noexcept = default;
    RelicManager& operator=(RelicManager&&) noexcept = default;

    bool equip(RelicId id);
    bool remove(RelicId id);
    bool hasRelic(RelicId id) const;

    void clear();

    std::size_t size() const {
        return relics_.size();
    }

    std::vector<RelicId> getRelicIds() const;
    std::vector<RelicInfo> getRelicInfos() const;

    // 先校验并构建新列表，失败时保留原有遗物。
    bool restore(const std::vector<RelicId>& ids);

    RelicLog onBattleStart(Character& owner);

    RelicLog onCardPlayed(
        Character& owner,
        const CardDefinition& card,
        Combatant* target);

    RelicLog onTurnEnd(Character& owner);

private:
    // 装备顺序就是同一事件下的触发顺序。
    std::vector<std::unique_ptr<Relic>> relics_;
};

} // namespace spire