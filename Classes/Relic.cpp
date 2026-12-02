#include "Relic.h"

#include <stdexcept>

namespace spire {

void Relic::appendLog(
    RelicLog& log,
    const std::string& message) const {
    log.push_back("【" + name() + "】" + message);
}

std::string GuardianBadge::description() const {
    return "每场战斗开始时获得 8 点护盾。";
}

void GuardianBadge::onBattleStart(
    Character& owner,
    RelicLog& log) {
    owner.gainBlock(8);
    appendLog(log, owner.name() + "获得 8 点护盾。");
}

std::string PoisonBottle::description() const {
    return "使用中毒牌后，向存活的同一目标额外施加 2 层中毒。";
}

void PoisonBottle::onCardPlayed(
    Character&,
    const CardDefinition& card,
    Combatant* target,
    RelicLog& log) {
    if (card.poison <= 0 ||
        target == nullptr ||
        !target->isAlive()) {
        return;
    }

    target->addPoison(2);

    appendLog(
        log,
        "额外施加 2 层中毒，目标当前中毒：" +
        std::to_string(target->poison()) + "。"
    );
}

std::string FortitudeCharm::description() const {
    return "自己的回合结束时获得 3 点护盾。";
}

void FortitudeCharm::onTurnEnd(
    Character& owner,
    RelicLog& log) {
    owner.gainBlock(3);
    appendLog(log, owner.name() + "获得 3 点护盾。");
}

std::unique_ptr<Relic> createRelic(RelicId id) {
    switch (id) {
        case RelicId::GuardianBadge:
            return std::unique_ptr<Relic>(new GuardianBadge());

        case RelicId::PoisonBottle:
            return std::unique_ptr<Relic>(new PoisonBottle());

        case RelicId::FortitudeCharm:
            return std::unique_ptr<Relic>(new FortitudeCharm());
    }

    throw std::invalid_argument("未知遗物类型");
}

bool RelicManager::hasRelic(RelicId id) const {
    for (const auto& relic : relics_) {
        if (relic->id() == id) {
            return true;
        }
    }

    return false;
}

bool RelicManager::equip(RelicId id) {
    if (hasRelic(id)) {
        return false;
    }

    relics_.push_back(createRelic(id));
    return true;
}

std::vector<RelicInfo> RelicManager::getRelicInfos() const {
    std::vector<RelicInfo> infos;

    for (const auto& relic : relics_) {
        infos.push_back({
            relic->id(),
            relic->name(),
            relic->description()
        });
    }

    return infos;
}

RelicLog RelicManager::onBattleStart(Character& owner) {
    RelicLog log;

    if (owner.isAlive()) {
        for (const auto& relic : relics_) {
            relic->onBattleStart(owner, log);
        }
    }

    return log;
}

RelicLog RelicManager::onCardPlayed(
    Character& owner,
    const CardDefinition& card,
    Combatant* target) {
    RelicLog log;

    if (owner.isAlive()) {
        for (const auto& relic : relics_) {
            relic->onCardPlayed(owner, card, target, log);
        }
    }

    return log;
}

RelicLog RelicManager::onTurnEnd(Character& owner) {
    RelicLog log;

    if (owner.isAlive()) {
        for (const auto& relic : relics_) {
            relic->onTurnEnd(owner, log);
        }
    }

    return log;
}

} // namespace spire