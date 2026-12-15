// ============================================================================
//  game_tests.cpp  —— 卡组构筑冒险 单元测试驱动
//
//  编译（在仓库根目录执行）：
//      c++ -std=c++14 -O2 -IClasses Classes/GameTests.cpp Classes/Relic.cpp -o game_tests
//
//  运行：
//      ./game_tests              # 跑全部用例
//      ./game_tests poison       # 只跑名字含 "poison" 的用例
//      ./game_tests self_test    # 只跑 4 个现有自测函数
//
//  说明：
//    1. 被测的 Campaign.h / EnemyAI.h / Character.h / Relic.h / TowerRoles.h
//       / RunState.h 均不依赖 cocos2d，因此本文件可脱离引擎独立编译运行。
//    2. RelicManager 的方法定义在 Relic.cpp 中（非 inline），链接时必须带上。
//    3. 项目使用 C++14（见 CMakeLists.txt 的 CXX_STANDARD），
//       因此下面可以继续使用 u8"..." 字面量。
// ============================================================================

#include "Campaign.h"
#include "Character.h"
#include "EnemyAI.h"
#include "Relic.h"
#include "RunState.h"
#include "TowerRoles.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// ==================== 极简断言框架 ====================

int g_passed = 0;
int g_failed = 0;
std::vector<std::string> g_failures;

void report(bool ok, const std::string& name, const std::string& detail) {
  if (ok) {
    ++g_passed;
    std::printf("[ PASS ] %s\n", name.c_str());
    return;
  }

  ++g_failed;
  g_failures.push_back(name + "  ——  " + detail);
  std::printf("[ FAIL ] %s\n         %s\n", name.c_str(), detail.c_str());
}

// 把多个子条件合成一条用例：任一失败就报出是第几个。
void report_all(const std::string& name,
                const std::vector<std::pair<bool, std::string>>& checks) {
  for (std::size_t i = 0; i < checks.size(); ++i) {
    if (!checks[i].first) {
      report(false, name,
             "第 " + std::to_string(i + 1) + " 项断言失败：" + checks[i].second);
      return;
    }
  }
  report(true, name, "");
}

// ==================== 自测函数包装 ====================

// 约定：返回 0 通过，返回正整数表示被测代码内部的第 N 个检查点失败。
// messages 按「返回码 1..N」的顺序给出说明，越界时只报编号。
void expect_self_test(const char* name, int (*fn)(),
                      const char* const* messages, std::size_t count) {
  int code = 0;

  try {
    code = fn();
  } catch (const std::exception& e) {
    report(false, name, std::string("抛出未预期异常：") + e.what());
    return;
  } catch (...) {
    report(false, name, "抛出未知异常");
    return;
  }

  if (code == 0) {
    report(true, name, "");
    return;
  }

  std::string detail = "返回码 " + std::to_string(code);

  if (code > 0 && static_cast<std::size_t>(code) <= count) {
    detail += "（" + std::string(messages[code - 1]) + "）";
  } else {
    detail += "（未知检查点）";
  }

  report(false, name, detail);
}

// ==================== 补充用例：战斗数值规则 ====================

void test_poison_bypasses_block() {
  spire::Combatant target(30);
  target.gainBlock(10);
  target.addPoison(7);

  const int loss = target.resolvePoison();

  report_all("中毒绕过护盾，按当前层数造成伤害后衰减 1 层", {
      {loss == 7, "应造成 7 点毒伤"},
      {target.hp() == 23, "生命应为 23"},
      {target.block() == 10, "护盾不应被毒伤消耗"},
      {target.poison() == 6, "中毒层数应衰减到 6"}});
}

void test_damage_consumes_block_first() {
  spire::Combatant target(30);
  target.gainBlock(10);

  const int loss = target.takeDamage(14);

  report_all("普通伤害先扣护盾，溢出部分才进生命", {
      {loss == 4, "实际生命损失应为 4"},
      {target.hp() == 26, "生命应为 26"},
      {target.block() == 0, "护盾应被耗尽"}});
}

