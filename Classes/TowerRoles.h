// 防止此头文件在同一个编译单元中被重复包含。
#pragma once

// 引入角色类、角色类型和卡牌定义，供下面的角色创建和牌组构建使用。
#include "Character.h"

// 引入标准算法库，后面用 std::find_if 查找已有卡牌。
#include <algorithm>

// 角色编号会写进存档，数值含义不能随意调整。
// 新增角色时只能往后追加，避免旧存档被读成别的角色。
// 定义有作用域的角色枚举：0 是旧角色，1 是守御者，2 是毒术师，3 是故障机器人；数字写入存档，因此不能随意改动。
enum class TowerRole { Legacy = 0, Guardian = 1, Alchemist = 2, FaultBot = 3 };

// 根据角色编号创建对应的角色对象。
// 每次调用都会返回一个新对象，双人合作时两名玩家不会共享可变状态。
// 接收角色编号，通过 unique_ptr 返回新建角色对象的唯一所有权；调用者无需手动 delete。
inline std::unique_ptr<spire::Character> makeTowerCharacter(TowerRole role) {
    // 根据传入的 role 选择相应角色类型。
    switch (role) {
    // 如果选守御者，就调用工厂函数创建铁甲战士角色。
    case TowerRole::Guardian: return spire::createCharacter(spire::CharacterType::Ironclad);
    // 如果选毒术师，就创建静默猎手角色。
    case TowerRole::Alchemist: return spire::createCharacter(spire::CharacterType::Silent);
    // 如果选故障机器人，就创建对应的 FaultBot 角色。
    case TowerRole::FaultBot: return spire::createCharacter(spire::CharacterType::FaultBot);
    // Legacy 或其他未匹配编号没有对应的角色对象，返回空智能指针。
    default: return nullptr;
    // 角色类型选择结束。
    }
// 角色创建函数结束。
}

// 角色在界面上显示的名字。
// 接收角色编号，返回界面需要的名称；const char* 指向不可通过该指针修改的字符。
inline const char* towerRoleName(TowerRole role) {
    // 根据角色枚举选择显示文字。
    switch (role) {
    // 守御者对应的中文名称，u8 表示 UTF-8 编码的字符串字面量。
    case TowerRole::Guardian: return u8"守御者";
    // 毒术师对应的中文名称。
    case TowerRole::Alchemist: return u8"毒术师";
    // 故障机器人对应的中文名称。
    case TowerRole::FaultBot: return u8"故障机器人";
    // Legacy 等默认情况显示为旅者。
    default: return u8"旅者";
    // 角色名称选择结束。
    }
// 名称查询函数结束。
}

// 一个角色的全部静态数据，创建一次后整局冒险共享（只读）。
// 定义角色静态配置结构，将生命、能量、卡牌库及两类下标数组集中起来。
struct TowerLoadout {
    int maxHp;                                 // 冒险开始时的最大生命值
    int maxEnergy;                             // 每回合恢复的能量上限
    std::vector<spire::CardDefinition> cards;  // 卡牌库：初始牌与奖励牌的唯一定义
    std::vector<int> initialPile;              // 初始牌组，存 cards 的下标，允许重复
    std::vector<int> rewardPool;               // 战后奖励候选，存 cards 的下标，不重复
// 角色静态配置结构定义结束。
};

