#pragma once

#include "Campaign.h"
#include "EnemyAI.h"
#include "TowerRoles.h"
#include "Relic.h"

#include <algorithm>
#include <chrono>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// 记录一局冒险的进度、牌组和战斗状态
struct RunState {
    // 数值写入存档，新增状态只能追加。
    enum View {
        Map,
        Fight,
        Camp,
        Result,
        Reward
    } view = Map;

    Campaign campaign;  // 地图进度，包括层数、路线和当前节点

    int hp = 60;  // 战斗中的生命值，结算后要同步到 campaign.hp
    int enemy = 42;  // 敌人剩余的生命值
    int block = 0;
    int energy = 3;
    int turn = 0;

    int enemyBlock = 0;
    int enemyStrength = 0;
    int enemyPoison = 0;
    int enemyVariant = 0;  // 0: original enemy, 1: ordinary shield sentry

    TowerRole role = TowerRole::Legacy;
    EnemyIntent intent;  // 敌人本回合准备执行的动作

    // 支持深拷贝，可以随 RunState 一起保存快照。
    spire::RelicManager relics;

    unsigned long long revision = 0;  // 存档的修订号
    unsigned long long runId = 0;  // 同一局共用这个编号，方便历史记录去重

    // 还没有编号时，用当前时间和随机数生成一个，0 留作未分配的标记
    void ensureRunId() {
        if (runId) {
            return;
        }
        const auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        runId = static_cast<unsigned long long>(now) ^
                (static_cast<unsigned long long>(rng()) << 32) ^ rng();
        if (!runId) {
            runId = 1;
        }
    }


    // 三个数组存的都是卡牌编号，分别对应抽牌堆、弃牌堆和手牌
    std::vector<int> drawPile;
    std::vector<int> discard;
    std::vector<int> hand;

    // 本局完整牌组。
    std::vector<int> deck;

    // 当前战后选牌候选。
    std::vector<int> reward;

    std::mt19937 rng{std::random_device{}()};  // 洗牌和抽取奖励共用，存档时也要保存它的状态

    static const std::size_t maxLogLines = 60;
    std::vector<std::string> log;

    // 日志只保留最近 60 条，超出时删掉最早的一条
    void logEvent(const std::string& text) {
        log.push_back(
            "[第 " + std::to_string(turn) + " 回合] " + text
        );

        if (log.size() > maxLogLines) {
            log.erase(log.begin());
        }
    }

    // 按角色取得只读配置，包括生命上限、初始牌组和奖励池
    const TowerLoadout& loadout() const {
        return towerLoadout(role);
    }

    // 为当前角色装备初始遗物
    void equipStartingRelic() {
        using spire::RelicId;
        switch (role) {
        case TowerRole::Guardian:  relics.equip(RelicId::GuardianBadge); break;
        case TowerRole::Alchemist: relics.equip(RelicId::PoisonBottle); break;
        case TowerRole::FaultBot:  relics.equip(RelicId::FeedbackCoil); break;
        default: break;
        }
    }

    // 临时角色用于执行遗物效果。
    // RunState 始终是实际战斗状态的来源。
    std::unique_ptr<spire::Character> makeRelicOwner() const {
        auto owner = makeTowerCharacter(role);

        // 兼容旧版 Legacy 角色。
        if (!owner) {
            owner = spire::createCharacter(
                spire::CharacterType::Ironclad
            );
        }

        // 先在空状态下初始化能量，再恢复生命和格挡。
        owner->beginTurn();
        owner->trySpendEnergy(owner->maxEnergy() - energy);

        // 先扣生命，避免恢复后的格挡抵消这次扣血。
        owner->takeDamage(owner->maxHp() - hp);
        owner->gainBlock(block);

        return owner;
    }

    // 遗物效果结算后，把临时角色的数值写回本局
    void syncRelicOwner(const spire::Character& owner) {
        hp = std::min(loadout().maxHp, owner.hp());
        campaign.hp = hp;

        block = owner.block();
        energy = owner.energy();
    }

    void appendRelicLog(const spire::RelicLog& events) {
        for (const auto& event : events) {
            logEvent(event);
        }
    }

    // 触发战斗开始时的遗物效果
    void applyBattleStartRelics() {
        if (hp <= 0) {
            return;
        }

        auto owner = makeRelicOwner();
        const auto events = relics.onBattleStart(*owner);

        syncRelicOwner(*owner);
        appendRelicLog(events);
    }

    // 出牌可能同时影响玩家和敌人，结算后两边都要更新
    void applyCardRelics(const spire::CardDefinition& card) {
        if (hp <= 0) {
            return;
        }

        auto owner = makeRelicOwner();

        // 用敌人的当前血量、护盾和中毒层数还原目标
        spire::Combatant target(campaign.enemyHp());
        target.takeDamage(target.maxHp() - enemy);
        target.gainBlock(enemyBlock);
        target.addPoison(enemyPoison);

        const auto events = relics.onCardPlayed(
            *owner,
            card,
            &target
        );

        syncRelicOwner(*owner);

        enemy = target.hp();
        enemyBlock = target.block();
        enemyPoison = target.poison();

        appendRelicLog(events);
    }