void test_dead_combatant_is_inert() {
  spire::Combatant target(10);
  target.takeDamage(10);

  const int after_death = target.takeDamage(5);
  target.gainBlock(5);
  target.addPoison(5);

  report_all("死亡后不再受伤、不再获得护盾或中毒", {
      {after_death == 0, "死亡后不应再扣血"},
      {!target.isAlive(), "isAlive 应为 false"},
      {target.block() == 0, "死亡后不应获得护盾"},
      {target.poison() == 0, "死亡后不应叠毒"}});
}

void test_consume_poison_requires_enough_stacks() {
  spire::Combatant target(20);
  target.addPoison(2);

  const bool consumed = target.consumePoison(3);

  report_all("中毒层数不足时拒绝消耗且不改状态", {
      {!consumed, "不足 3 层应返回 false"},
      {target.poison() == 2, "层数应保持不变"}});
}

void test_invalid_max_hp_throws() {
  bool threw = false;

  try {
    spire::Combatant bad(0);
  } catch (const std::invalid_argument&) {
    threw = true;
  }

  report(threw, "最大生命值非正时抛出 invalid_argument",
         "构造 Combatant(0) 应当抛异常");
}

// ==================== 补充用例：角色专属机制 ====================

void test_block_retention_differs_by_character() {
  spire::Ironclad knight;
  knight.gainBlock(20);
  knight.beginTurn();

  spire::Silent hunter;
  hunter.gainBlock(20);
  hunter.beginTurn();

  report_all("铁甲保留 8 点护盾，猎手回合开始清空护盾", {
      {knight.block() == 8, "铁甲应保留 8 点护盾"},
      {knight.energy() == 3, "回合开始应回满 3 点能量"},
      {hunter.block() == 0, "猎手护盾应清空"}});
}

void test_silent_poison_blade() {
  spire::Silent hunter;

  spire::Combatant rich(50);
  rich.addPoison(3);
  const spire::AttackResult boosted = hunter.attack(rich, 5);

  spire::Combatant poor(50);
  poor.addPoison(2);
  const spire::AttackResult plain = hunter.attack(poor, 5);

  report_all("毒刃在目标≥3 层毒时消耗 3 层换 6 点伤害", {
      {boosted.poisonConsumed == 3, "应消耗 3 层中毒"},
      {boosted.bonusDamage == 6, "额外伤害应为 6"},
      {boosted.hpLost == 11, "总伤害应为 5 + 6 = 11"},
      {rich.poison() == 0, "目标中毒应清零"},
      {plain.poisonConsumed == 0, "不足 3 层不应消耗"},
      {plain.hpLost == 5, "不足 3 层时只有基础伤害"},
      {poor.poison() == 2, "不足 3 层时层数不变"}});
}

void test_two_characters_have_distinct_decks() {
  auto knight = spire::createCharacter(spire::CharacterType::Ironclad);
  auto hunter = spire::createCharacter(spire::CharacterType::Silent);

  const auto knight_deck = knight->createInitialDeck();
  const auto hunter_deck = hunter->createInitialDeck();

  bool hunter_has_poison = false;
  for (const auto& card : hunter_deck) {
    if (card.poison > 0) hunter_has_poison = true;
  }

  bool knight_has_poison = false;
  for (const auto& card : knight_deck) {
    if (card.poison > 0) knight_has_poison = true;
  }

  report_all("两名角色牌组不同且各自可独立创建", {
      {knight_deck.size() == 10, "铁甲初始牌组应为 10 张"},
      {hunter_deck.size() == 10, "猎手初始牌组应为 10 张"},
      {hunter_has_poison, "猎手牌组应含中毒牌"},
      {!knight_has_poison, "铁甲牌组不应含中毒牌"},
      {knight.get() != hunter.get(), "两次创建应得到不同对象"}});
}

