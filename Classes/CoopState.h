#pragma once

// 双人合作模式的完整游戏状态与规则。
//
// 与单机 RunState 的关系：
//   单机 RunState 里只有一名玩家，生命、手牌、能量都是单份字段；
//   双人模式需要两名玩家各自独立的手牌、能量和生命，
//   所以这里新增 CoopState，而不是硬改 RunState。
//   两者共用底层规则（Character 的伤害/护盾/中毒、Campaign 的路线、
//   RelicManager 的遗物触发），保证单机和联机的手感一致。
//
// 权威模型：
//   整个程序里只有房主持有一份真正的 CoopState 在推进规则。
//   客人的操作会先发给房主，房主校验并执行后，
//   把 encode() 的结果作为快照广播给客人。
//   客人只负责把快照塞回 decode() 然后重绘界面，
//   自己不跑任何规则，因此两端不可能出现数值分歧。
//
// 回合流程（轮流行动）：
//   第 N 轮：
//     1. 玩家 0 回合开始：抽 5 张、能量回满、护盾按角色规则裁剪
//     2. 玩家 0 出牌，直到主动结束回合
//     3. 玩家 1 回合开始、出牌、结束回合
//     4. 敌人结算中毒并执行一次意图（目标按轮次交替）
//     5. 进入第 N+1 轮
//   任意一名玩家倒下即整局失败；敌人倒下即胜利。

#include "Campaign.h"
#include "Character.h"
#include "EnemyAI.h"
#include "Relic.h"
#include "TowerRoles.h"

#include <algorithm>
#include <istream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace coop {

// 固定两人。以后要扩展成三人需要同时改协议和界面。
constexpr int kPlayers = 2;

// 快照格式的版本号。只要增删字段就必须加一，
// 否则旧版本客户端可能把新字段错位解析。
constexpr int kSnapshotVersion = 1;

// 每回合抽牌数、手牌上限、营火恢复量，与单机保持一致。
constexpr int kDrawPerTurn = 5;
constexpr int kHandLimit = 5;
constexpr int kCampRestHeal = 20;

// 一名玩家的全部战斗状态。
struct PlayerSlot {
    TowerRole role = TowerRole::Legacy;
    int hp = 0;
    int maxHp = 0;
    int block = 0;
    int energy = 0;
    int poison = 0;

    // 大厅里的准备状态。两人都准备好了，房主才能开始冒险。
    bool ready = false;

    std::vector<int> drawPile;  // 抽牌堆
    std::vector<int> discard;   // 弃牌堆
    std::vector<int> hand;      // 手牌
    std::vector<int> deck;      // 本局完整牌组

    // 遗物管理器本身支持深拷贝，所以 PlayerSlot 被复制时不会共享遗物对象。
    spire::RelicManager relics;

    bool alive() const { return hp > 0; }

    // 该角色的静态数据（卡牌定义、初始牌组、奖励池）。
    const TowerLoadout& loadout() const { return towerLoadout(role); }
};

struct CoopState {
    // 当前处于哪个界面/阶段。
    // 数值会写进快照，新增阶段只能往后追加。
    enum Phase {
        Lobby,   // 房间大厅：选角色、准备
        Map,     // 地图：选择路线
        Fight,   // 战斗
        Camp,    // 营火
        Reward,  // 战后选牌
        Result   // 结算
    };

    Phase phase = Lobby;

    // 共享的冒险进度：两名玩家走同一条路线。
    Campaign campaign;

    // 两名玩家。下标 0 是房主，1 是客人，协议和快照都按这个顺序。
    PlayerSlot players[kPlayers];

    // 敌人状态由两人共享。
    int enemy = 0;
    int enemyBlock = 0;
    int enemyStrength = 0;
    int enemyPoison = 0;
    int enemyVariant = 0;  // 0 = 守塔者，1 = 持盾哨兵

    // 敌人下一步的意图，以及这次攻击打谁。
    EnemyIntent intent;
    int intentTarget = 0;

    // 大回合数（两人各行动一次算一轮）。
    int round = 1;