    // 双方都存活且仍在战斗中，才触发回合结束效果
    void applyTurnEndRelics() {
        if (view != Fight || hp <= 0 || enemy <= 0) {
            return;
        }

        auto owner = makeRelicOwner();
        const auto events = relics.onTurnEnd(*owner);

        syncRelicOwner(*owner);
        appendRelicLog(events);
    }

    // 在精英战完成、进入奖励界面前调用。
    bool awardEliteRelic() {
        if (campaign.current != Campaign::Elite ||
            campaign.active ||
            campaign.complete ||
            hp <= 0 ||
            enemy != 0) {
            return false;
        }

        if (!relics.equip(spire::RelicId::FortitudeCharm)) {
            return false;
        }

        logEvent("精英奖励：获得「坚守护符」");
        return true;
    }

    // 选定角色后，重新设置初始遗物、生命值、能量和牌组
    void chooseRole(TowerRole selected) {
        role = selected;

        relics.clear();
        equipStartingRelic();

        // 战斗和地图各自保存生命值，开局时都取同一份角色配置。
        hp = campaign.hp = loadout().maxHp;
        energy = loadout().maxEnergy;

        deck = loadout().initialPile;
        reward.clear();
    }

    // 进入新战斗，保留地图上的血量，重置上一场的战斗数据
    void beginFight() {
        hp = campaign.hp;
        enemy = campaign.enemyHp();
        // 普通战斗走中间列时遇到持盾哨兵
        enemyVariant = campaign.current == Campaign::Combat && campaign.lane == 1 ? 1 : 0;

        enemyBlock = 0;
        enemyStrength = 0;
        enemyPoison = 0;

        block = 0;
        turn = 0;

        // 复制一份牌组再洗牌，战斗中抽牌不会改变 deck
        drawPile = deck;
        discard.clear();
        hand.clear();
        reward.clear();
        log.clear();

        std::shuffle(drawPile.begin(), drawPile.end(), rng);

        logEvent(
            "战斗开始，敌人生命 " + std::to_string(enemy)
        );
    }

    // 开始玩家回合，先按角色规则处理格挡和能量
    void beginPlayerTurn() {
        ++turn;

        auto character = makeTowerCharacter(role);

        // 把上回合的格挡交给角色，由 beginTurn 决定保留多少
        if (character) {
            character->gainBlock(block);
            character->beginTurn();

            block = character->block();
            energy = character->energy();
        } else {
            block = 0;
            energy = loadout().maxEnergy;
        }

        // 首回合先处理角色格挡清理，再触发战斗开始遗物。
        // 读档只恢复状态，不会调用此方法重放遗物效果。
        if (turn == 1) {
            applyBattleStartRelics();
        }

        logEvent(
            "回合开始，能量 " + std::to_string(energy) +
            "，格挡 " + std::to_string(block)
        );
    }

    const char* enemyName() const {
        if (campaign.current == Campaign::Boss) {
            return u8"灰烬守卫";
        }
        if (campaign.current == Campaign::Elite) {
            return u8"精英守卫";
        }
        return enemyVariant ? u8"持盾哨兵" : u8"守塔者";
    }

    void updateEnemyIntent() {
        if (turn < 1 || hp <= 0 || enemy <= 0) {
            return;
        }
        // 半血临界点也进入狂暴。预告只更新意图，伤害留到敌方行动时结算。
        const auto next = planEnemy(campaign.current, turn, enemy <= campaign.enemyHp() / 2,
                                    enemyStrength, enemyVariant);
        // 只有意图发生变化时才写日志
        if (next.damage != intent.damage || next.hits != intent.hits ||
            next.guard != intent.guard || next.strengthGain != intent.strengthGain) {
            logEvent(std::string(enemyName()) + u8"意图更新：伤害 " + std::to_string(next.damage) +
                     u8" × " + std::to_string(next.hits) + u8"，护盾 " +
                     std::to_string(next.guard) + u8"，力量 " + std::to_string(next.strengthGain));
        }
        intent = next;
    }

    // 单人回合抽牌、手牌容量与存档校验共用同一个上限。
    static constexpr int kHandLimit = 5;

    // 手牌最多 5 张，返回这次实际抽到的张数
    int drawCards(int count) {
        int drawn = 0;
        while (drawn < count && hand.size() < kHandLimit) {
            // 抽牌堆用完后，将弃牌堆洗回去
            if (drawPile.empty() && !discard.empty()) {
                drawPile.swap(discard);
                std::shuffle(drawPile.begin(), drawPile.end(), rng);
                logEvent(u8"抽牌堆耗尽：弃牌堆洗入抽牌堆");
            }
            if (drawPile.empty()) {
                break;
            }
            // 从数组末尾取牌，取完后移出抽牌堆
            hand.push_back(drawPile.back());
            drawPile.pop_back();
            ++drawn;
        }
        if (drawn) {
            logEvent(u8"抽牌 " + std::to_string(drawn) + u8" 张");
        }
        if (drawn < count && hand.size() < kHandLimit) {
            logEvent(u8"抽牌堆与弃牌堆均为空，停止抽牌");
        }
        return drawn;
    }

