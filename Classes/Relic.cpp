#include "Relic.h"
#include <algorithm>

#include <stdexcept>

namespace spire {

// ==================== 遗物公共功能 ====================

void Relic::appendLog(
    RelicLog& log,
    const std::string& message) const {

    log.push_back("【" + name() + "】" + message);
}

// ==================== 守护徽章 ====================

std::string GuardianBadge::description() const {
    return "每场战斗开始时获得 " + std::to_string(kStartingBlock) + " 点格挡。";
}

void GuardianBadge::onBattleStart(
    Character& owner,
    RelicLog& log) {

    if (!owner.isAlive()) {
        return;
    }

    owner.gainBlock(kStartingBlock);
    appendLog(log, "获得 " + std::to_string(kStartingBlock) + " 点格挡。");
}

// ==================== 淬毒瓶 ====================

std::string PoisonBottle::description() const {
    return "使用中毒牌后，向存活目标额外施加 " + std::to_string(kExtraPoison) + " 层中毒。";
}

void PoisonBottle::onCardPlayed(
    Character& owner,
    const CardDefinition& card,
    Combatant* target,
    RelicLog& log) {

    if (!owner.isAlive() ||
        card.poison <= 0 ||
        target == nullptr ||
        !target->isAlive()) {
        return;
    }

    target->addPoison(kExtraPoison);

    appendLog(
        log,
        "额外施加 " + std::to_string(kExtraPoison) + " 层中毒，当前中毒 " +
        std::to_string(target->poison()) +
        " 层。"
    );
}

// ==================== 坚守护符 ====================

std::string FortitudeCharm::description() const {
    return "自己的回合结束时获得 3 点格挡。";
}

void FortitudeCharm::onTurnEnd(
    Character& owner,
    RelicLog& log) {

    if (!owner.isAlive()) {
        return;
    }

    owner.gainBlock(3);
    appendLog(log, "获得 3 点格挡。");
}

// ==================== 遗物编号与工厂 ====================

const std::vector<RelicId>& allRelicIds() {
    static const std::vector<RelicId> ids = {
        RelicId::GuardianBadge, RelicId::PoisonBottle,
        RelicId::FortitudeCharm, RelicId::FeedbackCoil
    };
    return ids;
}

bool isValidRelicId(RelicId id) {
    const auto& ids = allRelicIds();
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

std::unique_ptr<Relic> createRelic(RelicId id) {
    switch (id) {
    case RelicId::GuardianBadge:
        return std::unique_ptr<Relic>(
            new GuardianBadge()
        );

    case RelicId::PoisonBottle:
        return std::unique_ptr<Relic>(
            new PoisonBottle()
        );

    case RelicId::FortitudeCharm:
        return std::unique_ptr<Relic>(
            new FortitudeCharm()
        );

    case RelicId::FeedbackCoil:
        return std::unique_ptr<Relic>(new FeedbackCoil());
    default:
        throw std::invalid_argument("未知遗物编号");
    }
}

// ==================== 管理器复制 ====================

// RunState 保存快照时需要复制遗物管理器。
// unique_ptr 不能直接复制，所以逐个 clone。
RelicManager::RelicManager(
    const RelicManager& other) {

    for (const auto& relic : other.relics_) {
        relics_.push_back(relic->clone());
    }
}

RelicManager& RelicManager::operator=(
    const RelicManager& other) {

    if (this != &other) {
        RelicManager copy(other);
        relics_.swap(copy.relics_);
    }

    return *this;
}

// ==================== 装备与查询 ====================

bool RelicManager::equip(RelicId id) {
    if (!isValidRelicId(id) || hasRelic(id)) {
        return false;
    }

    relics_.push_back(createRelic(id));
    return true;
}

bool RelicManager::remove(RelicId id) {
    for (auto it = relics_.begin();
         it != relics_.end();
         ++it) {

        if ((*it)->id() == id) {
            relics_.erase(it);
            return true;
        }
    }

    return false;
}

bool RelicManager::hasRelic(RelicId id) const {
    for (const auto& relic : relics_) {
        if (relic->id() == id) {
            return true;
        }
    }

    return false;
}

void RelicManager::clear() {
    relics_.clear();
}

std::vector<RelicId> RelicManager::getRelicIds() const {
    std::vector<RelicId> ids;

    ids.reserve(relics_.size());

    for (const auto& relic : relics_) {
        ids.push_back(relic->id());
    }

    return ids;
}

std::vector<RelicInfo> RelicManager::getRelicInfos() const {
    std::vector<RelicInfo> infos;

    infos.reserve(relics_.size());

    for (const auto& relic : relics_) {
        infos.push_back({
            relic->id(),
            relic->name(),
            relic->description()
        });
    }

    return infos;
}

// ==================== 存档恢复 ====================

bool RelicManager::restore(
    const std::vector<RelicId>& ids) {

    if (ids.size() > allRelicIds().size()) {
        return false;
    }

    // 使用临时管理器校验全部编号。
    // 失败时不改变当前遗物列表。
    RelicManager restored;

    for (RelicId id : ids) {
        // equip 同时拒绝未知编号和重复编号。
        if (!restored.equip(id)) {
            return false;
        }
    }

    relics_.swap(restored.relics_);
    return true;
}

// ==================== 战斗事件分发 ====================

RelicLog RelicManager::onBattleStart(
    Character& owner) {

    RelicLog log;

    if (!owner.isAlive()) {
        return log;
    }

    for (const auto& relic : relics_) {
        relic->onBattleStart(owner, log);
    }

    return log;
}

RelicLog RelicManager::onCardPlayed(
    Character& owner,
    const CardDefinition& card,
    Combatant* target) {

    RelicLog log;

    if (!owner.isAlive()) {
        return log;
    }

    for (const auto& relic : relics_) {
        relic->onCardPlayed(
            owner,
            card,
            target,
            log
        );
    }

    return log;
}

RelicLog RelicManager::onTurnEnd(
    Character& owner) {

    RelicLog log;

    if (!owner.isAlive()) {
        return log;
    }

    for (const auto& relic : relics_) {
        relic->onTurnEnd(owner, log);
    }

    return log;
}

} // namespace spire