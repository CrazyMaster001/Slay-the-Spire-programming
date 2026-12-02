#pragma once

#include "Character.h"

namespace spire {

enum class RelicId {
    GuardianBadge,
    PoisonBottle,
    FortitudeCharm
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

std::unique_ptr<Relic> createRelic(RelicId id);

class RelicManager {
public:
    bool equip(RelicId id);
    bool hasRelic(RelicId id) const;

    std::vector<RelicInfo> getRelicInfos() const;

    RelicLog onBattleStart(Character& owner);

    RelicLog onCardPlayed(
        Character& owner,
        const CardDefinition& card,
        Combatant* target);

    RelicLog onTurnEnd(Character& owner);

private:
    // vector 中的装备顺序就是同一时机的结算顺序。
    std::vector<std::unique_ptr<Relic>> relics_;
};

} // namespace spire