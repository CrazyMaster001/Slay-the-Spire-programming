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
    int blockLost = 0;   // 目标损失的格挡
    int hpLost = 0;      // 目标实际损失的生命
    int blockSpent = 0;  // 攻击者主动消耗的格挡
};

enum class CharacterType {
    Ironclad,
    Silent,
    FaultBot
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
    // 守御者每回合可带入的格挡上限，选角说明也读取此值。
    static constexpr int kRetainedBlock = 8;

    Ironclad() : Character("铁甲战士", 80) {}

    CharacterType type() const override {
        return CharacterType::Ironclad;
    }

    std::string mechanicDescription() const override {
        return "坚守：自己的回合开始时，最多保留 " + std::to_string(kRetainedBlock) + " 点护盾。";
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
        return kRetainedBlock;
    }
};

// 静默猎手：生命值较低，通过叠毒与消耗中毒选择输出时机。
class Silent final : public Character {
public:
    // 毒刃的触发消耗和伤害奖励是两个独立的平衡参数。
    static constexpr int kPoisonCost = 3;
    static constexpr int kBonusDamage = 6;

    Silent() : Character("静默猎手", 70) {}

    CharacterType type() const override {
        return CharacterType::Silent;
    }

    std::string mechanicDescription() const override {
        const auto cost = std::to_string(kPoisonCost);
        return "毒刃：直接攻击前，若目标至少有 " + cost + " 层中毒，消耗 " +
               cost + " 层，使本次攻击增加 " + std::to_string(kBonusDamage) + " 点伤害。";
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
        if (target.consumePoison(kPoisonCost)) {
            result.poisonConsumed = kPoisonCost;
            result.bonusDamage = kBonusDamage;
        }
    }
};

// 故障机器人：在防御与消耗格挡强化攻击之间作出选择。
class FaultBot final : public Character {
public:
    static constexpr int cost = 5;
    static constexpr int bonus = 8;

    FaultBot()
        : Character(u8"故障机器人", 72) {}

    CharacterType type() const override {
        return CharacterType::FaultBot;
    }

    std::string mechanicDescription() const override {
        const auto required = std::to_string(cost);
        return u8"过载：攻击前若有至少 " + required + u8" 格挡，消耗 " +
               required + u8" 格挡，使本次攻击额外造成 " + std::to_string(bonus) + u8" 点伤害。";
    }

    std::vector<CardDefinition> createInitialDeck() const override {
        std::vector<CardDefinition> deck;

        // 3 张脉冲，基础攻击牌。
        deck.insert(
            deck.end(),
            3,
            CardDefinition{"bot_pulse", u8"脉冲", 1, 6, 0, 0}
        );

        // 3 张绝缘壳，配合回流线圈可获得 6 格挡。
        deck.insert(
            deck.end(),
            3,
            CardDefinition{"bot_shell", u8"绝缘壳", 1, 0, 4, 0}
        );

        // 2 张回路，先攻击再获得格挡。
        // 配合回流线圈可以为下一次攻击准备 5 格挡。
        deck.insert(
            deck.end(),
            2,
            CardDefinition{"bot_loop", u8"回路", 1, 4, 3, 0}
        );

        // 1 张强电弧，触发过载后造成 21 点伤害。
        deck.push_back({
            "bot_arc", u8"强电弧", 2, 13, 0, 0
        });

        // 1 张冷启动，零费启动过载机制。
        deck.push_back({
            "bot_boot", u8"冷启动", 0, 0, 3, 0
        });

        return deck;
    }

protected:
    // Character::attack 已经完成目标、生命与基础伤害校验。
    // 每次直接攻击最多触发一次过载。
    void modifyAttack(
        Combatant& /*target*/,
        AttackResult& result) override {

        if (block() < cost) {
            return;
        }

        // 使用 Combatant 已有的受保护接口扣除格挡。
        retainBlock(block() - cost);

        result.blockSpent = cost;
        result.bonusDamage += bonus;
    }
};

// 角色选择界面调用；每次创建独立角色，适用于双人合作。
inline std::unique_ptr<Character> createCharacter(CharacterType type) {
    switch (type) {
        case CharacterType::Ironclad:
            return std::unique_ptr<Character>(new Ironclad());

        case CharacterType::Silent:
            return std::unique_ptr<Character>(new Silent());

        case CharacterType::FaultBot:
            return std::unique_ptr<Character>(new FaultBot());
    }

    throw std::invalid_argument("未知角色类型");
}

}  // namespace spire

#endif