    // 当前轮到哪名玩家行动。
    int actor = 0;

    // 选牌阶段：两人依次选，rewardActor 指向正在选的人。
    std::vector<int> reward[kPlayers];
    int rewardActor = 0;

    // 战斗日志，保留最近若干条，避免快照无限变大。
    static const std::size_t maxLogLines = 80;
    std::vector<std::string> log;

    // 随机数引擎。房主持有它，所以路线、洗牌、奖励在房主端是唯一的真相。
    std::mt19937 rng{std::random_device{}()};

    // ==================== 日志 ====================

    void logEvent(const std::string& text) {
        log.push_back("[第 " + std::to_string(round) + " 回合] " + text);
        if (log.size() > maxLogLines) {
            log.erase(log.begin());
        }
    }

    // ==================== 大厅 ====================

    // 为指定玩家选择角色。
    // 只在 Lobby 阶段允许，且不能选 Legacy（那是旧存档的兜底值）。
    bool chooseRole(int player, TowerRole role) {
        if (phase != Lobby || player < 0 || player >= kPlayers) return false;
        if (role < TowerRole::Guardian || role > TowerRole::FaultBot) return false;

        PlayerSlot& slot = players[player];
        slot = PlayerSlot();
        slot.role = role;
        slot.maxHp = slot.loadout().maxHp;
        slot.hp = slot.maxHp;
        slot.deck = slot.loadout().initialPile;

        // 起始遗物按角色发放，与单机规则一致。
        equipStartingRelic(player);
        return true;
    }

    // 按角色装备起始遗物。
    void equipStartingRelic(int player) {
        using spire::RelicId;
        PlayerSlot& slot = players[player];
        switch (slot.role) {
        case TowerRole::Guardian:  slot.relics.equip(RelicId::GuardianBadge); break;
        case TowerRole::Alchemist: slot.relics.equip(RelicId::PoisonBottle); break;
        case TowerRole::FaultBot:  slot.relics.equip(RelicId::FeedbackCoil); break;
        default: break;
        }
    }

    // 两人都选好角色后才能开始。
    bool bothChosen() const {
        for (int i = 0; i < kPlayers; ++i) {
            if (players[i].role == TowerRole::Legacy) return false;
        }
        return true;
    }

    // 设置某人的准备状态。选好角色之前不允许准备。
    bool setReady(int player, bool ready) {
        if (phase != Lobby || player < 0 || player >= kPlayers) return false;
        if (ready && players[player].role == TowerRole::Legacy) return false;
        players[player].ready = ready;
        return true;
    }

    // 是否两人都已选好角色并准备完毕。
    bool allReady() const {
        if (!bothChosen()) return false;
        for (int i = 0; i < kPlayers; ++i) {
            if (!players[i].ready) return false;
        }
        return true;
    }

    // 开局：生成随机路线，进入地图。
    bool startAdventure() {
        if (phase != Lobby || !bothChosen()) return false;

        // generate 内部会先重置整个 Campaign，所以必须在它之后再设置队伍生命。
        campaign = Campaign();
        campaign.generate(rng);
        campaign.hp = teamHp();

        round = 1;
        actor = 0;
        log.clear();
        logEvent("冒险开始");
        phase = Map;
        return true;
    }

    // ==================== 地图与营火 ====================

    // 队伍生命：只要还有一个人活着，地图就允许继续走。
    // 真正的失败判定在战斗里按"任一人倒下"处理。
    int teamHp() const {
        return std::max(players[0].hp, players[1].hp);
    }

    // 进入当前层第 column 列的节点。
    bool enterNode(int column) {
        if (phase != Map) return false;

        // Campaign 用自身的 hp 判断能否继续，这里先同步队伍状态。
        campaign.hp = teamHp();
        if (!campaign.enter(column)) return false;

        if (campaign.current == Campaign::Rest) {
            phase = Camp;
            logEvent("来到营火");
            return true;
        }

        beginFight();
        return true;
    }

