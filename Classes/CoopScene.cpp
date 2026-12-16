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
            // 新状态到达，解锁下一次操作。
            pending_ = false;
            // 先根据新旧状态差算出立绘动作和伤害浮字，再重绘。
            preparePresentation();
            render();
            // 浮字要加在新建的界面之上，所以放在 render 之后。
            playFeedback();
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

        // 上一帧创建的提示标签已经随子节点一起销毁，
        // 这里把指针清空，避免拖拽回调访问到野指针。
        hint_ = nullptr;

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

            panel({centerX - 185, 300}, {370, 265}, kPanel);
            text(i == 0 ? "房主" : "客人", 19, {centerX, 545}, kHintColor);

            const bool chosen = slot.role != TowerRole::Legacy;

            // 已选角色时在卡片里画出角色立绘，和单机选角界面保持一致。
            if (chosen) {
                auto holder = Node::create();
                holder->setPosition({centerX, 432});
                addChild(holder, 2);
                battle::actor(holder, battle::heroLook(slot.role),
                              battle::Motion::Idle, false);
                if (auto node = holder->getChildByName("hero")) {
                    node->setPosition(Vec2::ZERO);
                    node->setScale(0.5f);
                }
            }

            text(chosen ? towerRoleName(slot.role) : "尚未选择角色",
                 28, {centerX, 380}, chosen ? Color3B::WHITE : kHintColor);

            if (chosen) {
                text("生命 " + std::to_string(slot.maxHp), 20,
                     {centerX, 352}, kHintColor);
            }

            text(slot.ready ? "已准备" : "未准备", 21, {centerX, 322},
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

    // ==================== 战斗 ====================

    // 把角色立绘画到指定横坐标。
    // battle::actor 会把节点固定放在 230/865 并命名为 hero/enemy，
    // 这里画完立刻改名并挪位置，避免三个单位互相覆盖。
    void drawActorAt(TowerRole role, battle::Motion motion, float x,
                     bool facingLeft, const std::string& name) {
        battle::actor(this, battle::heroLook(role), motion, facingLeft);
        const char* source = facingLeft ? "enemy" : "hero";
        if (auto node = getChildByName(source)) {
            node->setPosition({x, 420});
            node->setName(name);
        }
    }

    void drawEnemyAt(const CoopState& state, battle::Motion motion, float x) {
        battle::actor(this, enemyLook(state), motion, false);
        if (auto node = getChildByName("hero")) {
            node->setPosition({x, 420});
            node->setName("coop-enemy");
        }
    }

    battle::Look enemyLook(const CoopState& state) const {
        if (state.campaign.current == Campaign::Boss) return battle::Look::Monarch;
        if (state.campaign.current == Campaign::Elite) return battle::Look::Elite;
        return state.enemyVariant ? battle::Look::Sentry : battle::Look::Warden;
    }

    // 生命条：名字 + 当前/上限 + 进度条。
    void meter(float x, const std::string& name, int value, int maximum,
               Color4B color) {
        text(name + "   " + std::to_string(value) + " / " +
                 std::to_string(maximum),
             21, {x, 628});
        panel({x - 120, 606}, {240, 8}, {54, 60, 76, 255});
        if (value > 0 && maximum > 0) {
            panel({x - 120, 606},
                  {240.0f * value / maximum, 8}, color);
        }
    }

    // 敌人意图文本，攻击和增益两种格式。
    std::string intentText(const CoopState& state) const {
        std::string out;
        if (state.intent.hits > 0) {
            out = "攻击 " + std::to_string(state.intent.damage);
            if (state.intent.hits > 1) {
                out += " × " + std::to_string(state.intent.hits);
            }
        } else {
            if (state.intent.guard > 0) {
                out = "格挡 +" + std::to_string(state.intent.guard);
            }
            if (state.intent.strengthGain > 0) {
                if (!out.empty()) out += " / ";
                out += "力量 +" + std::to_string(state.intent.strengthGain);
            }
        }
        return out.empty() ? "蓄势" : out;
    }

    // 在状态副本上试打一张牌，算出实际效果，供拖动时预览。
    // 不改动真实状态。
    std::string cardPreview(const CoopState& state, int index) {
        CoopState copy = state;
        const int actor = copy.actor;
        const int beforeEnemy = copy.enemy;
        const int beforeBlock = copy.players[actor].block;
        const int beforePoison = copy.enemyPoison;

        std::string reason;
        if (!copy.playCard(index, reason)) return reason;

        std::string out;
        const int damage = beforeEnemy - copy.enemy;
        if (damage > 0) out += "伤害 " + std::to_string(damage);

        const int block = copy.players[actor].block - beforeBlock;
        if (block > 0) {
            out += (out.empty() ? "" : " · ") + ("格挡 " + std::to_string(block));
        }

        const int poison = copy.enemyPoison - beforePoison;
        if (poison > 0) {
            out += (out.empty() ? "" : " · ") + ("中毒 " + std::to_string(poison));
        }
        return out.empty() ? "无直接效果" : out;
    }

    // 判断现在能不能打这张牌，不改变真实状态。
    bool canPlayNow(const CoopState& state, int index, std::string& reason) {
        if (!state.isPlayerTurn(session_.myPlayerIndex())) {
            reason = "还没轮到你行动";
            return false;
        }
        CoopState copy = state;
        return copy.playCard(index, reason);
    }

    // 给一张手牌加上拖动与点击出牌。
    // 交互逻辑与单机 attachCard 一致，只是出牌改走 CoopSession。
    void attachCoopCard(int index, const spire::CardDefinition& card,
                        Vec2 origin, bool interactive, int actorIndex) {
        const auto& actorSlot = session_.view().players[actorIndex];
        auto face = battle::cardFace(card, card.energyCost <= actorSlot.energy);
        face->setName("coop-hand-" + std::to_string(index));
        face->setPosition(origin);
        addChild(face, 4);

        if (!interactive) return;

        const bool offensive = card.damage > 0 || card.poison > 0;
        // 攻击和毒牌拖到中间敌人；防御牌拖到自己的立绘。
        const Rect target = offensive
            ? Rect(430, 320, 240, 240)
            : (actorIndex == 0 ? Rect(80, 320, 240, 240)
                               : Rect(780, 320, 240, 240));

        auto glow = DrawNode::create();
        glow->setVisible(false);
        addChild(glow, 5);

        auto listen = EventListenerTouchOneByOne::create();
        listen->setSwallowTouches(true);

        listen->onTouchBegan = [=](Touch* touch, Event*) {
            if (pending_) return false;
            if (!face->getBoundingBox().containsPoint(
                    convertToNodeSpace(touch->getLocation()))) {
                return false;
            }

            std::string reason;
            if (!canPlayNow(session_.view(), index, reason)) {
                if (hint_) hint_->setString(reason);
                return false;
            }

            pending_ = true;
            movedCard_ = false;
            dragStart_ = convertToNodeSpace(touch->getLocation());
            face->stopAllActions();
            face->setPosition(origin);
            face->setLocalZOrder(7);
            face->setScale(1.08f);

            glow->setVisible(true);
            glow->clear();
            glow->drawRect(target.origin, target.origin + Vec2(240, 240),
                           battle::tint(0xffcc7c));
            if (hint_) {
                hint_->setString(
                    (offensive ? "拖到敌人  ·  " : "拖到自己  ·  ") +
                    cardPreview(session_.view(), index));
            }
            return true;
        };

        listen->onTouchMoved = [=](Touch* touch, Event*) {
            const Vec2 point = convertToNodeSpace(touch->getLocation());
            if (point.distance(dragStart_) > 10) movedCard_ = true;
            if (!movedCard_) return;

            face->setPosition(point + Vec2(0, -44));
            face->setScale(.76f);

            const bool matched = target.containsPoint(point);
            glow->clear();
            if (matched) {
                glow->drawSolidRect(target.origin, target.origin + Vec2(240, 240),
                                    battle::tint(0x6aface, .14f));
            }
            glow->drawRect(target.origin, target.origin + Vec2(240, 240),
                           battle::tint(matched ? 0x7bffcb : 0xffcc7c));
        };

        auto finish = [=](Touch* touch, bool cancel) {
            const Vec2 point = convertToNodeSpace(touch->getLocation());
            const bool tap = !movedCard_ && point.distance(dragStart_) <= 10;

            glow->setVisible(false);
            face->setLocalZOrder(4);
            pending_ = false;

            if (!cancel && (tap || target.containsPoint(point))) {
                std::string reason;
                if (!session_.playCard(index, reason)) {
                    if (hint_) hint_->setString(reason);
                    face->runAction(Spawn::create(
                        EaseSineOut::create(MoveTo::create(.15f, origin)),
                        ScaleTo::create(.15f, 1), nullptr));
                }
                return;
            }

            if (hint_) {
                hint_->setString(cancel || point.y < 300
                    ? "已取消出牌" : "目标不对，卡牌已收回");
            }
            face->runAction(Spawn::create(
                EaseSineOut::create(MoveTo::create(.15f, origin)),
                ScaleTo::create(.15f, 1), nullptr));
        };

        listen->onTouchEnded = [finish](Touch* touch, Event*) { finish(touch, false); };
        listen->onTouchCancelled = [finish](Touch* touch, Event*) { finish(touch, true); };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listen, face);
    }

    void renderFight(const CoopState& state) {
        // 战斗背景：两侧光环和石柱，和单机同一套。
        battle::backdrop(this);

        // 顶部信息条。
        panel({0, 655}, {kWidth, 45}, {18, 26, 40, 255});
        text(
            "第 " + std::to_string(state.round) + " 回合 · 第 " +
            std::to_string(state.campaign.floor + 1) + " 层 · " +
            state.enemyName(),
            22, {550, 678}, kTitleColor
        );

        // 三名单位的立绘：左房主、中敌人、右客人。
        drawActorAt(state.players[0].role,
                    state.players[0].alive() ? motionP0_ : battle::Motion::Fall,
                    200.0f, false, "coop-p0");
        drawActorAt(state.players[1].role,
                    state.players[1].alive() ? motionP1_ : battle::Motion::Fall,
                    900.0f, true, "coop-p1");
        drawEnemyAt(state,
                    state.enemy > 0 ? motionEnemy_ : battle::Motion::Fall,
                    550.0f);

        // 三条生命条。
        meter(200.0f, towerRoleName(state.players[0].role),
              state.players[0].hp, state.players[0].maxHp, {96, 203, 181, 255});
        meter(550.0f, state.enemyName(), state.enemy,
              state.campaign.enemyHp(), {239, 118, 106, 255});
        meter(900.0f, towerRoleName(state.players[1].role),
              state.players[1].hp, state.players[1].maxHp, {96, 203, 181, 255});

        // 每个单位的格挡 / 能量 / 中毒 / 遗物。
        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            const float x = i == 0 ? 200.0f : 900.0f;
            text("格挡 " + std::to_string(slot.block) +
                     "   能量 " + std::to_string(slot.energy),
                 19, {x, 372}, {147, 212, 248});

            if (slot.poison > 0) {
                text("中毒 " + std::to_string(slot.poison), 17,
                     {x, 348}, kPoisonColor);
            }

            // 故障机器人的过载提示，和单机一致：
            // 告诉玩家现在格挡够不够触发专属机制。
            if (slot.role == TowerRole::FaultBot && slot.alive()) {
                const bool ready = slot.block >= 5;
                text(ready ? "过载就绪（-5 格挡，+8 伤害）"
                           : "满 5 格挡触发过载",
                     14, {x, 330}, ready ? kGoodColor : kHintColor);
            }

            // 遗物名字直接列在角色下方，替代单机的遗物面板按钮。
            std::string relicText;
            for (const auto& info : slot.relics.getRelicInfos()) {
                if (!relicText.empty()) relicText += " ";
                relicText += "[" + info.name + "]";
            }
            if (!relicText.empty()) {
                text(relicText, 13, {x, 596}, {190, 190, 150});
            }
        }
        text("格挡 " + std::to_string(state.enemyBlock) +
                 "   力量 " + std::to_string(state.enemyStrength) +
                 "   毒 " + std::to_string(state.enemyPoison),
             19, {550, 372}, {236, 194, 163});

        // 敌人意图和攻击目标。
        text("敌方意图  " + intentText(state), 21, {550, 335},
             {255, 185, 138});
        text("目标：" + std::string(towerRoleName(
                 state.players[state.intentTarget].role)),
             17, {550, 310}, {230, 170, 150});

        // 当前行动者。
        const int actor = state.actor;
        const bool mine = session_.myPlayerIndex() == actor;
        text(
            std::string("当前行动：") + towerRoleName(state.players[actor].role) +
            (mine ? "（你）" : "（等待对方）"),
            20, {550, 285}, mine ? kGoodColor : kHintColor
        );

        // 战斗日志：左侧最近 3 条，过宽时自动缩小。
        if (!state.log.empty()) {
            text("战斗日志", 15, {150, 340}, {110, 124, 146});
            const int shown = 3;
            const int first = std::max(
                0, static_cast<int>(state.log.size()) - shown);
            float y = 316.0f;
            for (int i = first; i < static_cast<int>(state.log.size()); ++i) {
                const auto prefix = state.log[i].find(']');
                auto line = text(
                    prefix == std::string::npos
                        ? state.log[i]
                        : state.log[i].substr(prefix + 1),
                    16, {150, y}, {179, 194, 211});
                if (line->getContentSize().width > 300) {
                    line->setScale(300 / line->getContentSize().width);
                }
                y -= 24.0f;
            }
        }

        // 手牌：显示当前行动者的手牌，只有轮到自己时才能操作。
        const PlayerSlot& handOwner = state.players[actor];
        const int count = static_cast<int>(handOwner.hand.size());
        if (count > 0) {
            const float left = 550.0f - (count - 1) * 96.0f;
            for (int i = 0; i < count; ++i) {
                const int cardIndex = handOwner.hand[i];
                const auto& card = handOwner.loadout().cards[cardIndex];
                attachCoopCard(i, card, {left + i * 192.0f, 165.0f}, mine, actor);
            }
        }

        // 底部：能量、牌堆、操作提示、结束回合。
        const PlayerSlot& me = state.players[session_.myPlayerIndex()];
        text("能量 " + std::to_string(me.energy) + " / " +
                 std::to_string(me.loadout().maxEnergy) +
                 "   抽牌堆 " + std::to_string(me.drawPile.size()) +
                 "   弃牌堆 " + std::to_string(me.discard.size()),
             18, {170, 58}, kEnergyColor);

        hint_ = text("攻击和毒牌拖到敌人，防御拖到自己。也可点牌。",
                     17, {550, 58}, kHintColor);
        hint_->setName("battleHint");

        if (mine) {
            button("结束回合  →", {960, 58}, [this] {
                if (!session_.endTurn()) {
                    if (hint_) hint_->setString("现在还不能结束回合");
                }
            }, 22);
        } else {
            text("等待对方结束回合…", 18, {940, 58}, kHintColor);
        }
    }

    // 比较上一帧和新一帧的状态，算出立绘动作和伤害浮字。
    // 联机没有本地结算函数可以插钩子，所以用"状态差"来驱动表现层：
    // 哪一方的生命下降就播受击，谁出手就让谁做攻击动作。
    void preparePresentation() {
        feedback_.clear();
        motionP0_ = motionP1_ = motionEnemy_ = battle::Motion::Idle;

        const CoopState& current = session_.view();
        if (!hasLastView_) {
            lastView_ = current;
            hasLastView_ = true;
            return;
        }

        // 只在两次都处于战斗时比较；跨越阶段（进入选牌、结算）不产生浮字。
        if (current.phase == CoopState::Fight &&
            lastView_.phase == CoopState::Fight) {
            if (current.enemy < lastView_.enemy) {
                feedback_.push_back({
                    "-" + std::to_string(lastView_.enemy - current.enemy),
                    {550, 555}, {255, 150, 130}});
                motionEnemy_ = battle::Motion::Hurt;
                if (lastView_.actor == 0) motionP0_ = battle::Motion::Strike;
                else motionP1_ = battle::Motion::Strike;
            }

            if (current.enemyPoison > lastView_.enemyPoison) {
                feedback_.push_back({
                    "中毒 +" + std::to_string(
                        current.enemyPoison - lastView_.enemyPoison),
                    {550, 515}, kPoisonColor});
                motionEnemy_ = battle::Motion::Venom;
            }

            for (int i = 0; i < kPlayers; ++i) {
                const float x = i == 0 ? 200.0f : 900.0f;
                if (current.players[i].hp < lastView_.players[i].hp) {
                    feedback_.push_back({
                        "-" + std::to_string(
                            lastView_.players[i].hp - current.players[i].hp),
                        {x, 555}, {255, 140, 120}});
                    if (i == 0) motionP0_ = battle::Motion::Hurt;
                    else motionP1_ = battle::Motion::Hurt;
                }

                const int gain =
                    current.players[i].block - lastView_.players[i].block;
                if (gain > 0) {
                    feedback_.push_back({
                        "格挡 +" + std::to_string(gain),
                        {x, 515}, {120, 210, 255}});
                    if (i == 0) motionP0_ = battle::Motion::Guard;
                    else motionP1_ = battle::Motion::Guard;
                }
            }
        }

        lastView_ = current;
    }

    // 把准备好的浮字播放出来：上飘同时淡出。
    void playFeedback() {
        for (const auto& effect : feedback_) {
            auto label = text(effect.label, 26, effect.position, effect.color);
            label->setLocalZOrder(9);
            label->runAction(Sequence::create(
                Spawn::create(MoveBy::create(.65f, {0, 45}),
                              FadeOut::create(.65f), nullptr),
                RemoveSelf::create(), nullptr));
        }
        feedback_.clear();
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

        text("战斗胜利 · 战后选牌", 38, {550, 630}, kTitleColor);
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

        // 和单机结算是同一套远景：天空、群山和尖塔。
        trail::sky(this, false);
        auto ink = trail::brush(this);
        trail::spireTower(ink, 550.0f, 90.0f, 330.0f, 165.0f);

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

    // 立绘动作：由状态差推算，每次重绘时用一次。
    battle::Motion motionP0_ = battle::Motion::Idle;
    battle::Motion motionP1_ = battle::Motion::Idle;
    battle::Motion motionEnemy_ = battle::Motion::Idle;

    // 一帧内要播放的浮字（伤害、格挡、中毒）。
    struct FloatText {
        std::string label;
        cocos2d::Vec2 position;
        cocos2d::Color3B color;
    };
    std::vector<FloatText> feedback_;

    // 上一份用于比较的状态，用来算出立绘动作和浮字。
    CoopState lastView_;
    bool hasLastView_ = false;

    // 拖拽出牌期间的临时状态。
    bool pending_ = false;
    bool movedCard_ = false;
    cocos2d::Vec2 dragStart_;

    // 战斗界面底部的操作提示标签。
    // 拖拽时直接改它的文字，不触发整层重绘，
    // 否则正在拖动的卡牌会被销毁。
    cocos2d::Label* hint_ = nullptr;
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
