#include "CoopScene.h"

// 双人合作模式的全部界面实现。
//
// 界面的组织方式与单机 MapMenuScene 一致：
//   每次状态变化时整层重建（removeAllChildren + 重新添加），
//   不做局部刷新。这样逻辑最简单，也不会出现"忘了更新某个标签"的问题。
//
// 唯一的例外是"什么时候重建"：
//   如果每帧都重建，正在输入的房间号或 IP 会被清掉，动画也会不停重置。
//   所以只有状态的文本表示发生变化时才重建，见 update()。

#include "CoopSession.h"
#include "CoopState.h"
#include "AdventureStage.h"
#include "BattleStage.h"
#include "UIFont.h"
#include "HelloWorldScene.h"

#include "ui/CocosGUI.h"

#include <algorithm>
#include <string>

USING_NS_CC;

namespace coop {
namespace {

// 统一配色，尽量和单机界面的深蓝底色保持一致。
const Color4B kBackground{12, 18, 30, 255};
const Color4B kPanel{30, 40, 56, 255};
const Color4B kPanelActive{52, 68, 94, 255};

const Color3B kTitleColor{235, 204, 143};
const Color3B kHintColor{164, 178, 200};
const Color3B kGoodColor{120, 210, 150};
const Color3B kWarnColor{255, 160, 130};
const Color3B kPoisonColor{155, 220, 140};
const Color3B kEnergyColor{130, 216, 242};

// 界面设计尺寸，和单机一致。
constexpr float kWidth = 1100.0f;
constexpr float kHeight = 700.0f;

class CoopLayer : public Layer {
public:
    CREATE_FUNC(CoopLayer);

    bool init() override {
        if (!Layer::init()) return false;
        installKeyboard();
        addresses_ = localAddresses();

        // 让 update(float) 每帧被调用，用来驱动非阻塞网络。
        scheduleUpdate();
        render();
        return true;
    }

    // 每帧驱动网络收发，并在状态变化时重绘。
    void update(float dt) override {
        session_.update();
        if (session_.sessionState() != SessionState::Ready && (refreshIn_ -= dt) <= 0) {
            refreshIn_ = 3.0f;
            auto addresses = localAddresses();
            if (addresses != addresses_) {
                addresses_ = std::move(addresses);
                addressIndex_ = 0;
                lastKey_.clear();
            }
        }

        const std::string key = renderKey();
        if (key != lastKey_) {
            lastKey_ = key;
            render();
        }
    }

    // 离开场景时主动断开，对方会立刻收到 BYE 回到房间界面。
    void onExit() override {
        session_.close();
        Layer::onExit();
    }

private:
    // ==================== 通用控件 ====================

    Label* text(const std::string& value, float size, Vec2 position,
                Color3B color = Color3B::WHITE) {
        auto label = Label::createWithSystemFont(value, uiFontName(), size);
        label->setPosition(position);
        label->setColor(color);
        addChild(label, 3);
        return label;
    }

    LayerColor* panel(Vec2 position, Size size, Color4B color) {
        auto box = LayerColor::create(color, size.width, size.height);
        box->setAnchorPoint(Vec2::ZERO);
        box->setPosition(position);
        addChild(box, 1);
        return box;
    }

    // 一条简单的血条：背景 + 按比例填充。
    void bar(Vec2 position, float width, int value, int maximum, Color4B fill) {
        panel(position, {width, 8}, {60, 66, 82, 255});
        const float ratio = maximum > 0
            ? std::max(0.0f, std::min(1.0f, static_cast<float>(value) / maximum))
            : 0.0f;
        if (ratio > 0) {
            panel(position, {width * ratio, 8}, fill);
        }
    }

    void button(const std::string& caption, Vec2 position,
                const std::function<void()>& action,
                float size = 23) {
        auto label = Label::createWithSystemFont(caption, uiFontName(), size);
        auto item = MenuItemLabel::create(label, [action](Ref*) { action(); });
        auto menu = Menu::create(item, nullptr);
        menu->setPosition(position);
        addChild(menu, 4);
    }

    // ==================== 重绘判定 ====================