    // index 是手牌位置，hand[index] 才是卡牌库下标，两者必须依次校验。
    bool canPlayCard(int index, std::string& reason) const {
        if (view != Fight || !campaign.active || turn < 1 || hp <= 0) {
            reason = u8"当前不在可出牌的玩家回合";
            return false;
        }
        if (enemy <= 0) {
            reason = u8"没有存活的敌方目标";
            return false;
        }
        if (index < 0 || index >= static_cast<int>(hand.size())) {
            reason = u8"这张牌不在你的手牌中";
            return false;
        }
        const int cardIndex = hand[index];
        // 牌库里有这张牌，还要确认本局确实拥有它
        if (cardIndex < 0 || cardIndex >= static_cast<int>(loadout().cards.size()) ||
            std::find(deck.begin(), deck.end(), cardIndex) == deck.end()) {
            reason = u8"卡牌不属于当前角色的牌组";
            return false;
        }
        if (energy < loadout().cards[cardIndex].energyCost) {
            reason = u8"能量不足";
            return false;
        }
        reason.clear();
        return true;
    }

    // 出牌失败时通过 reason 说明原因，成功时用 result 返回攻击结果
    bool playHandCard(int index, spire::AttackResult& result, std::string& reason) {
        if (!canPlayCard(index, reason)) {
            return false;
        }
        const int cardIndex = hand[index];
        result = applyPlayerCard(loadout().cards[cardIndex]);
        // 把卡牌编号放进弃牌堆，再按位置从手牌中删掉这一张
        discard.push_back(cardIndex);
        hand.erase(hand.begin() + index);
        // 敌人可能刚好降到半血，需要重新计算意图
        updateEnemyIntent();
        return true;
    }

    // 打乱奖励池的副本，最多取前 3 张作为候选
    void beginReward() {
        reward.clear();

        std::vector<int> candidates = loadout().rewardPool;
        std::shuffle(candidates.begin(), candidates.end(), rng);

        const std::size_t count =
            std::min<std::size_t>(3, candidates.size());

        reward.assign(
            candidates.begin(),
            candidates.begin() + count
        );

        view = Reward;
        logEvent("战斗胜利，获得选牌机会");
    }

    bool takeReward(int index) {
        if (view != Reward ||
            index < 0 ||
            index >= static_cast<int>(reward.size())) {
            return false;
        }

        // index 是选项位置，加入 deck 的是该位置对应的卡牌编号
        const int card = reward[index];

        deck.push_back(card);
        logEvent(
            "将「" + loadout().cards[card].name + "」加入牌组"
        );

        reward.clear();
        view = campaign.complete ? Result : Map;

        return true;
    }

    // 跳过奖励只清空候选，原牌组不变
    bool skipReward() {
        if (view != Reward) {
            return false;
        }

        reward.clear();
        view = campaign.complete ? Result : Map;

        return true;
    }