// ==================== 补充用例：遗物 ====================

void test_relic_trigger_timings() {
  // 战斗开始
  spire::RelicManager start_relics;
  start_relics.equip(spire::RelicId::GuardianBadge);
  spire::Ironclad owner;
  start_relics.onBattleStart(owner);

  // 回合结束
  spire::RelicManager end_relics;
  end_relics.equip(spire::RelicId::FortitudeCharm);
  spire::Ironclad knight;
  end_relics.onTurnEnd(knight);

  // 出牌
  spire::RelicManager card_relics;
  card_relics.equip(spire::RelicId::PoisonBottle);
  spire::Silent hunter;
  spire::Combatant target(40);
  const spire::CardDefinition poison_card{"test_poison", "淬毒", 1, 0, 0, 4};
  const spire::CardDefinition strike_card{"test_strike", "打击", 1, 6, 0, 0};
  card_relics.onCardPlayed(hunter, poison_card, &target);
  const int after_poison = target.poison();
  card_relics.onCardPlayed(hunter, strike_card, &target);

  report_all("三种遗物分别覆盖战斗开始 / 出牌 / 回合结束", {
      {owner.block() == 8, "守护徽章应给 8 点格挡"},
      {knight.block() == 3, "坚守护符应给 3 点格挡"},
      {after_poison == 2, "淬毒瓶应额外施加 2 层中毒"},
      {target.poison() == 2, "非中毒牌不应触发淬毒瓶"}});
}

void test_relic_manager_rejects_duplicate_and_unknown() {
  spire::RelicManager relics;
  const bool first = relics.equip(spire::RelicId::GuardianBadge);
  const bool duplicate = relics.equip(spire::RelicId::GuardianBadge);

  std::vector<spire::RelicId> bad{static_cast<spire::RelicId>(99)};
  const bool restored = relics.restore(bad);

  report_all("遗物管理器拒绝重复与未知编号，失败时保留原列表", {
      {first, "首次装备应成功"},
      {!duplicate, "重复装备应失败"},
      {relics.size() == 1, "装备数量应仍为 1"},
      {!restored, "非法编号恢复应失败"},
      {relics.size() == 1, "恢复失败后原遗物应保留"}});
}

void test_relic_manager_deep_copy() {
  spire::RelicManager original;
  original.equip(spire::RelicId::GuardianBadge);
  original.equip(spire::RelicId::PoisonBottle);

  spire::RelicManager copy(original);
  copy.remove(spire::RelicId::GuardianBadge);

  report_all("遗物管理器拷贝后互不影响", {
      {original.size() == 2, "原管理器应仍有 2 件遗物"},
      {copy.size() == 1, "副本移除后应只剩 1 件"},
      {original.hasRelic(spire::RelicId::GuardianBadge), "原管理器应仍持有守护徽章"}});
}

// ==================== 补充用例：出牌校验与牌堆 ====================

// 构造一个「已进入战斗、手牌已抽好」的确定性局面。
RunState make_fighting_state(TowerRole role) {
  RunState state;
  state.chooseRole(role);
  state.campaign.enter(0);
  state.beginFight();
  state.view = RunState::Fight;   // beginFight 不负责切换视图
  state.beginPlayerTurn();
  state.drawCards(5);
  return state;
}