    // 只有当这个字符串变化时才重建界面。
    // 房主用自己的权威状态，客人用房主发来的快照，
    // 再加上本地提示文字，足以覆盖所有需要刷新的情况。
    std::string renderKey() const {
        std::string key;
        key += std::to_string(static_cast<int>(session_.role()));
        key += '|';
        key += std::to_string(static_cast<int>(session_.sessionState()));
        key += '|';
        key += session_.statusText();
        key += '|';
        key += message_;
        key += '|';
        key += addressText_;
        key += typing_ ? "|typing" : "|idle";
        key += session_.roomCode();

        if (session_.connected()) {
            key += '|';
            key += session_.view().encode();
        }
        return key;
    }

    // ==================== 顶层渲染 ====================

    void render() {
        removeAllChildren();

        // 背景铺满整个设计区域。
        auto background = LayerColor::create(kBackground, kWidth, kHeight);
        background->setAnchorPoint(Vec2::ZERO);
        background->setPosition(Vec2::ZERO);
        addChild(background, -10);

        if (session_.sessionState() != SessionState::Ready ||
            (session_.role() == NetRole::Guest && !session_.hasRemoteState())) {
            renderConnect();
            return;
        }

        const CoopState& state = session_.view();

        switch (state.phase) {
        case CoopState::Lobby:  renderLobby(state); break;
        case CoopState::Map:    renderMap(state); break;
        case CoopState::Fight:  renderFight(state); break;
        case CoopState::Camp:   renderCamp(state); break;
        case CoopState::Reward: renderReward(state); break;
        case CoopState::Result: renderResult(state); break;
        }
    }

    // ==================== 连接界面 ====================

    // 按整个矩形命中，空白输入框和文字边缘都可点击。
    void control(Vec2 center, Size size, const std::string& title, Color4B fill,
                 Color3B color, const std::function<void()>& action) {
        panel(center - Vec2(size.width / 2, size.height / 2), size, fill);
        text(title, 22, center, color);
        auto item = MenuItem::create([action](Ref*) { action(); });
        item->setContentSize(size);
        auto menu = Menu::create(item, nullptr);
        menu->setPosition(center);
        addChild(menu, 4);
    }

    void joinEnteredRoom() {
        const bool byCode = validRoomCode(addressText_);
        if (!byCode && !validIPv4(addressText_)) {
            message_ = "请输入 6 位数字房间号或完整的房主 IPv4 地址";
            typing_ = true;
            return;
        }
        message_.clear();
        typing_ = false;
        if (byCode) session_.joinRoom(addressText_);
        else session_.join(addressText_, kDefaultPort);
    }