// 把某个角色的奖励牌追加进卡牌库，并登记到 rewardPool。
//
// 设计说明：
//   奖励牌只用于战后选牌，不会出现在初始牌组里。它们和初始牌放在
//   同一个 cards 数组中，这样战斗、存档、界面只需要维护一种“卡牌下标”，
//   不必为奖励牌单独写一套数据结构。
// 接收角色编号和配置对象引用，在原有配置中添加该角色的奖励牌。
inline void appendRoleRewards(TowerRole role, TowerLoadout& loadout) {
    // 统一的登记入口：先记下新卡在库中的下标，再放入卡牌库，
    // 保证 rewardPool 里的下标永远指向正确的卡牌定义。
    // 定义名为 add 的 Lambda；按引用捕获 loadout，传入卡牌定义的常量引用，直接修改原配置。
    const auto add = [&loadout](const spire::CardDefinition& card) {
        // 新卡尚未插入时，当前 cards.size() 恰好是它插入末尾后的下标；转换为 int 后放入奖励池。
        loadout.rewardPool.push_back(static_cast<int>(loadout.cards.size()));
        // 复制新卡定义到 cards 的末尾，使 rewardPool 中刚加入的下标确实指向它。
        loadout.cards.push_back(card);
    // Lambda 定义结束；后面调用 add(...) 即可登记一张奖励牌。
    };

    // 根据角色类型决定追加哪一组奖励卡。
    switch (role) {
    // 守御者使用偏向格挡或攻击的奖励组。
    case TowerRole::Guardian:
        // 守护者（铁甲战士）的奖励牌偏向厚实护盾与稳定输出，
        // 与“回合开始保留护盾”的专属机制配合。
        // 登记铁壁：消耗2能量，提供16格挡，无伤害和中毒。
        add({"guardian_iron_wall", u8"铁壁", 2, 0, 16, 0});
        // 登记横扫：消耗1能量，造成9点基础伤害。
        add({"guardian_cleave", u8"横扫", 1, 9, 0, 0});
        // 登记猛击：消耗2能量，造成13点基础伤害。
        add({"guardian_slam", u8"猛击", 2, 13, 0, 0});
        // 登记战吼：消耗0能量，提供5点格挡。
        add({"guardian_battle_cry", u8"战吼", 0, 0, 5, 0});
        // 守御者奖励登记结束，退出 switch，避免继续添加其他角色的牌。
        break;

    // 毒术师使用带中毒效果及生存能力的奖励组。
    case TowerRole::Alchemist:
        // 毒术师（静默猎手）的奖励牌围绕中毒层数设计，
        // 与“攻击时消耗中毒层数加伤”的毒刃机制形成联动。
        // 登记毒刃：消耗1能量，基础伤害4，施加3层中毒。
        add({"alchemist_poison_blade", u8"毒刃", 1, 4, 0, 3});
        // 登记毒雾：消耗2能量，直接伤害和格挡均为0，施加6层中毒。
        add({"alchemist_poison_cloud", u8"毒雾", 2, 0, 0, 6});
        // 登记灵巧：消耗1能量，提供9点格挡。
        add({"alchemist_dexterity", u8"灵巧", 1, 0, 9, 0});
        // 登记暗影突袭：消耗2能量，基础伤害12。
        add({"alchemist_shadow_strike", u8"暗影突袭", 2, 12, 0, 0});
        // 毒术师奖励登记结束，退出 switch。
        break;

    // 故障机器人使用自己的奖励组。
    case TowerRole::FaultBot:
        // 登记发电机：消耗1能量，提供8点格挡。
        add({"bot_dynamo", u8"发电机", 1, 0, 8, 0});
        // 登记浪涌：消耗2能量，造成10点基础伤害并提供6点格挡。
        add({"bot_surge", u8"浪涌", 2, 10, 6, 0});
        // 登记火花：消耗0能量，造成3点基础伤害。
        add({"bot_spark", u8"火花", 0, 3, 0, 0});
        // 登记电桥：消耗1能量，造成6点基础伤害并提供3点格挡。
        add({"bot_bridge", u8"电桥", 1, 6, 3, 0});
        // 故障机器人奖励登记结束，退出 switch。
        break;
    // 未匹配上述三个角色时进入默认分支。
    default:
        // 旧存档可能带有 Legacy 角色；它没有专属奖励牌，保持空池即可。
        // 此分支不追加专属奖励牌，直接退出 switch。
        break;
    // 奖励类型选择结束。
    }
// 奖励登记函数结束。
}