    // 营火休息：两人各恢复固定生命，然后楼层前进。
    bool rest() {
        if (phase != Camp) return false;

        for (PlayerSlot& slot : players) {
            const int before = slot.hp;
            slot.hp = std::min(slot.maxHp, slot.hp + kCampRestHeal);
            logEvent(
                std::string(towerRoleName(slot.role)) + "恢复 " +
                std::to_string(slot.hp - before) + " 点生命"
            );
        }

        campaign.hp = teamHp();
        campaign.active = false;
        ++campaign.floor;
        phase = Map;
        return true;
    }

    // ==================== 战斗开始 ====================

    void beginFight() {
        enemy = campaign.enemyHp();
        enemyBlock = enemyStrength = enemyPoison = 0;

        // 与单机一致：只有普通战斗且走中间列时，敌人才换成持盾哨兵。
        enemyVariant =
            (campaign.current == Campaign::Combat && campaign.lane == 1) ? 1 : 0;

        round = 1;
        actor = 0;
        log.clear();

        for (PlayerSlot& slot : players) {
            slot.drawPile = slot.deck;
            slot.discard.clear();
            slot.hand.clear();
            slot.block = 0;
            slot.energy = 0;
            slot.poison = 0;
            std::shuffle(slot.drawPile.begin(), slot.drawPile.end(), rng);
        }

        phase = Fight;
        logEvent("战斗开始，敌人生命 " + std::to_string(enemy));

        updateIntent();
        beginTurn();  // 玩家 0 先行动
    }

    // ==================== 借用角色对象 ====================

    // CoopState 自己保存数值，Character 只用来"算一次"。
    // 这样做的好处是规则只有一份（Character 里的伤害/护盾/中毒），
    // 坏处是每次结算都要把数值灌进去、算完再写回来。
    std::unique_ptr<spire::Character> borrowCharacter(const PlayerSlot& slot) const {
        auto character = makeTowerCharacter(slot.role);

        // Legacy 没有对应角色，用铁甲战士兜底，保证不会空指针。
        if (!character) {
            character = spire::createCharacter(spire::CharacterType::Ironclad);
        }

        // 先让能量到满值，再扣回实际剩余能量。
        character->beginTurn();
        character->trySpendEnergy(character->maxEnergy() - slot.energy);

        // 先扣生命：此时格挡还是 0，扣血不会被格挡吃掉。
        character->takeDamage(character->maxHp() - slot.hp);
        character->gainBlock(slot.block);
        character->addPoison(slot.poison);

        return character;
    }

    // 把角色对象算完的结果写回玩家槽位。
    void syncCharacter(const spire::Character& character, PlayerSlot& slot) {
        slot.hp = std::min(slot.maxHp, character.hp());
        slot.block = character.block();
        slot.energy = character.energy();
        slot.poison = character.poison();
    }

    // 敌人临时对象：把当前敌人状态灌进一个 Combatant，
    // 结算完再把结果读回来。用于复用 Character 的伤害与中毒规则。
    spire::Combatant makeEnemyTarget() const {
        spire::Combatant target(campaign.enemyHp());
        target.takeDamage(campaign.enemyHp() - enemy);
        target.gainBlock(enemyBlock);
        target.addPoison(enemyPoison);
        return target;
    }

    void writeBackEnemy(const spire::Combatant& target) {
        enemy = target.hp();
        enemyBlock = target.block();
        enemyPoison = target.poison();
    }

    // ==================== 回合 ====================

    // 当前行动的玩家开始回合。
    void beginTurn() {
        PlayerSlot& slot = players[actor];

        // 已经倒下的玩家跳过（正常流程里死亡会立刻结束整局，
        // 这里只是防御性处理）。
        if (!slot.alive()) {
            advanceActor();
            return;
        }

        auto character = borrowCharacter(slot);
        const int poisonDamage = character->beginTurn();
        syncCharacter(*character, slot);

        if (poisonDamage > 0) {
            logEvent(
                std::string(towerRoleName(slot.role)) + "受到 " +
                std::to_string(poisonDamage) + " 点毒伤"
            );
        }

        drawCards(slot, kDrawPerTurn);

        // 每轮只在玩家 0 回合开始时确定一次敌人意图，
        // 这样两名玩家在整个轮次里看到的是同一个意图。
        if (actor == 0) {
            updateIntent();
        }

        logEvent(std::string(towerRoleName(slot.role)) + "的回合");
    }