    void renderConnect() {
        const auto phase = session_.sessionState();
        const Color4B teal{35, 114, 134, 255};
        const Color4B dark{16, 25, 40, 255};
        text("双人合作", 44, {550, 632}, kTitleColor);
        text("两台设备需连接同一局域网", 20, {550, 575}, kHintColor);
        if (addresses_.empty()) {
            text("未检测到局域网 IPv4 地址，可在本机双开测试", 21, {550, 518}, kWarnColor);
        } else {
            text("本机 IP   " + addresses_[addressIndex_] + "     端口   " +
                 std::to_string(kDefaultPort), 22, {550, 518}, kEnergyColor);
            if (addresses_.size() > 1) {
                control({876, 518}, {146, 44}, "切换地址", kPanel, kEnergyColor, [this] {
                    addressIndex_ = (addressIndex_ + 1) % addresses_.size();
                    lastKey_.clear();
                });
            }
        }

        if (phase != SessionState::Idle && phase != SessionState::Closed) {
            panel({180, 155}, {740, 305}, kPanel);
            if (phase == SessionState::Listening) {
                const auto& code = session_.roomCode();
                text(code.empty() ? "通过 IP 加入" : "房间号", 23, {550, 414}, kHintColor);
                text(code.empty() ? (addresses_.empty() ? "127.0.0.1" : addresses_[addressIndex_])
                                  : code, 52, {550, 345}, kTitleColor);
                text(session_.statusText(), 21, {550, 281}, kEnergyColor);
            } else {
                text(phase == SessionState::Ready ? "正在同步房间信息" : session_.statusText(),
                     25, {550, 340}, kEnergyColor);
            }
            control({550, 213}, {244, 56}, phase == SessionState::Listening ? "关闭房间" : "取消连接",
                    kPanelActive, Color3B::WHITE, [this] { session_.reset(); });
            return;
        }

        panel({92, 170}, {432, 290}, kPanel);
        panel({576, 170}, {432, 290}, kPanel);
        text("我是房主", 26, {308, 405}, kTitleColor);
        text("创建后将 6 位房间号", 21, {308, 338}, kHintColor);
        text("告诉另一位玩家", 21, {308, 303}, kHintColor);
        control({308, 232}, {352, 58}, "创建房间", teal, Color3B::WHITE, [this] {
            typing_ = false;
            message_.clear();
            session_.host(kDefaultPort);
        });

        text("我是客人", 26, {792, 405}, kTitleColor);
        const std::string entry = addressText_.empty() && !typing_
            ? "6 位房间号或房主 IP" : addressText_ + (typing_ ? "|" : "");
        control({792, 326}, {352, 60}, entry, typing_ ? kPanelActive : dark,
                typing_ ? kEnergyColor : (addressText_.empty() ? kHintColor : Color3B::WHITE),
                [this] {
                    typing_ = true;
                    message_.clear();
                    if (session_.sessionState() == SessionState::Closed) session_.reset();
                });
        control({792, 232}, {352, 58}, "加入房间", teal, Color3B::WHITE,
                [this] { joinEnteredRoom(); });

        const auto warning = message_.empty() && phase == SessionState::Closed
            ? session_.statusText() : message_;
        if (!warning.empty()) text(warning, 20, {550, 125}, kWarnColor);
        else text(typing_ ? "输入数字和英文句点，退格删除，回车加入" : "点击输入框，输入房间号或房主 IP",
                  19, {550, 125}, kHintColor);
        button("返回主菜单", {550, 62}, [this] {
            Director::getInstance()->replaceScene(HelloWorld::createScene());
        });
    }

    void installKeyboard() {
        auto listener = EventListenerKeyboard::create();
        listener->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
            if (!typing_) return;

            char input = 0;
            switch (code) {
            case EventKeyboard::KeyCode::KEY_0: input = '0'; break;
            case EventKeyboard::KeyCode::KEY_1: input = '1'; break;
            case EventKeyboard::KeyCode::KEY_2: input = '2'; break;
            case EventKeyboard::KeyCode::KEY_3: input = '3'; break;
            case EventKeyboard::KeyCode::KEY_4: input = '4'; break;
            case EventKeyboard::KeyCode::KEY_5: input = '5'; break;
            case EventKeyboard::KeyCode::KEY_6: input = '6'; break;
            case EventKeyboard::KeyCode::KEY_7: input = '7'; break;
            case EventKeyboard::KeyCode::KEY_8: input = '8'; break;
            case EventKeyboard::KeyCode::KEY_9: input = '9'; break;
            case EventKeyboard::KeyCode::KEY_PERIOD: input = '.'; break;
            case EventKeyboard::KeyCode::KEY_BACKSPACE:
                if (!addressText_.empty()) addressText_.pop_back();
                message_.clear();
                lastKey_.clear();
                return;
            case EventKeyboard::KeyCode::KEY_ENTER:
            case EventKeyboard::KeyCode::KEY_KP_ENTER:
                joinEnteredRoom();
                return;
            case EventKeyboard::KeyCode::KEY_ESCAPE:
                typing_ = false;
                lastKey_.clear();
                return;
            default:
                return;
            }

            // IPv4 最长 15 个字符（255.255.255.255）。
            if (input != 0 && addressText_.size() < 15) {
                addressText_ += input;
            }
            message_.clear();
            lastKey_.clear();
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    }

    // ==================== 大厅 ====================