// 根据角色编号生成一份静态数据。
//
// cards 内部按卡牌 id 去重：同名的每一张牌在牌库里只存一份定义，
// initialPile 则按实际张数重复记录下标。例如 4 张“打击”在 cards 中
// 只有一份，但 initialPile 里会出现 4 次同一个下标。
// 根据角色编号构造一份独立的完整静态配置，并按值返回。
inline TowerLoadout loadTowerRole(TowerRole role) {
    // 用角色创建函数得到智能指针，auto 由返回类型推导，const 防止这份智能指针被重新赋值。
    const auto character = makeTowerCharacter(role);
    // 判断智能指针是否为空，即是否没有对应角色对象。
    if (!character) {
        // 没有对应角色（例如旧存档的 Legacy）时给一套最小可用的牌组，
        // 保证读档后仍能进入战斗，而不是直接崩溃。
        // 无对应角色则直接返回备用配置；前两个字段依次是60生命、3能量。
        return {60, 3,
                // 备用卡牌库的第0种卡是打击：1能量，6点基础伤害。
                {{"strike", u8"打击", 1, 6, 0, 0},
                 // 第1种卡是防御：1能量，5点格挡；两种定义共同组成 cards。
                 {"defend", u8"防御", 1, 0, 5, 0}},
                // 初始牌组由5张打击和5张防御组成，0、1分别指向 cards 中的两种定义。
                {0,0,0,0,0,1,1,1,1,1},
                // 把两种备用卡的下标0、1也放进 rewardPool；此处是直接返回的备用奖励池。
                {0, 1}};
    // 结束无有效角色对象时的备用分支。
    }

    // 从角色对象读取最大生命、最大能量，初始化 TowerLoadout；后三个 vector 先为空。
    TowerLoadout loadout{character->maxHp(), character->maxEnergy(), {}, {}, {}};

    // 逐个把初始牌组中的卡登记进卡牌库：
    //   existing 指向库中已有的同 id 卡牌；找不到时等于 end()，
    //   此时先 push_back 一份定义，再用它的下标记录到 initialPile。
    // 遍历角色工厂提供的初始牌组；每轮 card 引用其中一张卡牌的完整定义。
    for (const auto& card : character->createInitialDeck()) {
        // 调用 find_if，寻找牌库中第一张满足判断条件的卡牌，结果存入迭代器 existing。
        const auto existing = std::find_if(
            // 指定查找范围为 cards 的 begin() 到 end()，end() 本身不参与比较。
            loadout.cards.begin(), loadout.cards.end(),
            // Lambda 按引用捕获当前 card；只比较两张牌的 id，若相等则表示同种卡。
            [&card](const spire::CardDefinition& other) { return card.id == other.id; });
        // push_back 可能导致迭代器失效，扩容之前先保存下标。
        // 计算 existing 与 begin() 的距离，得到该卡下标；找不到时距离等于当前库大小，正好是新卡下标。
        const auto index = static_cast<int>(existing - loadout.cards.begin());
        // existing 等于 end() 意味着牌库中还没有这一 id 的卡牌。
        if (existing == loadout.cards.end()) {
            // 此时把这张卡的定义追加到 cards；可能引起扩容，所以前一行已保存下标。
            loadout.cards.push_back(card);
        // 结束新卡定义的登记判断；若已存在则复用原定义。
        }
        // 无论是否新卡，都把对应索引追加到 initialPile，记录一张实际拥有的牌。
        loadout.initialPile.push_back(index);
    // 所有初始牌遍历完成，相同 id 已共用一个卡牌定义。
    }

    // 初始牌组构建完成后再追加奖励牌，避免奖励牌混进初始牌组。
    // 使用角色专属奖励函数，在构建完初始牌之后才扩充牌库与奖励池。
    appendRoleRewards(role, loadout);
    // 返回构造好的配置，供后续游戏初始化、战斗及奖励选择使用。
    return loadout;
// 配置生成函数结束。
}

// 按角色返回静态数据。使用函数内静态变量，保证每个角色只构建一次，
// 同时让返回值在整个程序运行期间保持稳定（界面可以长期持有引用）。
// 根据角色编号返回静态配置的常量引用：不复制已有配置，调用者不能通过该引用修改它。
inline const TowerLoadout& towerLoadout(TowerRole role) {
    // 根据角色类型进入不同分支，每个分支有独立的静态配置对象。
    switch (role) {
    // 守御者分支开始；花括号为该分支的局部变量提供独立作用域。
    case TowerRole::Guardian: {
        // 第一次执行到此处才构建守御者配置，static 让 data 在程序运行期间保留。
        static const auto data = loadTowerRole(TowerRole::Guardian);
        // 直接返回这个配置的常量引用，不必重复调用 loadTowerRole。
        return data;
    // 守御者分支结束。
    }
    // 毒术师分支开始。
    case TowerRole::Alchemist: {
        // 第一次使用毒术师时建立其配置，后续直接复用同一个静态对象。
        static const auto data = loadTowerRole(TowerRole::Alchemist);
        // 返回毒术师静态配置的引用。
        return data;
    // 毒术师分支结束。
    }
    // 故障机器人分支开始。
    case TowerRole::FaultBot: {
        // 创建并长期保留故障机器人的配置，只在第一次进入时初始化。
        static const auto data = loadTowerRole(TowerRole::FaultBot);
        // 返回故障机器人静态配置的引用。
        return data;
    // 故障机器人分支结束。
    }
    // 其他编号进入默认分支。
    default: {
        // 仅首次需要时生成 Legacy 的备用配置，避免每次重新创建。
        static const auto data = loadTowerRole(TowerRole::Legacy);
        // 返回 Legacy 配置的常量引用。
        return data;
    // 默认分支结束。
    }
    // 角色选择逻辑结束。
    }
// towerLoadout 函数结束。
}