void test_fault_bot() {
  RunState s;
  s.chooseRole(TowerRole::FaultBot);
  report_all(u8"机器人初始配置", {
    {s.hp == 72 && s.energy == 3, u8"应以 72 生命、3 能量开局"},
    {s.deck.size() == 10 && s.loadout().rewardPool.size() == 4, u8"牌组或奖励池数量错误"},
    {s.relics.size() == 1 && s.relics.hasRelic(spire::RelicId::FeedbackCoil), u8"起始遗物错误"}
  });
  s.campaign.enter(0);
  s.view = RunState::Fight;
  s.beginFight();
  s.beginPlayerTurn();
  // 去重后的下标依次为脉冲、绝缘壳、回路、强电弧、冷启动。
  s.hand = {2, 2, 0, 3, 4};
  s.drawPile = {0, 0, 1, 1, 1};
  spire::AttackResult r;
  std::string why;
  const bool first = s.playHandCard(0, r, why);
  report_all(u8"回路先攻击，再由线圈补足格挡", {
    {first && r.hpLost == 4 && !r.blockSpent, u8"不能提前使用本牌格挡"},
    {s.block == 5 && s.energy == 2, u8"应获得 3 + 2 格挡"},
    {s.relics.hasRelic(spire::RelicId::FeedbackCoil), u8"缺少起始遗物"}
  });

  RunState t;
  if (!RunState::decode(s.encode(), t) || t.encode() != s.encode()) {
    report(false, u8"机器人存档", u8"读档前后不一致");
    return;
  }
  t.enemyBlock = 3;
  const bool second = t.playHandCard(0, r, why);
  report_all(u8"过载消耗与混合牌结算", {
    {second && r.blockSpent == 5 && r.bonusDamage == 8, u8"过载触发错误"},
    {r.blockLost == 3 && r.hpLost == 9, u8"伤害应先扣敌方格挡"},
    {t.block == 5 && s.enemy == 20, u8"自身格挡或快照错误"}
  });

  const auto saved = t.encode();
  const bool rejected = !t.playHandCard(1, r, why);
  report(rejected && t.encode() == saved, u8"能量不足", u8"无效操作改变了状态");

  t.relics.remove(spire::RelicId::FeedbackCoil);
  const bool boot = t.playHandCard(2, r, why);
  report(boot && t.block == 8 && t.energy == 1,
         u8"卸下线圈", u8"冷启动应只增加 3 格挡");
  const bool pulse = t.playHandCard(0, r, why);
  report(pulse && t.block == 3 && t.enemy == 0 && r.hpLost == 11,
         u8"过载击杀", u8"应保留 3 格挡，实际伤害不超过剩余生命");

  spire::FaultBot bot;
  spire::Combatant target(20);
  bot.gainBlock(4);
  const auto hit = bot.attack(target, 6);
  report(hit.hpLost == 6 && bot.block() == 4, u8"格挡不足", u8"错误触发过载");

  t.campaign.completeBattle(true);
  t.beginReward();
  const bool received = t.reward.size() == 3 && t.takeReward(0);
  const bool entered = received && t.campaign.enter(1);
  if (entered) t.beginFight();
  report(entered && t.drawPile.size() == 11 && t.block == 0,
         u8"机器人战后奖励", u8"新牌应进入下一场战斗，格挡应清零");
}
void test_invalid_card_play_keeps_state() {
  RunState state = make_fighting_state(TowerRole::Guardian);

  const int energy_before = state.energy;
  const auto hand_before = state.hand;

  std::string reason;
  const bool out_of_range_low = !state.canPlayCard(-1, reason);
  const std::string reason_low = reason;

  const bool out_of_range_high =
      !state.canPlayCard(static_cast<int>(hand_before.size()), reason);

  state.energy = 0;
  const bool no_energy = !state.canPlayCard(0, reason);
  const std::string reason_energy = reason;

  report_all("非法出牌被拒绝且不消耗能量与手牌", {
      {out_of_range_low, "负索引应被拒绝"},
      {!reason_low.empty(), "应给出拒绝原因"},
      {out_of_range_high, "越界索引应被拒绝"},
      {no_energy, "能量为 0 时应拒绝出牌"},
      {reason_energy.find("能量") != std::string::npos, "原因应提示能量不足"},
      {state.energy == 0 && state.hand == hand_before, "状态不应被修改"},
      {energy_before == 3, "正常回合能量应为 3"}});
}