    void renderLobby(const CoopState& state) {
        text("房间大厅", 40, {550, 645}, kTitleColor);
        text(session_.statusText(), 19, {550, 606}, kHintColor);

        // 两名玩家的信息卡片，左右对称。
        for (int i = 0; i < kPlayers; ++i) {
            const float centerX = i == 0 ? 300.0f : 800.0f;
            const PlayerSlot& slot = state.players[i];

            panel({centerX - 185, 330}, {370, 235}, kPanel);
            text(i == 0 ? "房主" : "客人", 19, {centerX, 545}, kHintColor);

            const bool chosen = slot.role != TowerRole::Legacy;
            text(chosen ? towerRoleName(slot.role) : "尚未选择角色",
                 30, {centerX, 495}, chosen ? Color3B::WHITE : kHintColor);

            if (chosen) {
                text("生命 " + std::to_string(slot.maxHp), 20, {centerX, 455}, kHintColor);
                text(slot.loadout().cards.empty() ? "" : "",
                     1, {centerX, 430});
            }

            text(slot.ready ? "已准备" : "未准备", 21, {centerX, 365},
                 slot.ready ? kGoodColor : kHintColor);
        }

        const int me = session_.myPlayerIndex();
        const PlayerSlot& mine = state.players[me];

        // 还没准备之前可以随时换角色；准备之后锁定，
        // 避免"房主已经点开始，角色却变了"的尴尬。
        if (!mine.ready) {
            text("选择你的角色", 22, {550, 285}, kHintColor);

            const TowerRole options[] = {
                TowerRole::Guardian, TowerRole::Alchemist, TowerRole::FaultBot
            };
            for (int i = 0; i < 3; ++i) {
                const float x = 250.0f + i * 300.0f;
                panel({x - 130, 205}, {260, 56},
                      mine.role == options[i] ? kPanelActive : kPanel);
                button(towerRoleName(options[i]), {x, 233},
                       [this, options, i] { session_.chooseRole(options[i]); }, 21);
            }

            // 每个角色的专属机制简述，方便玩家选择。
            const char* notes[] = {
                "回合开始保留护盾",
                "攻击时消耗中毒层数加伤",
                "格挡足够时消耗格挡加伤"
            };
            for (int i = 0; i < 3; ++i) {
                const float x = 250.0f + i * 300.0f;
                text(notes[i], 16, {x, 180}, kHintColor);
            }
        }

        button(mine.ready ? "取消准备" : "准备", {380, 108},
               [this, mine] { session_.setReady(!mine.ready); });

        // 只有房主能开始；客人只能等。
        if (session_.role() == NetRole::Host) {
            button(state.allReady() ? "开始冒险" : "等待双方准备",
                   {720, 108}, [this] {
                       if (!session_.startAdventure()) {
                           message_ = session_.statusText();
                       }
                   });
        } else {
            text("等待房主开始冒险", 20, {720, 108}, kHintColor);
        }

        button("离开房间", {1040, 655}, [this] { session_.close(); }, 18);

        if (!message_.empty()) {
            text(message_, 18, {550, 62}, kWarnColor);
        }
    }

    // ==================== 地图 ====================

    void renderMap(const CoopState& state) {
        // 直接复用单机的地图绘制：山景、连线、路标、顶部底栏。
        // 这样联机和单机的观感完全一致，也少写一大堆绘制代码。
        trail::valley(
            this,
            state.campaign,
            state.players[0].maxHp,
            state.players[0].deck.size()
        );

        for (int row = 0; row < Campaign::floors; ++row) {
            for (int col = 0; col < 3; ++col) {
                if (row == Campaign::floors - 1 && col != 1) continue;

                trail::marker(
                    this,
                    state.campaign,
                    row,
                    col,
                    nodeName(state.campaign.node(row, col))
                );

                if (state.campaign.available(row, col)) {
                    // 任意一方都可以点，指令会经过房主校验。
                    trail::hotspot(
                        this,
                        trail::landmark(row, col) + Vec2(0, -8),
                        {118, 106},
                        "coop-route-" + std::to_string(col),
                        [this, col] { session_.enterNode(col); }
                    );
                }
            }
        }

        // 顶部再补一行两人各自的生命和牌组，单机版只有一个人的数据。
        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            const float x = i == 0 ? 300.0f : 700.0f;
            text(
                std::string(i == 0 ? "房主 " : "客人 ") +
                towerRoleName(slot.role) + "  生命 " +
                std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp) +
                "  牌组 " + std::to_string(slot.deck.size()) + " 张",
                18, {x, 92},
                slot.alive() ? kHintColor : kWarnColor
            );
        }