    // 检查这一局的各项数据能否互相对应
    bool valid() const {
        const auto& c = campaign;
        if (!c.routeValid()) {
            return false;
        }

        if (enemyVariant < 0 || enemyVariant > 1) {
            return false;
        }

        if (role < TowerRole::Legacy || role > TowerRole::FaultBot) return false;

        if (deck.size() > 100 || reward.size() > 3) {
            return false;
        }

        for (int card : deck) {
            if (card < 0 ||
                static_cast<std::size_t>(card) >=
                    loadout().cards.size()) {
                return false;
            }
        }

        // 奖励候选必须来自当前角色的奖励池
        for (int card : reward) {
            if (std::find(
                    loadout().rewardPool.begin(),
                    loadout().rewardPool.end(),
                    card) == loadout().rewardPool.end()) {
                return false;
            }
        }

        // 离开奖励界面就要清空候选，选牌时则至少要有一张
        if (view != Reward && !reward.empty()) {
            return false;
        }

        if (view == Reward &&
            (c.complete || hp <= 0 || reward.empty())) {
            return false;
        }

        // 检查双方的数值范围，生命和能量上限由角色决定
        if (c.hp < 0 ||
            c.hp > loadout().maxHp ||
            c.floor < 0 ||
            c.floor > Campaign::floors ||
            c.lane < -1 ||
            c.lane >= Campaign::kLaneCount ||
            c.victories < 0 ||
            c.victories > Campaign::floors ||
            c.current < Campaign::Combat ||
            c.current > Campaign::Boss ||
            hp < 0 ||
            hp > loadout().maxHp ||
            enemy < 0 ||
            enemy > 60 ||
            block < 0 ||
            block > 1000 ||
            energy < 0 ||
            energy > loadout().maxEnergy ||
            turn < 0 ||
            turn > 100000 ||
            enemyBlock < 0 ||
            enemyBlock > 30 ||
            enemyStrength < 0 ||
            enemyStrength > 50 ||
            enemyPoison < 0 ||
            enemyPoison > 1000 ||
            !intent.valid()) {
            return false;
        }

        // 走完 5 层才算通关，只有战斗和营火界面处于节点中
        if (c.complete != (c.floor == Campaign::floors) ||
            c.active != (view == Fight || view == Camp)) {
            return false;
        }

        if (view == Result && !c.complete) {
            return false;
        }

        if (view == Map && (c.complete || c.hp == 0)) {
            return false;
        }

        // 当前节点要和地图上记录的行列对应
        if (c.active &&
            (c.lane < 0 ||
             c.floor >= Campaign::floors ||
             c.current != c.node(c.floor, c.lane))) {
            return false;
        }

        if (view == Camp &&
            (c.current != Campaign::Rest || c.hp == 0)) {
            return false;
        }

        if (view == Fight) {
            if (deck.empty()) {
                return false;
            }

            // 战斗中两处生命值要一致，手牌也不能超过 5 张
            if (c.current == Campaign::Rest ||
                hp != c.hp ||
                turn < 1 ||
                enemy > c.enemyHp() ||
                hand.size() > kHandLimit) {
                return false;
            }

            // 三个牌堆的并集必须恰好等于本局牌组。
            auto remaining = deck;

            // 每找到一张就从副本中删掉一次，这样重复牌的张数也能核对
            for (const auto* pile : {&drawPile, &discard, &hand}) {
                for (int card : *pile) {
                    const auto match = std::find(
                        remaining.begin(),
                        remaining.end(),
                        card
                    );

                    // 找不到说明牌堆里多了一张，或出现了不属于本局的牌
                    if (match == remaining.end()) {
                        return false;
                    }

                    remaining.erase(match);
                }
            }

            // 副本中还有剩余，说明三个牌堆合起来少了牌
            if (!remaining.empty()) {
                return false;
            }
        }

        return true;
    }

    // 按固定顺序把本局状态写成字符串，读档时按同样的顺序取出
    std::string encode() const {
        std::ostringstream s;

        // 版本 9 追加普通敌人类型，保留旧存档已有意图。
        const int version = 9;

        s << "CARDTOWER " << version << ' '
          << revision << ' '
          << int(view) << ' '
          << campaign.hp << ' '
          << campaign.floor << ' '
          << campaign.lane << ' '
          << campaign.victories << ' '
          << campaign.active << ' '
          << campaign.complete << ' '
          << int(campaign.current) << ' '
          << hp << ' '
          << enemy << ' '
          << block << ' '
          << energy << ' '
          << turn << ' ';

        s << enemyBlock << ' '
          << enemyStrength << ' '
          << intent.damage << ' '
          << intent.hits << ' '
          << intent.guard << ' '
          << intent.strengthGain << ' ';

        s << int(role) << ' '
          << enemyPoison << ' ';

        // 每个牌堆先写张数，再依次写卡牌编号
        for (const auto* pile : {&drawPile, &discard, &hand}) {
            s << pile->size() << ' ';

            for (int value : *pile) {
                s << value << ' ';
            }
        }

        s << deck.size() << ' ';
        for (int value : deck) {
            s << value << ' ';
        }

        s << reward.size() << ' ';
        for (int value : reward) {
            s << value << ' ';
        }

        // 保存随机数生成器的当前状态，读档后从这里接着生成
        s << rng << ' ';

        s << log.size() << ' ';

        for (const auto& line : log) {
            std::string token = line;

            // 用 0x1F 暂时代替空格，避免读档时一条日志被拆开
            std::replace(
                token.begin(),
                token.end(),
                ' ',
                '\x1f'
            );

            s << token << ' ';
        }

        // 当前遗物没有内部计数，保存编号和顺序即可。
        const auto ids = relics.getRelicIds();

        s << ids.size() << ' ';
        for (auto id : ids) {
            s << static_cast<int>(id) << ' ';
        }

        // 地图布局和实际走过的路线分开保存
        s << static_cast<int>(campaign.generated) << ' ';
        for (const auto& row : campaign.layout) {
            for (auto node : row) {
                s << static_cast<int>(node) << ' ';
            }
        }
        for (int lane : campaign.path) {
            s << lane << ' ';
        }
        s << runId << ' ' << enemyVariant << ' ';
        s << "END";
        return s.str();
    }

