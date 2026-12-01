#ifndef CHARACTER_H
#define CHARACTER_H

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace spire {

// 初始牌组中的卡牌定义。
// 战斗系统根据这些数据创建各自独立的卡牌实例。
struct CardDefinition {
    std::string id;
    std::string name;
    int energyCost;
    int damage;
    int block;
    int poison;
};

// 敌人和玩家均可继承此类，统一伤害、护盾和中毒规则。
class Combatant {
public:
    explicit Combatant(int maxHp)
        : maxHp_(maxHp), hp_(maxHp) {
        if (maxHp <= 0) {
            throw std::invalid_argument("最大生命值必须大于 0");
        }
    }

    virtual ~Combatant() = default;

    int hp() const { return hp_; }
    int maxHp() const { return maxHp_; }
    int block() const { return block_; }
    int poison() const { return poison_; }
    bool isAlive() const { return hp_ > 0; }

    void gainBlock(int amount) {
        if (isAlive() && amount > 0) {
            block_ += amount;
        }
    }

    void addPoison(int amount) {
        if (isAlive() && amount > 0) {
            poison_ += amount;
        }
    }

    // 不足指定层数时不修改状态。
    bool consumePoison(int amount) {
        if (!isAlive() || amount <= 0 || poison_ < amount) {
            return false;
        }

        poison_ -= amount;
        return true;
    }

    // 普通伤害先扣护盾，再扣生命；返回实际生命损失。
    int takeDamage(int amount) {
        if (!isAlive() || amount <= 0) {
            return 0;
        }

        const int absorbed = std::min(block_, amount);
        block_ -= absorbed;

        const int hpLoss = std::min(hp_, amount - absorbed);
        hp_ -= hpLoss;
        return hpLoss;
    }

    // 在中毒者自己的回合开始时调用一次：
    // 中毒绕过护盾，造成当前层数的伤害，然后减少一层。
    int resolvePoison() {
        if (!isAlive() || poison_ == 0) {
            return 0;
        }

        const int hpLoss = std::min(hp_, poison_);
        hp_ -= hpLoss;
        --poison_;
        return hpLoss;
    }

    void heal(int amount) {
        if (isAlive() && amount > 0) {
            hp_ += std::min(amount, maxHp_ - hp_);
        }
    }

protected:
    void retainBlock(int limit) {
        block_ = std::min(block_, std::max(0, limit));
    }

    void clearCombatStatus() {
        block_ = 0;
        poison_ = 0;
    }

private:
    int maxHp_;
    int hp_;
    int block_ = 0;
    int poison_ = 0;
};

// 供战斗系统记录日志、播放动画。
struct AttackResult {
    int baseDamage = 0;
    int bonusDamage = 0;
    int poisonConsumed = 0;
    int blockLost = 0;
    int hpLost = 0;
};

enum class CharacterType {
    Ironclad,
    Silent
};

class Character : public Combatant {
public:
    Character(const std::string& name, int maxHp)
        : Combatant(maxHp), name_(name) {}

    virtual CharacterType type() const = 0;
    virtual std::string mechanicDescription() const = 0;

    // 按值返回，两个玩家的初始牌组不会共享可变数据。
    // 仅在新冒险创建牌组时调用，不应在每场战斗重新覆盖牌组。
    virtual std::vector<CardDefinition> createInitialDeck() const = 0;

    const std::string& name() const { return name_; }
    int energy() const { return energy_; }
    int maxEnergy() const { return 3; }

    // 每场战斗开始时调用；保留冒险中的当前生命值。
    void beginBattle() {
        clearCombatStatus();
        energy_ = 0;
    }

    // 每个角色自己的回合开始时调用一次：
    // 先处理护盾保留，再结算中毒，存活时恢复能量。
    // 返回中毒造成的生命损失，便于记录战斗日志。
    int beginTurn() {
        energy_ = 0;
        if (!isAlive()) {
            return 0;
        }

        retainBlock(blockRetentionLimit());

        const int poisonDamage = resolvePoison();
        if (isAlive()) {
            energy_ = maxEnergy();
        }
        return poisonDamage;
    }

    void endTurn() {
        energy_ = 0;
        // 护盾保留至自己的下回合开始，期间可抵挡敌人攻击。
    }

    // 战斗系统完成回合、卡牌归属和目标校验后调用。
    // 能量不足时不修改状态。
    bool trySpendEnergy(int cost) {
        if (!isAlive() || cost < 0 || energy_ < cost) {
            return false;
        }

        energy_ -= cost;
        return true;
    }

    // 仅处理一次直接攻击的效果，不处理出牌或扣费。
    // 中毒伤害和反伤不要调用这里，以免触发攻击专属机制。
    AttackResult attack(Combatant& target, int baseDamage) {
        AttackResult result;

        if (!isAlive() || !target.isAlive() ||
            &target == this || baseDamage <= 0) {
            return result;
        }

        result.baseDamage = baseDamage;
        modifyAttack(target, result);

        const int oldBlock = target.block();
        result.hpLost = target.takeDamage(
            result.baseDamage + result.bonusDamage);
        result.blockLost = oldBlock - target.block();

        return result;
    }

protected:
    virtual int blockRetentionLimit() const {
        return 0;  // 默认在自己的回合开始时清空护盾。
    }

    virtual void modifyAttack(
        Combatant& /*target*/, AttackResult& /*result*/) {}

private:
    std::string name_;
    int energy_ = 0;
};

// 铁甲战士：高生命值，依靠护盾积累获得稳定防御。
class Ironclad final : public Character {
public:
    Ironclad() : Character("铁甲战士", 80) {}

    CharacterType type() const override {
        return CharacterType::Ironclad;
    }

    std::string mechanicDescription() const override {
        return "坚守：自己的回合开始时，最多保留 8 点护盾。";
    }

    std::vector<CardDefinition> createInitialDeck() const override {
        std::vector<CardDefinition> deck;

        // 4 张打击：1 能量，造成 6 点伤害。
        for (int i = 0; i < 4; ++i) {
            deck.push_back({
                "ironclad_strike", "打击", 1, 6, 0, 0
            });
        }

        // 4 张防御：1 能量，获得 5 点护盾。
        for (int i = 0; i < 4; ++i) {
            deck.push_back({
                "ironclad_defend", "防御", 1, 0, 5, 0
            });
        }

        deck.push_back({
            "ironclad_heavy_slash", "重斩", 2, 14, 0, 0
        });

        deck.push_back({
            "ironclad_fortify", "固守", 1, 0, 10, 0
        });

        return deck;
    }

protected:
    int blockRetentionLimit() const override {
        return 8;
    }
};

// 静默猎手：生命值较低，通过叠毒与消耗中毒选择输出时机。
class Silent final : public Character {
public:
    Silent() : Character("静默猎手", 70) {}

    CharacterType type() const override {
        return CharacterType::Silent;
    }

    std::string mechanicDescription() const override {
        return "毒刃：直接攻击前，若目标至少有 3 层中毒，"
               "消耗 3 层，使本次攻击增加 6 点伤害。";
    }

    std::vector<CardDefinition> createInitialDeck() const override {
        std::vector<CardDefinition> deck;

        // 4 张刺击：1 能量，造成 5 点伤害。
        for (int i = 0; i < 4; ++i) {
            deck.push_back({
                "silent_strike", "刺击", 1, 5, 0, 0
            });
        }

        // 4 张闪避：1 能量，获得 5 点护盾。
        for (int i = 0; i < 4; ++i) {
            deck.push_back({
                "silent_dodge", "闪避", 1, 0, 5, 0
            });
        }

        // 2 张淬毒：1 能量，施加 4 层中毒，不直接攻击。
        for (int i = 0; i < 2; ++i) {
            deck.push_back({
                "silent_poison", "淬毒", 1, 0, 0, 4
            });
        }

        return deck;
    }

protected:
    void modifyAttack(
        Combatant& target, AttackResult& result) override {
        if (target.consumePoison(3)) {
            result.poisonConsumed = 3;
            result.bonusDamage = 6;
        }
    }
};

// 角色选择界面调用；每次创建独立角色，适用于双人合作。
inline std::unique_ptr<Character> createCharacter(CharacterType type) {
    switch (type) {
        case CharacterType::Ironclad:
            return std::unique_ptr<Character>(new Ironclad());

        case CharacterType::Silent:
            return std::unique_ptr<Character>(new Silent());
    }

    throw std::invalid_argument("未知角色类型");
}

}  // namespace spire

#endif