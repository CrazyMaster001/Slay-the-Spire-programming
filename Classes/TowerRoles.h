#pragma once

#include "Character.h"

#include <algorithm>

// 角色编号会写进存档，数值含义不能随意调整。
// 新增角色时只能往后追加，避免旧存档被读成别的角色。
enum class TowerRole { Legacy = 0, Guardian = 1, Alchemist = 2, FaultBot = 3 };

// 根据角色编号创建对应的角色对象。
// 每次调用都会返回一个新对象，双人合作时两名玩家不会共享可变状态。
inline std::unique_ptr<spire::Character> makeTowerCharacter(TowerRole role) {
    switch (role) {
    case TowerRole::Guardian: return spire::createCharacter(spire::CharacterType::Ironclad);
    case TowerRole::Alchemist: return spire::createCharacter(spire::CharacterType::Silent);
    case TowerRole::FaultBot: return spire::createCharacter(spire::CharacterType::FaultBot);
    default: return nullptr;
    }
}

// 角色在界面上显示的名字。
inline const char* towerRoleName(TowerRole role) {
    switch (role) {
    case TowerRole::Guardian: return u8"守御者";
    case TowerRole::Alchemist: return u8"毒术师";
    case TowerRole::FaultBot: return u8"故障机器人";
    default: return u8"旅者";
    }
}

// 一个角色的全部静态数据，创建一次后整局冒险共享（只读）。
struct TowerLoadout {
    int maxHp;                                 // 冒险开始时的最大生命值
    int maxEnergy;                             // 每回合恢复的能量上限
    std::vector<spire::CardDefinition> cards;  // 卡牌库：初始牌与奖励牌的唯一定义
    std::vector<int> initialPile;              // 初始牌组，存 cards 的下标，允许重复
    std::vector<int> rewardPool;               // 战后奖励候选，存 cards 的下标，不重复
};

// 把某个角色的奖励牌追加进卡牌库，并登记到 rewardPool。
//
// 设计说明：
//   奖励牌只用于战后选牌，不会出现在初始牌组里。它们和初始牌放在
//   同一个 cards 数组中，这样战斗、存档、界面只需要维护一种“卡牌下标”，
//   不必为奖励牌单独写一套数据结构。
inline void appendRoleRewards(TowerRole role, TowerLoadout& loadout) {
    // 统一的登记入口：先记下新卡在库中的下标，再放入卡牌库，
    // 保证 rewardPool 里的下标永远指向正确的卡牌定义。
    const auto add = [&loadout](const spire::CardDefinition& card) {
        loadout.rewardPool.push_back(static_cast<int>(loadout.cards.size()));
        loadout.cards.push_back(card);
    };

    switch (role) {
    case TowerRole::Guardian:
        // 守护者（铁甲战士）的奖励牌偏向厚实护盾与稳定输出，
        // 与“回合开始保留护盾”的专属机制配合。
        add({"guardian_iron_wall", u8"铁壁", 2, 0, 16, 0});
        add({"guardian_cleave", u8"横扫", 1, 9, 0, 0});
        add({"guardian_slam", u8"猛击", 2, 13, 0, 0});
        add({"guardian_battle_cry", u8"战吼", 0, 0, 5, 0});
        break;

    case TowerRole::Alchemist:
        // 毒术师（静默猎手）的奖励牌围绕中毒层数设计，
        // 与“攻击时消耗中毒层数加伤”的毒刃机制形成联动。
        add({"alchemist_poison_blade", u8"毒刃", 1, 4, 0, 3});
        add({"alchemist_poison_cloud", u8"毒雾", 2, 0, 0, 6});
        add({"alchemist_dexterity", u8"灵巧", 1, 0, 9, 0});
        add({"alchemist_shadow_strike", u8"暗影突袭", 2, 12, 0, 0});
        break;

    case TowerRole::FaultBot:
        add({"bot_dynamo", u8"发电机", 1, 0, 8, 0});
        add({"bot_surge", u8"浪涌", 2, 10, 6, 0});
        add({"bot_spark", u8"火花", 0, 3, 0, 0});
        add({"bot_bridge", u8"电桥", 1, 6, 3, 0});
        break;
    default:
        // 旧存档可能带有 Legacy 角色；它没有专属奖励牌，保持空池即可。
        break;
    }
}

// 根据角色编号生成一份静态数据。
//
// cards 内部按卡牌 id 去重：同名的每一张牌在牌库里只存一份定义，
// initialPile 则按实际张数重复记录下标。例如 4 张“打击”在 cards 中
// 只有一份，但 initialPile 里会出现 4 次同一个下标。
inline TowerLoadout loadTowerRole(TowerRole role) {
    const auto character = makeTowerCharacter(role);
    if (!character) {
        // 没有对应角色（例如旧存档的 Legacy）时给一套最小可用的牌组，
        // 保证读档后仍能进入战斗，而不是直接崩溃。
        return {60, 3,
                {{"strike", u8"打击", 1, 6, 0, 0},
                 {"defend", u8"防御", 1, 0, 5, 0}},
                {0,0,0,0,0,1,1,1,1,1},
                {0, 1}};
    }

    TowerLoadout loadout{character->maxHp(), character->maxEnergy(), {}, {}, {}};

    // 逐个把初始牌组中的卡登记进卡牌库：
    //   existing 指向库中已有的同 id 卡牌；找不到时等于 end()，
    //   此时先 push_back 一份定义，再用它的下标记录到 initialPile。
    for (const auto& card : character->createInitialDeck()) {
        const auto existing = std::find_if(
            loadout.cards.begin(), loadout.cards.end(),
            [&card](const spire::CardDefinition& other) { return card.id == other.id; });
        // push_back 可能导致迭代器失效，扩容之前先保存下标。
        const auto index = static_cast<int>(existing - loadout.cards.begin());
        if (existing == loadout.cards.end()) {
            loadout.cards.push_back(card);
        }
        loadout.initialPile.push_back(index);
    }

    // 初始牌组构建完成后再追加奖励牌，避免奖励牌混进初始牌组。
    appendRoleRewards(role, loadout);
    return loadout;
}

// 按角色返回静态数据。使用函数内静态变量，保证每个角色只构建一次，
// 同时让返回值在整个程序运行期间保持稳定（界面可以长期持有引用）。
inline const TowerLoadout& towerLoadout(TowerRole role) {
    switch (role) {
    case TowerRole::Guardian: {
        static const auto data = loadTowerRole(TowerRole::Guardian);
        return data;
    }
    case TowerRole::Alchemist: {
        static const auto data = loadTowerRole(TowerRole::Alchemist);
        return data;
    }
    case TowerRole::FaultBot: {
        static const auto data = loadTowerRole(TowerRole::FaultBot);
        return data;
    }
    default: {
        static const auto data = loadTowerRole(TowerRole::Legacy);
        return data;
    }
    }
}