    // 尝试恢复一局游戏，全部检查通过后才更新 out
    static bool decode(const std::string& data, RunState& out) {
        if (data.size() > 40000) {
            return false;
        }

        // 先读到临时对象 t，读档中途失败不会覆盖原来的状态
        RunState t;
        std::istringstream s(data);

        std::string magic;
        std::string end;

        int version = 0;
        int v = 0;
        int n = 0;

        // 检查存档标识和版本，避免按错误的格式继续读取
        if (!(s >> magic >> version) ||
            magic != "CARDTOWER" ||
            version < 1 ||
            version > 9) {
            return false;
        }

        if (!(s >> t.revision >> v) || v < 0 || v > 4) {
            return false;
        }

        // 第 5 版才加入选牌界面，旧版本的界面编号最大为 3
        if (version < 5 && v > 3) {
            return false;
        }

        t.view = View(v);

        if (!(s >> t.campaign.hp
                >> t.campaign.floor
                >> t.campaign.lane
                >> t.campaign.victories
                >> t.campaign.active
                >> t.campaign.complete
                >> n) ||
            n < 0 || n > 3) {
            return false;
        }

        t.campaign.current = static_cast<Campaign::Node>(n);

        if (!(s >> t.hp
                >> t.enemy
                >> t.block
                >> t.energy
                >> t.turn)) {
            return false;
        }

        // 从第 2 版开始直接读取敌人意图，第 1 版按旧伤害公式补回
        if (version >= 2) {
            if (!(s >> t.enemyBlock
                    >> t.enemyStrength
                    >> t.intent.damage
                    >> t.intent.hits
                    >> t.intent.guard
                    >> t.intent.strengthGain)) {
                return false;
            }
        } else if (t.view == Fight) {
            t.intent.damage = t.campaign.damage(t.turn);
            t.intent.hits = 1;
        }

        if (version >= 3) {
            if (!(s >> v >> t.enemyPoison) ||
                v < static_cast<int>(TowerRole::Legacy) ||
                v > static_cast<int>(TowerRole::FaultBot)) return false;
            t.role = static_cast<TowerRole>(v);
        }

        // 先确定角色，再按该角色的牌库范围检查每张牌的编号
        for (auto* pile : {&t.drawPile, &t.discard, &t.hand}) {
            if (!(s >> n) || n < 0 || n > 100) {
                return false;
            }

            for (int i = 0; i < n; ++i) {
                if (!(s >> v) ||
                    v < 0 ||
                    static_cast<std::size_t>(v) >=
                        t.loadout().cards.size()) {
                    return false;
                }

                pile->push_back(v);
            }
        }

        // 第 5 版开始单独保存完整牌组和待选奖励
        if (version >= 5) {
            if (!(s >> n) || n < 0 || n > 100) {
                return false;
            }

            for (int i = 0; i < n; ++i) {
                if (!(s >> v) ||
                    v < 0 ||
                    static_cast<std::size_t>(v) >=
                        t.loadout().cards.size()) {
                    return false;
                }

                t.deck.push_back(v);
            }

            if (!(s >> n) || n < 0 || n > 3) {
                return false;
            }

            for (int i = 0; i < n; ++i) {
                if (!(s >> v) ||
                    std::find(
                        t.loadout().rewardPool.begin(),
                        t.loadout().rewardPool.end(),
                        v) == t.loadout().rewardPool.end()) {
                    return false;
                }

                t.reward.push_back(v);
            }
        } else {
            // 旧版把三个牌堆合起来还原牌组，合并后为空就使用初始牌组
            for (const auto* pile :
                 {&t.drawPile, &t.discard, &t.hand}) {

                t.deck.insert(
                    t.deck.end(),
                    pile->begin(),
                    pile->end()
                );
            }

            if (t.deck.empty()) {
                t.deck = t.loadout().initialPile;
            }
        }

        try {
            if (!(s >> t.rng)) {
                return false;
            }
        } catch (const std::exception&) {
            return false;
        }

        if (version >= 4) {
            std::size_t count = 0;

            if (!(s >> count) || count > maxLogLines) {
                return false;
            }

            for (std::size_t i = 0; i < count; ++i) {
                std::string token;

                if (!(s >> token) || token.size() > 300) {
                    return false;
                }

                // 将写入时替换的空格还原
                std::replace(
                    token.begin(),
                    token.end(),
                    '\x1f',
                    ' '
                );

                t.log.push_back(token);
            }
        }

        // 从第 6 版开始，按存档中的编号顺序恢复遗物
        if (version >= 6) {
            std::size_t count = 0;

            if (!(s >> count) ||
                count > spire::allRelicIds().size()) {
                return false;
            }

            std::vector<spire::RelicId> ids;

            for (std::size_t i = 0; i < count; ++i) {
                int id = -1;

                if (!(s >> id)) {
                    return false;
                }

                ids.push_back(
                    static_cast<spire::RelicId>(id)
                );
            }

            if (!t.relics.restore(ids)) {
                return false;
            }
        } else {
            // 旧存档补发角色起始遗物，但不重放战斗开始效果。
            t.equipStartingRelic();
        }

        // 从第 7 版起保存地图和路径。先校验整数范围，再转为节点枚举。
        if (version >= 7) {
            int generated = -1;
            if (!(s >> generated) || generated < 0 || generated > 1) {
                return false;
            }
            t.campaign.generated = generated != 0;
            for (auto& row : t.campaign.layout) {
                for (auto& node : row) {
                    int value = -1;
                    if (!(s >> value) || value < Campaign::Combat || value > Campaign::Boss) {
                        return false;
                    }
                    node = static_cast<Campaign::Node>(value);
                }
            }
            for (int& lane : t.campaign.path) {
                if (!(s >> lane)) {
                    return false;
                }
            }
        } else {
            // 老存档只记录最近的位置，不补造之前的路线。
            const int row = t.campaign.positionRow();
            if (row >= 0 && row < Campaign::floors) {
                t.campaign.path[row] = t.campaign.lane;
            }
        }

        // 第 8 版增加单局编号，第 9 版增加普通敌人的变体编号
        if (version >= 8 && !(s >> t.runId)) {
            return false;
        }
        if (version >= 9 && !(s >> t.enemyVariant)) {
            return false;
        }

        // 检查结束标记和整局状态，END 后只允许有空白字符
        if (!(s >> end) || end != "END" || !t.valid()) {
            return false;
        }

        s >> std::ws;

        if (!s.eof()) {
            return false;
        }

        out = t;
        return true;
    }