        button("离开房间", {1040, 655}, [this] { session_.close(); }, 18);
    }

    const char* nodeName(Campaign::Node node) {
        if (node == Campaign::Boss) return u8"首领";
        if (node == Campaign::Elite) return u8"精英";
        if (node == Campaign::Rest) return u8"营火";
        return u8"战斗";
    }

    // ==================== 战斗 ====================

    void renderFight(const CoopState& state) {
        // 顶部信息条。
        panel({0, 655}, {kWidth, 45}, {18, 26, 40, 255});
        text(
            "第 " + std::to_string(state.round) + " 回合 · 第 " +
            std::to_string(state.campaign.floor + 1) + " 层 · " +
            state.enemyName(),
            22, {550, 678}, kTitleColor
        );

        // 三名单位：左玩家0、中敌人、右玩家1。
        renderPlayerPanel(state, 0, {150, 330});
        renderPlayerPanel(state, 1, {950, 330});
        renderEnemyPanel(state, {550, 330});

        // 当前行动者提示。
        const int actor = state.actor;
        const bool mine = session_.myPlayerIndex() == actor;
        text(
            std::string("当前行动：") + towerRoleName(state.players[actor].role) +
            (mine ? "（你）" : "（等待对方）"),
            21, {550, 610}, mine ? kGoodColor : kHintColor
        );

        // 手牌区：只显示当前行动者的手牌。
        const PlayerSlot& handOwner = state.players[actor];
        const int count = static_cast<int>(handOwner.hand.size());
        if (count > 0) {
            const float left = 550.0f - (count - 1) * 96.0f;
            for (int i = 0; i < count; ++i) {
                const int cardIndex = handOwner.hand[i];
                const auto& card = handOwner.loadout().cards[cardIndex];
                const bool affordable = handOwner.energy >= card.energyCost;

                auto face = battle::cardFace(card, affordable);
                face->setPosition({left + i * 192.0f, 150});
                addChild(face, 2);

                if (mine) {
                    // 卡面本身也做成按钮，点一下就出牌。
                    button(" ", {left + i * 192.0f, 150},
                           [this, i] {
                               std::string reason;
                               if (!session_.playCard(i, reason)) {
                                   message_ = reason;
                               } else {
                                   message_.clear();
                               }
                           }, 1);
                }
            }
        }

        // 结束回合按钮只对当前行动者有效。
        if (mine) {
            button("结束回合  →", {960, 70}, [this] {
                if (!session_.endTurn()) {
                    message_ = "现在还不能结束回合";
                }
            }, 22);
        } else {
            text("等待对方结束回合…", 19, {960, 70}, kHintColor);
        }

        // 战斗日志：显示最近 6 条，越靠下越新。
        text("战斗日志", 16, {150, 300}, {130, 146, 170});
        const int shown = 6;
        const int first = std::max(0, static_cast<int>(state.log.size()) - shown);
        float y = 278.0f;
        for (int i = first; i < static_cast<int>(state.log.size()); ++i) {
            text(state.log[i], 15, {150, y}, {150, 166, 188});
            y -= 19.0f;
        }

        // 操作反馈（例如"能量不足"）。
        if (!message_.empty()) {
            text(message_, 19, {550, 40}, kWarnColor);
        }

        // 自己的能量和格挡，单独在右下角强调一下。
        const PlayerSlot& me = state.players[session_.myPlayerIndex()];
        text("你的能量 " + std::to_string(me.energy), 21, {960, 545}, kEnergyColor);
        text("你的格挡 " + std::to_string(me.block), 19, {960, 517}, {122, 204, 240});
    }