    void drawCards(PlayerSlot& slot, int count) {
        for (int i = 0; i < count; ++i) {
            if (static_cast<int>(slot.hand.size()) >= kHandLimit) break;

            if (slot.drawPile.empty()) {
                // 抽牌堆空了就用弃牌堆重洗；两堆都空则停止抽牌。
                if (slot.discard.empty()) break;
                slot.drawPile.swap(slot.discard);
                std::shuffle(slot.drawPile.begin(), slot.drawPile.end(), rng);
                logEvent("弃牌堆洗回抽牌堆");
            }

            slot.hand.push_back(slot.drawPile.back());
            slot.drawPile.pop_back();
        }
    }

    // 结束当前玩家的回合。
    bool endTurn() {
        if (phase != Fight) return false;

        PlayerSlot& slot = players[actor];

        // 遗物：回合结束时机。
        auto character = borrowCharacter(slot);
        const auto relicLog = slot.relics.onTurnEnd(*character);
        syncCharacter(*character, slot);
        for (const auto& line : relicLog) {
            logEvent(line);
        }

        // 手牌全部进弃牌堆，能量清零。
        slot.discard.insert(slot.discard.end(), slot.hand.begin(), slot.hand.end());
        slot.hand.clear();
        slot.energy = 0;

        advanceActor();
        return true;
    }

    // 把行动权交给下一名玩家；两人都结束后进入敌人回合。
    void advanceActor() {
        if (actor == 0) {
            actor = 1;
            beginTurn();
        } else {
            resolveEnemyTurn();
        }
    }

    // ==================== 出牌 ====================

    // 当前玩家打出手牌中第 index 张牌。
    // 返回 false 时 reason 里写明拒绝原因，调用方据此提示玩家，
    // 并且保证能量、手牌、敌人状态都不会被改动。
    bool playCard(int index, std::string& reason) {
        if (phase != Fight) {
            reason = "当前不在战斗中";
            return false;
        }

        PlayerSlot& slot = players[actor];

        if (!slot.alive()) {
            reason = "你已经倒下了";
            return false;
        }

        if (enemy <= 0) {
            reason = "没有存活的敌人";
            return false;
        }

        if (index < 0 || index >= static_cast<int>(slot.hand.size())) {
            reason = "这张牌不在你的手牌中";
            return false;
        }

        const int cardIndex = slot.hand[index];
        const auto& card = slot.loadout().cards[cardIndex];

        if (slot.energy < card.energyCost) {
            reason = "能量不足";
            return false;
        }

        auto character = borrowCharacter(slot);
        auto target = makeEnemyTarget();

        logEvent(std::string(towerRoleName(slot.role)) + "打出「" + card.name + "」");

        // 先结算卡牌本体，再结算本牌提供的格挡，
        // 与单机顺序一致：本牌格挡不能触发自己的"消耗格挡"类机制。
        const spire::AttackResult result = character->attack(target, card.damage);
        target.addPoison(card.poison);
        character->gainBlock(card.block);
        character->trySpendEnergy(card.energyCost);

        // 遗物：出牌时机。
        const auto relicLog = slot.relics.onCardPlayed(*character, card, &target);

        syncCharacter(*character, slot);
        writeBackEnemy(target);

        // 牌离开手牌，进入弃牌堆。
        slot.hand.erase(slot.hand.begin() + index);
        slot.discard.push_back(cardIndex);

        // 按结算顺序记录效果，方便在日志里追溯。
        if (result.hpLost) logEvent("造成 " + std::to_string(result.hpLost) + " 点伤害");
        if (result.blockLost) logEvent("敌人护盾抵挡 " + std::to_string(result.blockLost) + " 点");
        if (result.bonusDamage) logEvent("额外 " + std::to_string(result.bonusDamage) + " 点伤害");
        if (result.blockSpent) logEvent("消耗 " + std::to_string(result.blockSpent) + " 点格挡");
        if (card.block) logEvent("获得 " + std::to_string(card.block) + " 点格挡");
        if (card.poison) logEvent("施加 " + std::to_string(card.poison) + " 层中毒");
        for (const auto& line : relicLog) {
            logEvent(line);
        }

        if (enemy <= 0) {
            handleVictory();
        } else {
            // 敌人掉到半血以下时意图会变，这里刷新一下。
            updateIntent();
        }

        return true;
    }