    // 敌方护盾先抵消伤害，返回实际扣掉的生命值
    int hitEnemy(int damage) {
        const int absorbed = std::min(enemyBlock, damage);
        enemyBlock -= absorbed;

        const int loss = std::min(enemy, damage - absorbed);
        enemy -= loss;

        return loss;
    }

    // 结算卡牌效果和能量消耗，手牌的移动由 playHandCard 处理
    spire::AttackResult applyPlayerCard(
        const spire::CardDefinition& card) {

        spire::AttackResult result;

        logEvent("打出「" + card.name + "」");

        auto character = makeTowerCharacter(role);

        if (character) {
            spire::Combatant target(campaign.enemyHp());

            target.takeDamage(campaign.enemyHp() - enemy);
            target.gainBlock(enemyBlock);
            target.addPoison(enemyPoison);

            // 先恢复出牌前的格挡，再攻击。混合牌不能用自身提供的格挡触发本次过载。
            character->gainBlock(block);
            result = character->attack(target, card.damage);
            if (result.blockSpent) {
                logEvent(u8"过载消耗 " + std::to_string(result.blockSpent) +
                         u8" 格挡，伤害 +" + std::to_string(result.bonusDamage));
            }
            // 先结算本次攻击，再叠加这张牌新施加的中毒
            target.addPoison(card.poison);

            enemy = target.hp();
            enemyBlock = target.block();
            enemyPoison = target.poison();

            character->gainBlock(card.block);
            block = character->block();
        } else {
            // 旧版角色直接计算伤害和格挡，用前后差值求敌人损失的护盾
            const int previousBlock = enemyBlock;

            result.hpLost = hitEnemy(card.damage);
            result.blockLost = previousBlock - enemyBlock;

            block += card.block;
        }

        energy -= card.energyCost;

        if (result.hpLost) {
            logEvent(
                "造成 " + std::to_string(result.hpLost) +
                " 点伤害"
            );
        }

        if (result.blockLost) {
            logEvent(
                "敌人护盾抵挡 " +
                std::to_string(result.blockLost) + " 点"
            );
        }

        if (result.poisonConsumed) {
            logEvent(
                "毒刃消耗中毒，额外 " +
                std::to_string(result.bonusDamage) + " 点伤害"
            );
        }

        if (card.block) {
            logEvent(
                "获得 " + std::to_string(card.block) +
                " 点格挡"
            );
        }

        if (card.poison) {
            logEvent(
                "施加 " + std::to_string(card.poison) +
                " 层中毒"
            );
        }

        // 卡牌本体与扣费完成后触发遗物。
        applyCardRelics(card);

        return result;
    }

    // 单独结算毒伤，更新敌人血量和剩余中毒层数
    int resolveEnemyPoison() {
        if (!enemyPoison || !enemy) {
            return 0;
        }

        spire::Combatant target(campaign.enemyHp());

        target.takeDamage(campaign.enemyHp() - enemy);
        target.addPoison(enemyPoison);

        const int loss = target.resolvePoison();

        enemy = target.hp();
        enemyPoison = target.poison();

        if (loss) {
            logEvent(
                "敌人受到 " + std::to_string(loss) +
                " 点毒伤，剩余中毒 " +
                std::to_string(enemyPoison) + " 层"
            );
        }

        return loss;
    }