    void renderPlayerPanel(const CoopState& state, int index, Vec2 center) {
        const PlayerSlot& slot = state.players[index];
        const bool acting = state.actor == index && state.phase == CoopState::Fight;

        panel({center.x - 130, center.y - 120}, {260, 250},
              acting ? kPanelActive : kPanel);

        text(std::string(index == 0 ? "房主" : "客人"), 17,
             {center.x, center.y + 105}, kHintColor);
        text(towerRoleName(slot.role), 25, {center.x, center.y + 72});

        bar({center.x - 110, center.y + 38}, 220,
            slot.hp, slot.maxHp, {90, 185, 140, 255});
        text("生命 " + std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp),
             18, {center.x, center.y + 18});

        text("格挡 " + std::to_string(slot.block), 17,
             {center.x - 60, center.y - 12}, {122, 204, 240});
        text("能量 " + std::to_string(slot.energy), 17,
             {center.x + 55, center.y - 12}, kEnergyColor);

        if (slot.poison > 0) {
            text("中毒 " + std::to_string(slot.poison), 17,
                 {center.x, center.y - 40}, kPoisonColor);
        }

        // 遗物用小字列出名字，方括号表示。
        const auto relics = slot.relics.getRelicInfos();
        std::string relicLine;
        for (const auto& info : relics) {
            if (!relicLine.empty()) relicLine += " ";
            relicLine += "[" + info.name + "]";
        }
        if (!relicLine.empty()) {
            text(relicLine, 14, {center.x, center.y - 72}, {190, 190, 150});
        }