    // ==================== 敌人 ====================

    // 根据当前回合和敌人血量计算下一步意图。
    // 血量降到一半以下时敌人进入狂暴，伤害规则与单机保持一致。
    void updateIntent() {
        const bool enraged = enemy > 0 && enemy <= campaign.enemyHp() / 2;
        intent = planEnemy(
            campaign.current,
            round,
            enraged,
            enemyStrength,
            enemyVariant
        );
        // 攻击目标按轮次交替，两名玩家轮流承伤。
        intentTarget = (round - 1) % kPlayers;
    }

    // 敌人中毒结算：绕过护盾，按层数造成伤害后减一层。
    void resolveEnemyPoison() {
        if (enemy <= 0 || enemyPoison <= 0) return;

        auto target = makeEnemyTarget();
        const int loss = target.resolvePoison();
        writeBackEnemy(target);

        if (loss > 0) {
            logEvent(
                "敌人受到 " + std::to_string(loss) + " 点毒伤，剩余中毒 " +
                std::to_string(enemyPoison) + " 层"
            );
        }
    }

    // 敌人执行一次意图。
    void resolveEnemyAction() {
        if (enemy <= 0) return;

        PlayerSlot& target = players[intentTarget];

        // 敌人在自己行动时先清空格挡，再按意图重新设置，
        // 所以它的护盾在本轮内有效，但不会跨轮累加。
        enemyBlock = intent.guard;
        enemyStrength = std::min(50, enemyStrength + intent.strengthGain);

        if (intent.hits > 0 && intent.damage > 0) {
            int totalLost = 0;
            // 多段攻击逐段结算：每段都先吃当段剩余格挡，再进生命。
            for (int hit = 0; hit < intent.hits && target.alive(); ++hit) {
                const int absorbed = std::min(target.block, intent.damage);
                target.block -= absorbed;
                const int loss = std::min(target.hp, intent.damage - absorbed);
                target.hp -= loss;
                totalLost += loss;
            }

            logEvent(
                "敌人攻击" + std::string(towerRoleName(target.role)) +
                "，" + std::to_string(totalLost) + " 点伤害"
            );
        }

        if (intent.guard > 0) {
            logEvent("敌人获得 " + std::to_string(intent.guard) + " 点格挡");
        }
        if (intent.strengthGain > 0) {
            logEvent("敌人力量 +" + std::to_string(intent.strengthGain));
        }
    }

    // 两名玩家都结束回合后，敌人行动，然后开始新一轮。
    void resolveEnemyTurn() {
        resolveEnemyPoison();
        if (enemy <= 0) {
            handleVictory();
            return;
        }

        resolveEnemyAction();

        // 任意一人倒下即整局失败，回到结算界面。
        if (!players[0].alive() || !players[1].alive()) {
            logEvent("挑战失败");
            phase = Result;
            return;
        }

        ++round;
        actor = 0;
        updateIntent();
        beginTurn();
    }

    // ==================== 胜利与奖励 ====================

    void handleVictory() {
        logEvent("战斗胜利");
        campaign.hp = teamHp();

        // completeBattle 会把楼层推进一格并判断是否通关。
        // 精英奖励要在它之前记录，因为推进后 current 就不再是 Elite 了。
        const bool elite = campaign.current == Campaign::Elite;
        if (!campaign.completeBattle(true)) {
            return;
        }

        if (elite) {
            awardEliteRelics();
        }

        if (campaign.complete) {
            phase = Result;
            logEvent("登顶成功");
            return;
        }

        beginReward();
    }