    // 执行已经生成的敌人意图，返回玩家实际损失的生命值
    int resolveEnemy() {
        if (hp <= 0 || enemy <= 0) {
            return 0;
        }

        enemyBlock = 0;
        const int before = hp;

        // 每一击都用剩余格挡抵消伤害，玩家死亡就停止连击
        for (int hit = 0; hit < intent.hits && hp > 0; ++hit) {
            const int absorbed = std::min(block, intent.damage);

            block -= absorbed;
            hp = std::max(0, hp - (intent.damage - absorbed));
        }

        // 攻击结束后再获得本次护盾和力量，力量最多累积到 50
        enemyBlock = intent.guard;
        enemyStrength = std::min(
            50,
            enemyStrength + intent.strengthGain
        );

        campaign.hp = hp;

        const int dealt = before - hp;

        if (intent.hits) {
            logEvent(
                "敌人攻击 " + std::to_string(intent.hits) +
                " 次，你受到 " + std::to_string(dealt) +
                " 点伤害"
            );
        }

        if (intent.guard) {
            logEvent(
                "敌人获得 " + std::to_string(intent.guard) +
                " 点格挡"
            );
        }

        if (intent.strengthGain) {
            logEvent(
                "敌人力量 +" +
                std::to_string(intent.strengthGain)
            );
        }

        return dealt;
    }
};

// 原有存档自测。
inline int saveStateSelfTest() {
    // 自测返回 0 表示通过，其他返回值用来定位失败的检查
    RunState s, t;

    s.campaign.enter(1);
    s.view = RunState::Fight;
    s.turn = 3;

    s.hp = s.campaign.hp = 23;
    s.enemy = 12;
    s.block = 5;
    s.energy = 1;

    s.drawPile = {0, 0, 1};
    s.hand = {0, 1};
    s.discard = {0, 0, 1, 1, 1};
    s.revision = 42;
    s.deck = s.loadout().initialPile;

    s.logEvent("测试日志：中文与 空格 都要还原");

    // 读档后重新编码应与原文相同，下一次生成的随机数也应一致
    if (!RunState::decode(s.encode(), t) ||
        s.encode() != t.encode() ||
        s.rng() != t.rng()) {
        return 20;
    }

    if (t.log.size() != 1 || t.log[0] != s.log[0]) {
        return 28;
    }

    if (t.deck != s.deck || !t.reward.empty()) {
        return 29;
    }

    if (RunState::decode("CARDTOWER 99", t) ||
        RunState::decode(s.encode() + " garbage", t)) {
        return 21;
    }

    // 分别模拟手牌多一张、能量超上限和两处生命值不一致
    auto bad = s;
    bad.hand.push_back(0);
    if (RunState::decode(bad.encode(), t)) return 22;

    bad = s;
    bad.energy = 4;
    if (RunState::decode(bad.encode(), t)) return 23;

    bad = s;
    bad.campaign.hp = 24;
    if (RunState::decode(bad.encode(), t)) return 24;

    // 每隔 97 个字符截断一次，检查不完整的存档是否会被拒绝
    for (std::size_t i = 0; i < s.encode().size(); i += 97) {
        if (RunState::decode(s.encode().substr(0, i), t)) {
            return 25;
        }
    }

    // 在营火中存档，读档后应能继续休息并回到地图
    RunState camp;
    camp.campaign.enter(0);
    camp.campaign.completeBattle(true);
    camp.campaign.enter(0);
    camp.view = RunState::Camp;

    if (!RunState::decode(camp.encode(), t) ||
        !t.campaign.rest()) {
        return 26;
    }

    t.view = RunState::Map;

    if (!RunState::decode(t.encode(), camp)) {
        return 27;
    }

    return 0;
}