void test_play_card_spends_energy_and_moves_to_discard() {
  RunState state = make_fighting_state(TowerRole::Guardian);

  // 找一张 1 费的牌，避免依赖洗牌顺序。
  int index = -1;
  for (int i = 0; i < static_cast<int>(state.hand.size()); ++i) {
    if (state.loadout().cards[state.hand[i]].energyCost == 1) {
      index = i;
      break;
    }
  }

  if (index < 0) {
    report(false, "出牌后扣能量并把牌放进弃牌堆", "手牌中没有 1 费牌");
    return;
  }

  const int energy_before = state.energy;
  const int card_id = state.hand[index];
  const std::size_t discard_before = state.discard.size();

  spire::AttackResult result;
  std::string reason;
  const bool played = state.playHandCard(index, result, reason);

  report_all("出牌后扣能量并把牌放进弃牌堆", {
      {played, "合法出牌应成功"},
      {state.energy == energy_before - 1, "能量应减少 1"},
      {state.discard.size() == discard_before + 1, "弃牌堆应 +1"},
      {state.discard.back() == card_id, "弃牌堆顶应是刚打出的牌"}});
}

void test_draw_reshuffles_discard_into_draw_pile() {
  RunState state = make_fighting_state(TowerRole::Guardian);

  // 把手上和抽牌堆的牌全塞进弃牌堆，制造「抽牌堆空、弃牌堆有牌」。
  state.discard.insert(state.discard.end(), state.hand.begin(), state.hand.end());
  state.hand.clear();
  state.discard.insert(state.discard.end(), state.drawPile.begin(), state.drawPile.end());
  state.drawPile.clear();

  const int total = static_cast<int>(state.discard.size());
  const int drawn = state.drawCards(5);

  const bool reshuffled = drawn == 5 && state.discard.empty() &&
      static_cast<int>(state.drawPile.size()) == total - 5;

  // 两堆皆空时停止抽牌。
  state.drawPile.clear();
  state.discard.clear();
  state.hand.clear();
  const int none = state.drawCards(5);

  report_all("抽牌堆耗尽时洗入弃牌堆，两堆皆空则停止", {
      {total > 5, "测试前弃牌堆应有足够牌"},
      {reshuffled, "应洗牌后继续抽满 5 张"},
      {none == 0 && state.hand.empty(), "两堆皆空时应抽不到牌"}});
}

// ==================== 补充用例：战后选牌 ====================

void test_take_reward_grows_deck() {
  RunState state;
  state.chooseRole(TowerRole::Alchemist);
  state.campaign.enter(0);
  state.view = RunState::Fight;
  state.beginFight();
  state.enemy = 0;
  state.campaign.hp = state.hp;

  const bool won = state.campaign.completeBattle(true);
  state.beginReward();

  const std::size_t deck_before = state.deck.size();
  const int chosen = state.reward.front();
  // 视图必须在 takeReward 之前取样：该函数成功时会把视图切回 Map。
  const bool entered_reward_view = (state.view == RunState::Reward);
  const std::size_t reward_count = state.reward.size();
  const bool taken = state.takeReward(0);

  report_all("战后选牌把卡加入牌组并回到地图", {
      {won, "战斗结算应成功"},
      {entered_reward_view, "应进入选牌界面"},
      {reward_count == 3, "应提供 3 张候选"},
      {taken, "选牌应成功"},
      {state.deck.size() == deck_before + 1, "牌组应 +1"},
      {state.deck.back() == chosen, "牌组末尾应是所选卡"},
      {state.view == RunState::Map, "选牌后应回到地图"}});
}

void test_skip_reward_keeps_deck() {
  RunState state;
  state.chooseRole(TowerRole::Guardian);
  state.campaign.enter(0);
  state.view = RunState::Fight;
  state.beginFight();
  state.enemy = 0;
  state.campaign.hp = state.hp;
  state.campaign.completeBattle(true);
  state.beginReward();

  const auto deck_before = state.deck;
  const bool skipped = state.skipReward();

  report_all("跳过选牌不改变牌组", {
      {skipped, "跳过应成功"},
      {state.deck == deck_before, "牌组应保持不变"},
      {state.view == RunState::Map, "跳过应回到地图"}});
}