    // 精英战奖励：两人各获得一件坚守护符。
    // 已经拥有的人会被 equip 拒绝，不会重复获得。
    void awardEliteRelics() {
        for (PlayerSlot& slot : players) {
            if (slot.relics.equip(spire::RelicId::FortitudeCharm)) {
                logEvent(
                    std::string(towerRoleName(slot.role)) +
                    "获得「坚守护符」"
                );
            }
        }
    }

    // 进入选牌阶段：两人各自从自己的奖励池里抽至多 3 张候选。
    void beginReward() {
        for (int i = 0; i < kPlayers; ++i) {
            reward[i].clear();
            std::vector<int> pool = players[i].loadout().rewardPool;
            std::shuffle(pool.begin(), pool.end(), rng);

            const int count = std::min<int>(
                static_cast<int>(pool.size()), 3);
            reward[i].assign(pool.begin(), pool.begin() + count);
        }

        rewardActor = 0;
        phase = Reward;
        logEvent("战后选牌");
    }

    // 当前正在选牌的玩家选择第 index 张候选牌。
    bool pickReward(int player, int index) {
        if (phase != Reward || player != rewardActor) return false;
        if (index < 0 || index >= static_cast<int>(reward[player].size())) return false;

        const int card = reward[player][index];
        players[player].deck.push_back(card);
        reward[player].clear();

        logEvent(
            std::string(towerRoleName(players[player].role)) + "获得「" +
            players[player].loadout().cards[card].name + "」"
        );

        advanceReward();
        return true;
    }

    // 当前玩家放弃本次奖励。
    bool skipReward(int player) {
        if (phase != Reward || player != rewardActor) return false;
        reward[player].clear();
        advanceReward();
        return true;
    }

    // 一个人选完就换下一个；两个人都选完回到地图。
    void advanceReward() {
        ++rewardActor;
        if (rewardActor >= kPlayers) {
            rewardActor = 0;
            phase = campaign.complete ? Result : Map;
        }
    }

    // ==================== 查询辅助 ====================

    bool isPlayerTurn(int player) const {
        return phase == Fight && actor == player;
    }

    const char* phaseName() const {
        switch (phase) {
        case Lobby:  return u8"大厅";
        case Map:    return u8"地图";
        case Fight:  return u8"战斗";
        case Camp:   return u8"营火";
        case Reward: return u8"选牌";
        case Result: return u8"结算";
        }
        return u8"未知";
    }

    const char* enemyName() const {
        if (enemyVariant) return u8"持盾哨兵";
        if (campaign.current == Campaign::Boss) return u8"灰烬守卫";
        if (campaign.current == Campaign::Elite) return u8"精英守卫";
        return u8"守塔者";
    }

    // ==================== 快照序列化 ====================

    // 把完整状态编码成一段文本，用于房主向客人广播。
    // 日志里的空格换成 0x1F，这样每条日志在文本里都是一个不含空白的词。
    std::string encode() const {
        std::ostringstream out;

        out << "COOP " << kSnapshotVersion << ' ';
        out << static_cast<int>(phase) << ' ';

        // 冒险进度与路线
        out << campaign.hp << ' ' << campaign.floor << ' ' << campaign.lane << ' '
            << campaign.victories << ' ' << campaign.active << ' '
            << campaign.complete << ' ' << static_cast<int>(campaign.current) << ' '
            << campaign.generated << ' ';
        for (int row = 0; row < Campaign::floors; ++row) {
            for (int col = 0; col < 3; ++col) {
                out << static_cast<int>(campaign.layout[row][col]) << ' ';
            }
        }
        for (int row = 0; row < Campaign::floors; ++row) {
            out << campaign.path[row] << ' ';
        }

        // 敌人
        out << enemy << ' ' << enemyBlock << ' ' << enemyStrength << ' '
            << enemyPoison << ' ' << enemyVariant << ' '
            << intent.damage << ' ' << intent.hits << ' '
            << intent.guard << ' ' << intent.strengthGain << ' '
            << intentTarget << ' ';

        // 回合与选牌
        out << round << ' ' << actor << ' ' << rewardActor << ' ';

        // 两名玩家
        for (const PlayerSlot& slot : players) {
            encodePlayer(out, slot);
        }

        // 选牌候选
        for (const auto& list : reward) {
            out << list.size() << ' ';
            for (int value : list) out << value << ' ';
        }

        // 日志
        out << log.size() << ' ';
        for (const auto& line : log) {
            std::string token = line;
            std::replace(token.begin(), token.end(), ' ', '\x1f');
            out << token << ' ';
        }

        out << "END";
        return out.str();
    }