// 原有敌人行为自测。
inline int enemySelfTest() {
    const auto multi = planEnemy(
        Campaign::Elite, 1, false, 0
    );

    if (multi.damage != 5 || multi.hits != 2) {
        return 50;
    }

    // 精英每击 5 点，连击两次。7 点格挡挡住第一击后还剩 2 点，最后扣 3 点血
    RunState s;
    s.hp = 60;
    s.block = 7;
    s.intent = multi;

    if (s.resolveEnemy() != 3 ||
        s.block != 0 ||
        s.hp != 57) {
        return 51;
    }

    // 精英获得 8 点护盾。连续受到两次 6 点攻击，第二次才会扣 4 点血
    s.intent = planEnemy(Campaign::Elite, 2, false, 0);
    s.resolveEnemy();

    if (s.enemyBlock != 8 ||
        s.enemyStrength != 1 ||
        s.hitEnemy(6) != 0 ||
        s.enemyBlock != 2) {
        return 52;
    }

    if (s.hitEnemy(6) != 4 || s.enemyBlock != 0) {
        return 53;
    }

    // 首领重击 14 点，狂暴和力量各加 2 点，合计 18 点
    s.block = 100;
    s.intent = planEnemy(Campaign::Boss, 3, true, 2);

    if (s.intent.damage != 18 || s.resolveEnemy() != 0) {
        return 54;
    }

    s.enemy = 0;
    s.intent = multi;

    const int previousHp = s.hp;

    if (s.resolveEnemy() != 0 || s.hp != previousHp) {
        return 55;
    }

    RunState fixture;
    fixture.campaign.enter(1);
    fixture.view = RunState::Fight;
    fixture.turn = 1;
    fixture.enemy = fixture.campaign.enemyHp();
    fixture.intent = multi;
    fixture.enemyBlock = 6;
    fixture.enemyStrength = 2;
    fixture.hand = {0, 0, 0, 0, 0};
    fixture.drawPile = {1, 1, 1, 1, 1};
    fixture.deck = fixture.loadout().initialPile;

    RunState restored;

    if (!RunState::decode(fixture.encode(), restored) ||
        restored.encode() != fixture.encode()) {
        return 56;
    }

    // 手动拼出第 1 版存档，检查能否补回旧版的敌人意图
    std::ostringstream legacy;

    legacy << "CARDTOWER 1 "
           << fixture.revision << ' '
           << int(fixture.view) << ' '
           << fixture.campaign.hp << ' '
           << fixture.campaign.floor << ' '
           << fixture.campaign.lane << ' '
           << fixture.campaign.victories << ' '
           << fixture.campaign.active << ' '
           << fixture.campaign.complete << ' '
           << int(fixture.campaign.current) << ' '
           << fixture.hp << ' '
           << fixture.enemy << ' '
           << fixture.block << ' '
           << fixture.energy << ' '
           << fixture.turn << ' ';

    for (const auto* pile :
         {&fixture.drawPile, &fixture.discard, &fixture.hand}) {

        legacy << pile->size() << ' ';

        for (int value : *pile) {
            legacy << value << ' ';
        }
    }

    legacy << fixture.rng << " END";

    if (!RunState::decode(legacy.str(), restored) ||
        restored.intent.damage != fixture.campaign.damage(1) ||
        restored.intent.hits != 1) {
        return 57;
    }

    return 0;
}

// 原有战后选牌自测。
inline int rewardSelfTest() {
    RunState s;
    s.chooseRole(TowerRole::Guardian);

    if (s.deck != s.loadout().initialPile) return 60;

    s.campaign.enter(0);
    s.view = RunState::Fight;
    s.beginFight();
    s.enemy = 0;
    s.campaign.hp = s.hp;

    if (!s.campaign.completeBattle(true)) return 61;

    s.beginReward();

    if (s.view != RunState::Reward ||
        s.reward.size() != 3) {
        return 62;
    }

    // 检查三张候选都来自奖励池，并且彼此不重复
    for (int i = 0; i < 3; ++i) {
        if (std::find(
                s.loadout().rewardPool.begin(),
                s.loadout().rewardPool.end(),
                s.reward[i]) == s.loadout().rewardPool.end()) {
            return 63;
        }

        for (int j = 0; j < i; ++j) {
            if (s.reward[i] == s.reward[j]) return 64;
        }
    }

    // 选牌前存档，读档后候选牌的顺序也要保持不变
    RunState restored;

    if (!RunState::decode(s.encode(), restored)) return 65;

    if (restored.view != RunState::Reward ||
        restored.reward != s.reward ||
        restored.deck != s.deck) {
        return 66;
    }

    // 选第二张，检查它是否追加到了牌组末尾
    const int chosen = restored.reward[1];

    if (!restored.takeReward(1) ||
        restored.view != RunState::Map) {
        return 67;
    }

    if (restored.deck.size() != s.deck.size() + 1 ||
        restored.deck.back() != chosen) {
        return 68;
    }

    if (!RunState::decode(restored.encode(), s)) return 69;
    if (s.deck != restored.deck) return 70;

    // 换一个角色测试跳过奖励，牌组内容应保持不变
    RunState skip;
    skip.chooseRole(TowerRole::Alchemist);
    skip.campaign.enter(0);
    skip.view = RunState::Fight;
    skip.beginFight();
    skip.enemy = 0;
    skip.campaign.hp = skip.hp;
    skip.campaign.completeBattle(true);
    skip.beginReward();

    const auto before = skip.deck;

    if (!skip.skipReward() ||
        skip.deck != before ||
        skip.view != RunState::Map) {
        return 71;
    }

    // 再开一场战斗，检查抽牌堆的张数是否等于更新后的牌组张数
    RunState next;
    next.chooseRole(TowerRole::Guardian);
    next.campaign.enter(0);
    next.view = RunState::Fight;
    next.beginFight();
    next.enemy = 0;
    next.campaign.hp = next.hp;
    next.campaign.completeBattle(true);
    next.beginReward();

    if (!next.takeReward(0)) return 72;
    if (!next.campaign.enter(1)) return 73;

    next.beginFight();

    if (next.drawPile.size() != next.deck.size()) {
        return 74;
    }

    return 0;
}