void test_rewarded_card_enters_next_battle() {
  RunState state;
  state.chooseRole(TowerRole::Guardian);
  state.campaign.enter(0);
  state.view = RunState::Fight;
  state.beginFight();
  state.enemy = 0;
  state.campaign.hp = state.hp;
  state.campaign.completeBattle(true);
  state.beginReward();
  state.takeReward(0);

  const std::size_t deck_size = state.deck.size();
  const bool entered = state.campaign.enter(0);
  state.beginFight();

  report_all("新获得的牌进入后续战斗的抽牌堆", {
      {entered, "应能进入下一场战斗"},
      {state.drawPile.size() == deck_size, "抽牌堆应等于整副牌组"}});
}

// ==================== 补充用例：敌人意图 ====================

void test_enemy_intent_varies_with_state() {
  const auto calm = planEnemy(Campaign::Boss, 2, false, 0);
  const auto enraged = planEnemy(Campaign::Boss, 2, true, 0);
  const auto strengthened = planEnemy(Campaign::Boss, 2, false, 3);

  report_all("首领狂暴后意图数值提高，力量会叠加到伤害", {
      {calm.hits == 2, "第 2 回合首领应攻击 2 次"},
      {enraged.damage == calm.damage + 2, "狂暴后每次伤害 +2"},
      {strengthened.damage == calm.damage + 3, "力量应叠加到伤害"},
      {calm.valid() && enraged.valid(), "意图数值应在合法范围内"}});
}

// ==================== 用例注册 ====================

struct TestCase {
  const char* name;
  void (*fn)();
};

// 返回码 → 可读说明。编号对应被测代码内部的检查点顺序，
// 若日后改动被测代码的检查顺序，这几张表需同步更新。
const char* const kCampaignMessages[] = {
    "非法进入 / 首层限制 / 同层二次进入",
    "战败不应推进层数",
    "胜利应推进层数且不能跨列",
    "营火回复生命",
    "精英节点判定",
    "营火回复封顶于最大生命",
    "首领节点判定",
    "通关状态与后续进入限制",
    "死亡状态不可进入节点",
    "死亡状态不可结算战斗",
};

const char* const kSaveMessages[] = {
    "存档往返后编码不一致",
    "战斗日志未能还原",
    "牌组未能还原",
    "非法版本号 / 尾部多余数据未被拒绝",
    "三堆并集与牌组不一致的存档未被拒绝",
    "能量超上限的存档未被拒绝",
    "生命与路线生命不一致的存档未被拒绝",
    "截断的存档未被拒绝",
    "营火存档未能还原",
    "地图视图往返失败",
};

const char* const kEnemyMessages[] = {
    "精英首回合应为 5×2",
    "多段攻击的护盾抵扣计算错误",
    "敌人护盾与力量结算错误",
    "破盾计算错误",
    "首领狂暴后伤害应为 18",
    "敌人已死亡仍执行了行动",
    "战斗快照往返失败",
    "旧版 v1 存档兼容失败",
};

const char* const kRewardMessages[] = {
    "初始牌组与静态数据不一致",
    "战斗结算失败",
    "选牌界面候选数量不是 3",
    "候选牌不属于奖励池",
    "候选牌出现重复",
    "选牌界面存档往返失败",
    "选牌状态还原不一致",
    "选牌后未回到地图",
    "所选卡未加入牌组",
    "选牌后再次存档往返失败",
    "牌组在二次往返后不一致",
    "跳过选牌改变了牌组",
    "选牌后无法进入下一层",
    "进入下一层失败",
    "新牌未进入后续战斗的抽牌堆",
};