        // 剩余牌堆信息。
        text("抽 " + std::to_string(slot.drawPile.size()) +
                 "  弃 " + std::to_string(slot.discard.size()),
             15, {center.x, center.y - 100}, {130, 146, 170});
    }

    void renderEnemyPanel(const CoopState& state, Vec2 center) {
        panel({center.x - 145, center.y - 120}, {290, 250}, {58, 30, 38, 255});

        text("敌人", 17, {center.x, center.y + 105}, kHintColor);
        text(state.enemyName(), 25, {center.x, center.y + 72});

        bar({center.x - 120, center.y + 38}, 240,
            state.enemy, state.campaign.enemyHp(), {210, 95, 95, 255});
        text("生命 " + std::to_string(state.enemy) + " / " +
                 std::to_string(state.campaign.enemyHp()),
             18, {center.x, center.y + 18});

        text("格挡 " + std::to_string(state.enemyBlock), 17,
             {center.x - 62, center.y - 12}, {122, 204, 240});
        text("力量 " + std::to_string(state.enemyStrength), 17,
             {center.x + 58, center.y - 12}, {240, 200, 150});

        if (state.enemyPoison > 0) {
            text("中毒 " + std::to_string(state.enemyPoison), 17,
                 {center.x, center.y - 40}, kPoisonColor);
        }

        // 意图：玩家操作前就能看到敌人下一步做什么。
        std::string intentText;
        if (state.intent.hits > 0) {
            intentText = "攻击 " + std::to_string(state.intent.damage);
            if (state.intent.hits > 1) {
                intentText += " × " + std::to_string(state.intent.hits);
            }
        } else {
            intentText = state.intent.guard > 0
                ? "格挡 +" + std::to_string(state.intent.guard)
                : "";
            if (state.intent.strengthGain > 0) {
                if (!intentText.empty()) intentText += " / ";
                intentText += "力量 +" + std::to_string(state.intent.strengthGain);
            }
        }

        text("意图：" + intentText, 19, {center.x, center.y - 72}, {255, 190, 150});
        text("目标：" + std::string(towerRoleName(
                 state.players[state.intentTarget].role)),
             17, {center.x, center.y - 100}, {230, 170, 150});
    }

    // ==================== 营火 ====================

    void renderCamp(const CoopState& state) {
        // 单机版的营火绘制只接受一个角色，这里用它画主画面，
        // 再在下方补齐两人的具体数值。
        trail::campsite(
            this,
            state.players[0].role,
            state.players[0].hp,
            state.players[0].maxHp,
            kCampRestHeal
        );

        text("营火 · 休息", 32, {550, 620}, kTitleColor);

        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            text(
                std::string(i == 0 ? "房主 " : "客人 ") +
                towerRoleName(slot.role) + "  生命 " +
                std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp) +
                "  →  +" + std::to_string(kCampRestHeal),
                21, {550.0f, 560.0f - i * 34.0f}, kHintColor
            );
        }

        text("休息后两人各恢复 " + std::to_string(kCampRestHeal) + " 点生命",
             18, {550, 470}, kHintColor);

        button("休息并继续", {550, 400}, [this] {
            if (!session_.rest()) {
                message_ = "现在不能休息";
            }
        }, 24);

        button("离开房间", {1040, 655}, [this] { session_.close(); }, 18);
    }

    // ==================== 选牌 ====================

    void renderReward(const CoopState& state) {
        const int actor = state.rewardActor;
        const bool mine = actor == session_.myPlayerIndex();
        const PlayerSlot& slot = state.players[actor];

        text("战后选牌", 38, {550, 630}, kTitleColor);
        text(
            std::string("正在由 ") + towerRoleName(slot.role) +
            (mine ? "（你）" : "（对方）") + " 选择",
            23, {550, 585}, mine ? kGoodColor : kHintColor
        );

        const auto& list = state.reward[actor];
        const int count = static_cast<int>(list.size());
        const float left = 550.0f - (count - 1) * 110.0f;

        for (int i = 0; i < count; ++i) {
            const auto& card = slot.loadout().cards[list[i]];
            const float x = left + i * 220.0f;

            auto face = battle::cardFace(card, true);
            face->setPosition({x, 330});
            addChild(face, 2);

            if (mine) {
                button("加入牌组", {x, 210}, [this, i] {
                    if (!session_.pickReward(i)) {
                        message_ = "现在不能选牌";
                    }
                }, 20);
            }
        }

        if (mine) {
            button("跳过，不拿牌", {550, 120}, [this] {
                if (!session_.skipReward()) {
                    message_ = "现在不能跳过";
                }
            }, 20);
        } else {
            text("等待对方选择…", 20, {550, 130}, kHintColor);
        }

        if (!message_.empty()) {
            text(message_, 18, {550, 62}, kWarnColor);
        }
    }

    // ==================== 结算 ====================

    void renderResult(const CoopState& state) {
        const bool win = state.campaign.complete;

        text(win ? "登顶成功！" : "挑战失败", 46, {550, 520},
             win ? kTitleColor : kWarnColor);
        text(
            "第 " + std::to_string(state.campaign.floor + 1) + " 层 · 胜利 " +
            std::to_string(state.campaign.victories) + " 场",
            24, {550, 460}, kHintColor
        );

        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            text(
                std::string(i == 0 ? "房主 " : "客人 ") +
                towerRoleName(slot.role) + "  生命 " +
                std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp) +
                "  牌组 " + std::to_string(slot.deck.size()) + " 张",
                21, {550.0f, 390.0f - i * 32.0f},
                slot.alive() ? kHintColor : kWarnColor
            );
        }

        button("返回主菜单", {550, 240}, [this] {
            Director::getInstance()->replaceScene(HelloWorld::createScene());
        }, 24);
    }

    // ==================== 成员 ====================

    CoopSession session_;

    // 上一次重绘时使用的判定字符串。
    std::string lastKey_;

    // 本地提示，例如"能量不足""请先输入 IP"。
    std::string message_;

    std::vector<std::string> addresses_;
    std::size_t addressIndex_ = 0;
    float refreshIn_ = 3.0f;
    std::string addressText_;
    bool typing_ = false;
};

}  // namespace

cocos2d::Scene* createCoopScene() {
    auto scene = cocos2d::Scene::create();
    auto layer = CoopLayer::create();
    if (!scene || !layer) return nullptr;

    auto director = cocos2d::Director::getInstance();
    const auto size = director->getVisibleSize();
    const auto origin = director->getVisibleOrigin();
    const float scale = std::min(size.width / kWidth, size.height / kHeight);

    layer->setAnchorPoint(cocos2d::Vec2::ZERO);
    layer->setIgnoreAnchorPointForPosition(true);
    layer->setScale(scale);
    layer->setPosition(origin + cocos2d::Vec2(
        (size.width - kWidth * scale) / 2,
        (size.height - kHeight * scale) / 2));
    scene->addChild(layer);
    return scene;
}

}  // namespace coop