    static void encodePlayer(std::ostringstream& out, const PlayerSlot& slot) {
        out << static_cast<int>(slot.role) << ' '
            << slot.ready << ' '
            << slot.hp << ' ' << slot.maxHp << ' '
            << slot.block << ' ' << slot.energy << ' ' << slot.poison << ' ';

        const auto writePile = [&out](const std::vector<int>& pile) {
            out << pile.size() << ' ';
            for (int value : pile) out << value << ' ';
        };
        writePile(slot.deck);
        writePile(slot.drawPile);
        writePile(slot.discard);
        writePile(slot.hand);

        // 遗物只需保存编号和顺序，效果由类型决定。
        const auto ids = slot.relics.getRelicIds();
        out << ids.size() << ' ';
        for (const auto id : ids) out << static_cast<int>(id) << ' ';
    }

    // 从快照恢复状态。
    // 任何字段越界都会让整个快照失效，避免把脏数据当成有效状态。
    static bool decode(const std::string& data, CoopState& out) {
        if (data.size() > 200000) return false;

        CoopState state;
        std::istringstream in(data);
        std::string magic;
        int version = 0;

        if (!(in >> magic >> version) || magic != "COOP") return false;
        if (version != kSnapshotVersion) return false;

        int value = 0;
        if (!(in >> value) || value < Lobby || value > Result) return false;
        state.phase = static_cast<Phase>(value);

        // 冒险进度
        int nodeValue = 0;
        if (!(in >> state.campaign.hp >> state.campaign.floor
              >> state.campaign.lane >> state.campaign.victories
              >> state.campaign.active >> state.campaign.complete
              >> nodeValue >> state.campaign.generated)) {
            return false;
        }
        if (nodeValue < Campaign::Combat || nodeValue > Campaign::Boss) return false;
        state.campaign.current = static_cast<Campaign::Node>(nodeValue);

        for (int row = 0; row < Campaign::floors; ++row) {
            for (int col = 0; col < 3; ++col) {
                if (!(in >> nodeValue)) return false;
                if (nodeValue < Campaign::Combat || nodeValue > Campaign::Boss) return false;
                state.campaign.layout[row][col] = static_cast<Campaign::Node>(nodeValue);
            }
        }
        for (int row = 0; row < Campaign::floors; ++row) {
            if (!(in >> state.campaign.path[row])) return false;
        }

        // 敌人
        if (!(in >> state.enemy >> state.enemyBlock >> state.enemyStrength
              >> state.enemyPoison >> state.enemyVariant
              >> state.intent.damage >> state.intent.hits
              >> state.intent.guard >> state.intent.strengthGain
              >> state.intentTarget)) {
            return false;
        }

        // 回合与选牌
        if (!(in >> state.round >> state.actor >> state.rewardActor)) return false;

        // 两名玩家
        for (PlayerSlot& slot : state.players) {
            if (!decodePlayer(in, slot)) return false;
        }

        // 选牌候选
        for (auto& list : state.reward) {
            if (!readPile(in, list)) return false;
        }

        // 日志
        std::size_t logCount = 0;
        if (!(in >> logCount) || logCount > maxLogLines) return false;
        for (std::size_t i = 0; i < logCount; ++i) {
            std::string token;
            if (!(in >> token) || token.size() > 300) return false;
            std::replace(token.begin(), token.end(), '\x1f', ' ');
            state.log.push_back(token);
        }

        std::string tail;
        if (!(in >> tail) || tail != "END") return false;
        in >> std::ws;
        if (!in.eof()) return false;

        if (!state.valid()) return false;
        out = state;
        return true;
    }