std::vector<TestCase> all_tests() {
  return {
      // ---- 调用现有自测函数 ----
      {"self_test_campaign_route", [] {
         expect_self_test("【现有】campaignSelfTest 路线推进与节点判定",
                          &campaignSelfTest, kCampaignMessages,
                          sizeof(kCampaignMessages) / sizeof(kCampaignMessages[0]));
       }},
      {"self_test_save_roundtrip", [] {
         expect_self_test("【现有】saveStateSelfTest 存档往返与非法存档拒绝",
                          &saveStateSelfTest, kSaveMessages,
                          sizeof(kSaveMessages) / sizeof(kSaveMessages[0]));
       }},
      {"self_test_enemy_combat", [] {
         expect_self_test("【现有】enemySelfTest 敌人行动与护盾结算",
                          &enemySelfTest, kEnemyMessages,
                          sizeof(kEnemyMessages) / sizeof(kEnemyMessages[0]));
       }},
      {"self_test_card_reward", [] {
         expect_self_test("【现有】rewardSelfTest 战后选牌与牌组成长",
                          &rewardSelfTest, kRewardMessages,
                          sizeof(kRewardMessages) / sizeof(kRewardMessages[0]));
       }},

      // ---- 补充：战斗数值规则 ----
      {"poison_bypasses_block", test_poison_bypasses_block},
      {"damage_consumes_block_first", test_damage_consumes_block_first},
      {"dead_combatant_is_inert", test_dead_combatant_is_inert},
      {"consume_poison_requires_stacks", test_consume_poison_requires_enough_stacks},
      {"invalid_max_hp_throws", test_invalid_max_hp_throws},

      // ---- 补充：角色机制 ----
      {"block_retention_by_character", test_block_retention_differs_by_character},
      {"silent_poison_blade", test_silent_poison_blade},
      {"distinct_character_decks", test_two_characters_have_distinct_decks},

      // ---- 补充：遗物 ----
      {"relic_trigger_timings", test_relic_trigger_timings},
      {"relic_rejects_duplicate", test_relic_manager_rejects_duplicate_and_unknown},
      {"relic_deep_copy", test_relic_manager_deep_copy},

      // ---- 补充：出牌与牌堆 ----
      {"fault_bot", test_fault_bot},
      {"invalid_play_keeps_state", test_invalid_card_play_keeps_state},
      {"play_card_spends_energy", test_play_card_spends_energy_and_moves_to_discard},
      {"draw_reshuffles_discard", test_draw_reshuffles_discard_into_draw_pile},

      // ---- 补充：战后选牌 ----
      {"take_reward_grows_deck", test_take_reward_grows_deck},
      {"skip_reward_keeps_deck", test_skip_reward_keeps_deck},
      {"rewarded_card_enters_battle", test_rewarded_card_enters_next_battle},

      // ---- 补充：敌人意图 ----
      {"enemy_intent_varies", test_enemy_intent_varies_with_state},
  };
}

}  // namespace

int main(int argc, char** argv) {
  const std::string filter = (argc > 1) ? argv[1] : std::string();

  std::printf("========================================\n");
  std::printf(" 卡组构筑冒险 · 单元测试\n");
  if (!filter.empty()) {
    std::printf(" 过滤条件：%s\n", filter.c_str());
  }
  std::printf("========================================\n\n");

  int executed = 0;
  for (const auto& test : all_tests()) {
    if (!filter.empty() &&
        std::string(test.name).find(filter) == std::string::npos) {
      continue;
    }
    ++executed;
    test.fn();
  }

  std::printf("\n========================================\n");
  std::printf(" 执行 %d 个用例：通过 %d，失败 %d\n",
              executed, g_passed, g_failed);
  std::printf("========================================\n");

  if (!g_failures.empty()) {
    std::printf("\n失败明细：\n");
    for (std::size_t i = 0; i < g_failures.size(); ++i) {
      std::printf("  %zu. %s\n", i + 1, g_failures[i].c_str());
    }
  }

  return g_failed == 0 ? 0 : 1;
}