    static bool readPile(std::istream& in, std::vector<int>& pile) {
        int count = 0;
        if (!(in >> count) || count < 0 || count > 200) return false;
        pile.clear();
        for (int i = 0; i < count; ++i) {
            int value = 0;
            if (!(in >> value)) return false;
            pile.push_back(value);
        }
        return true;
    }

    static bool decodePlayer(std::istream& in, PlayerSlot& slot) {
        int roleValue = 0;
        if (!(in >> roleValue)) return false;
        if (roleValue < static_cast<int>(TowerRole::Legacy) ||
            roleValue > static_cast<int>(TowerRole::FaultBot)) {
            return false;
        }
        slot.role = static_cast<TowerRole>(roleValue);

        // 准备状态也要随快照同步，否则客人永远看到"未准备"。
        int readyValue = 0;
        if (!(in >> readyValue)) return false;
        slot.ready = readyValue != 0;

        if (!(in >> slot.hp >> slot.maxHp >> slot.block
              >> slot.energy >> slot.poison)) {
            return false;
        }

        std::vector<int> deck;
        std::vector<int> draw;
        std::vector<int> discard;
        std::vector<int> hand;
        if (!readPile(in, deck) || !readPile(in, draw) ||
            !readPile(in, discard) || !readPile(in, hand)) {
            return false;
        }

        // 卡牌下标必须落在该角色的卡牌库范围内。
        const auto& cards = slot.loadout().cards;
        const auto validCard = [&cards](int value) {
            return value >= 0 && static_cast<std::size_t>(value) < cards.size();
        };
        for (const auto& pile : {&deck, &draw, &discard, &hand}) {
            for (int card : *pile) {
                if (!validCard(card)) return false;
            }
        }

        slot.deck = std::move(deck);
        slot.drawPile = std::move(draw);
        slot.discard = std::move(discard);
        slot.hand = std::move(hand);

        int relicCount = 0;
        if (!(in >> relicCount) || relicCount < 0 || relicCount > 8) return false;
        std::vector<spire::RelicId> ids;
        for (int i = 0; i < relicCount; ++i) {
            int id = 0;
            if (!(in >> id) || id < 0) return false;
            ids.push_back(static_cast<spire::RelicId>(id));
        }
        // restore 会自己校验编号是否合法、是否有重复。
        if (!slot.relics.restore(ids)) return false;
        return true;
    }

    // 基础一致性检查：把明显不合法的状态挡在快照之外。
    bool valid() const {
        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = players[i];

            // 大厅阶段允许玩家还没选角色：这时角色是默认值，
            // 生命和牌堆都还没初始化，不能按战斗状态去要求。
            // 只要求没有任何战斗残留数据。
            if (phase == Lobby && slot.role == TowerRole::Legacy) {
                if (slot.hp != 0 || slot.block != 0 || slot.energy != 0 ||
                    slot.poison != 0 || !slot.hand.empty()) {
                    return false;
                }
                continue;
            }

            if (slot.maxHp <= 0) return false;
            if (slot.hp < 0 || slot.hp > slot.maxHp) return false;
            if (slot.energy < 0 || slot.energy > 3) return false;
            if (slot.block < 0 || slot.block > 1000) return false;
            if (slot.poison < 0 || slot.poison > 1000) return false;
            if (static_cast<int>(slot.hand.size()) > kHandLimit) return false;
        }

        if (enemy < 0 || enemy > 200) return false;
        if (enemyBlock < 0 || enemyBlock > 100) return false;
        if (enemyStrength < 0 || enemyStrength > 50) return false;
        if (enemyPoison < 0 || enemyPoison > 1000) return false;
        if (round < 1 || round > 100000) return false;
        if (actor < 0 || actor >= kPlayers) return false;
        if (intentTarget < 0 || intentTarget >= kPlayers) return false;
        if (rewardActor < 0 || rewardActor > kPlayers) return false;

        if (phase == Fight) {
            if (campaign.current == Campaign::Rest) return false;
            if (enemy <= 0 && players[0].alive() && players[1].alive()) return false;
        }

        return true;
    }
};

}  // namespace coop
