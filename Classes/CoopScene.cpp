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

const Color3B kHintColor{164, 178, 200};
const Color3B kGoodColor{120, 210, 150};

// 房间号长度与 CoopNet.cpp 中的校验规则一致，仅供输入提示使用。
constexpr int kRoomCodeDigits = 6;
constexpr float kAddressRefreshSeconds = 3;  // 等待入房期间定时检查网卡，避免逐帧枚举
// 原版联机页的背景位于场景底下，菜单在文字上方。浮字再高一层，避免被提示盖住。
constexpr int kBackdropLayer = -10, kControlLayer = stage::kCaptionLayer + 1;
constexpr int kFloatLayer = stage::kFeedbackLayer + 1;
constexpr float kMessageY = 62;   // 房间、选牌等页面共用的底部提示行
constexpr float kHeaderHeight = 45;
constexpr float kHeaderY = stage::kHeight - kHeaderHeight;
constexpr float kLeaveX = stage::kWidth - 60;  // 右上角为离开房间按钮保留半个按钮宽
constexpr float kDamageY = 555, kStatusY = kDamageY - 40;  // 浮字分行，避开伤害数字
// 联机战场为左右两名玩家预留相同空间，中央留给敌人。
constexpr float kPlayerInset = 200;
constexpr float kActorY = 420;
constexpr float playerX(int index) {
    return index == 0 ? kPlayerInset : stage::kWidth - kPlayerInset;
}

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
            refreshIn_ = kAddressRefreshSeconds;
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
        addChild(label, stage::kCaptionLayer);
        return label;
    }

    LayerColor* panel(Vec2 position, Size size, Color4B color) {
        auto box = LayerColor::create(color, size.width, size.height);
        box->setAnchorPoint(Vec2::ZERO);
        box->setPosition(position);
        addChild(box, stage::kPanelLayer);
        return box;
    }

    void button(const std::string& caption, Vec2 position,
                const std::function<void()>& action,
                float size = stage::font::button) {
        auto label = Label::createWithSystemFont(caption, uiFontName(), size);
        auto item = MenuItemLabel::create(label, [action](Ref*) { action(); });
        auto menu = Menu::create(item, nullptr);
        menu->setPosition(position);
        addChild(menu, kControlLayer);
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
        auto background = LayerColor::create(kBackground, stage::kWidth, stage::kHeight);
        background->setAnchorPoint(Vec2::ZERO);
        background->setPosition(Vec2::ZERO);
        addChild(background, kBackdropLayer);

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
        text(title, stage::font::control, center, color);
        auto item = MenuItem::create([action](Ref*) { action(); });
        item->setContentSize(size);
        auto menu = Menu::create(item, nullptr);
        menu->setPosition(center);
        addChild(menu, kControlLayer);
    }

    void joinEnteredRoom() {
        const bool byCode = validRoomCode(addressText_);
        if (!byCode && !validIPv4(addressText_)) {
            message_ = "请输入 " + std::to_string(kRoomCodeDigits) + " 位数字房间号或完整的房主 IPv4 地址";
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
        // 标题距画布上边 68，下面两行分别说明连接条件和本机地址。
        constexpr int kConnectTitleFont = 44, kRoomCodeFont = 52, kSyncFont = 25;
        constexpr float kTitleY = stage::kHeight - 68, kSubtitleY = kTitleY - 57;
        constexpr float kAddressY = kSubtitleY - 57, kNoticeY = 125;
        constexpr float kSwitchX = stage::kWidth - 224;
        const Size switchSize(146, 44);  // 给地址右侧的切换按钮预留触摸区域
        // 待连接和连接中两种面板的顶边对齐，入房后显示居中的单面板。
        constexpr float kPanelY = 170, kPanelHeight = 290, kPanelTop = kPanelY + kPanelHeight;
        constexpr float kWaitingWidth = 740, kWaitingBottom = 155;
        constexpr float kCodeLabelY = kPanelTop - 46, kCodeY = kCodeLabelY - 69;
        constexpr float kConnectionStatusY = kCodeY - 64, kSyncY = kCodeY - 5, kCancelY = kWaitingBottom + 58;
        const Size cancelSize(244, 56);
        const Color4B teal{35, 114, 134, 255};
        const Color4B dark{16, 25, 40, 255};
        text("双人合作", kConnectTitleFont, {stage::kCenterX, kTitleY}, stage::ink::title);
        text("两台设备需连接同一局域网", stage::font::body, {stage::kCenterX, kSubtitleY}, kHintColor);
        if (addresses_.empty()) {
            text("未检测到局域网 IPv4 地址，可在本机双开测试", stage::font::emphasis, {stage::kCenterX, kAddressY}, stage::ink::warning);
        } else {
            text("本机 IP   " + addresses_[addressIndex_] + "     端口   " +
                 std::to_string(kDefaultPort), stage::font::control, {stage::kCenterX, kAddressY}, stage::ink::energy);
            if (addresses_.size() > 1) {
                control({kSwitchX, kAddressY}, switchSize, "切换地址", kPanel, stage::ink::energy, [this] {
                    addressIndex_ = (addressIndex_ + 1) % addresses_.size();
                    lastKey_.clear();
                });
            }
        }

        if (phase != SessionState::Idle && phase != SessionState::Closed) {
            panel({stage::kCenterX - kWaitingWidth / 2, kWaitingBottom},
                  {kWaitingWidth, kPanelTop - kWaitingBottom}, kPanel);
            if (phase == SessionState::Listening) {
                const auto& code = session_.roomCode();
                text(code.empty() ? "通过 IP 加入" : "房间号", stage::font::button, {stage::kCenterX, kCodeLabelY}, kHintColor);
                text(code.empty() ? (addresses_.empty() ? "127.0.0.1" : addresses_[addressIndex_])
                                  : code, kRoomCodeFont, {stage::kCenterX, kCodeY}, stage::ink::title);
                text(session_.statusText(), stage::font::emphasis, {stage::kCenterX, kConnectionStatusY}, stage::ink::energy);
            } else {
                text(phase == SessionState::Ready ? "正在同步房间信息" : session_.statusText(),
                     kSyncFont, {stage::kCenterX, kSyncY}, stage::ink::energy);
            }
            control({stage::kCenterX, kCancelY}, cancelSize, phase == SessionState::Listening ? "关闭房间" : "取消连接",
                    kPanelActive, Color3B::WHITE, [this] { session_.reset(); });
            return;
        }

        // 房主和客人面板以画布中线为轴，中间留出 52 的空隙。
        constexpr float kPanelWidth = 432, kPanelGap = 52;
        const Size panelSize(kPanelWidth, kPanelHeight);
        constexpr float hostX = stage::kCenterX - (kPanelWidth + kPanelGap) / 2;
        constexpr float guestX = stage::kWidth - hostX;
        constexpr float kControlWidth = kPanelWidth - 2 * 40;  // 左右内边距
        // 两栏标题、操作按钮对齐，左栏双行说明与右栏输入框共享中间区域。
        constexpr float kHeadingY = kPanelTop - 55, kExplainY = kHeadingY - 67;
        constexpr float kLinePitch = 35, kInputY = kPanelY + 156, kActionY = kPanelY + 62;
        const Size actionSize(kControlWidth, 58), inputSize(kControlWidth, 60);
        panel({hostX - kPanelWidth / 2, kPanelY}, panelSize, kPanel);
        panel({guestX - kPanelWidth / 2, kPanelY}, panelSize, kPanel);
        text("我是房主", stage::font::section, {hostX, kHeadingY}, stage::ink::title);
        text("创建后将 " + std::to_string(kRoomCodeDigits) + " 位房间号", stage::font::emphasis, {hostX, kExplainY}, kHintColor);
        text("告诉另一位玩家", stage::font::emphasis, {hostX, kExplainY - kLinePitch}, kHintColor);
        control({hostX, kActionY}, actionSize, "创建房间", teal, Color3B::WHITE, [this] {
            typing_ = false;
            message_.clear();
            session_.host(kDefaultPort);
        });

        text("我是客人", stage::font::section, {guestX, kHeadingY}, stage::ink::title);
        const std::string entry = addressText_.empty() && !typing_
            ? std::to_string(kRoomCodeDigits) + " 位房间号或房主 IP" : addressText_ + (typing_ ? "|" : "");
        control({guestX, kInputY}, inputSize, entry, typing_ ? kPanelActive : dark,
                typing_ ? stage::ink::energy : (addressText_.empty() ? kHintColor : Color3B::WHITE),
                [this] {
                    typing_ = true;
                    message_.clear();
                    if (session_.sessionState() == SessionState::Closed) session_.reset();
                });
        control({guestX, kActionY}, actionSize, "加入房间", teal, Color3B::WHITE,
                [this] { joinEnteredRoom(); });

        const auto warning = message_.empty() && phase == SessionState::Closed
            ? session_.statusText() : message_;
        if (!warning.empty()) text(warning, stage::font::body, {stage::kCenterX, kNoticeY}, stage::ink::warning);
        else text(typing_ ? "输入数字和英文句点，退格删除，回车加入" : "点击输入框，输入房间号或房主 IP",
                  stage::font::detail, {stage::kCenterX, kNoticeY}, kHintColor);
        button("返回主菜单", {stage::kCenterX, kMessageY}, [this] {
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
            // 输入框可填房间号或 IPv4，最长为四段三位数加三个点。
            constexpr size_t kMaxAddressChars = sizeof("255.255.255.255") - 1;
            if (input != 0 && addressText_.size() < kMaxAddressChars) {
                addressText_ += input;
            }
            message_.clear();
            lastKey_.clear();
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    }

    // ==================== 大厅 ====================

    void renderLobby(const CoopState& state) {
        // 大厅从上到下排列连接状态、两张角色卡、选角按钮和准备区。
        constexpr int kLobbyTitleFont = 40;
        constexpr float kTitleY = stage::kHeight - 55, kConnectionY = kTitleY - 39;
        constexpr float kSlotY = 300, kSlotHeight = 265, kOwnerY = kSlotY + kSlotHeight - 20;
        constexpr float kPortraitY = kSlotY + static_cast<int>(kSlotHeight / 2);
        constexpr float kPortraitScale = .5f;  // 缩小战斗立绘，给名字、生命、准备状态留空间
        constexpr float kNameY = kSlotY + 80, kHealthY = kNameY - 28, kReadyY = kHealthY - 30;
        constexpr float kChooseY = kSlotY - 15, kButtonsY = 108, kButtonOffset = 170;
        constexpr float kReadyX = stage::kCenterX - kButtonOffset, kStartX = stage::kCenterX + kButtonOffset;
        text("房间大厅", kLobbyTitleFont, {stage::kCenterX, kTitleY}, stage::ink::title);
        text(session_.statusText(), stage::font::detail, {stage::kCenterX, kConnectionY}, kHintColor);

        // 两名玩家的信息卡片，左右对称。
        for (int i = 0; i < kPlayers; ++i) {
            constexpr float kSlotWidth = 370, kSlotGap = 130;
            const float centerX = stage::rowX(i, kPlayers, kSlotWidth + kSlotGap);
            const PlayerSlot& slot = state.players[i];

            panel({centerX - kSlotWidth / 2, kSlotY}, {kSlotWidth, kSlotHeight}, kPanel);
            text(i == 0 ? "房主" : "客人", stage::font::detail, {centerX, kOwnerY}, kHintColor);

            const bool chosen = slot.role != TowerRole::Legacy;

            // 已选角色时在卡片里画出角色立绘，和单机选角界面保持一致。
            if (chosen) {
                auto holder = Node::create();
                holder->setPosition({centerX, kPortraitY});
                addChild(holder, stage::kPortraitLayer);
                battle::actor(holder, battle::heroLook(slot.role),
                              battle::Motion::Idle, false);
                if (auto node = holder->getChildByName("hero")) {
                    node->setPosition(Vec2::ZERO);
                    node->setScale(kPortraitScale);
                }
            }

            text(chosen ? towerRoleName(slot.role) : "尚未选择角色",
                 stage::font::cardTitle, {centerX, kNameY}, chosen ? Color3B::WHITE : kHintColor);

            if (chosen) {
                text("生命 " + std::to_string(slot.maxHp), stage::font::body,
                     {centerX, kHealthY}, kHintColor);
            }

            text(slot.ready ? "已准备" : "未准备", stage::font::emphasis, {centerX, kReadyY},
                 slot.ready ? kGoodColor : kHintColor);
        }

        const int me = session_.myPlayerIndex();
        const PlayerSlot& mine = state.players[me];

        // 还没准备之前可以随时换角色；准备之后锁定，
        // 避免"房主已经点开始，角色却变了"的尴尬。
        if (!mine.ready) {
            text("选择你的角色", stage::font::control, {stage::kCenterX, kChooseY}, kHintColor);

            const TowerRole options[] = {
                TowerRole::Guardian, TowerRole::Alchemist, TowerRole::FaultBot
            };
            constexpr int kOptions = sizeof(options) / sizeof(options[0]);
            constexpr float kButtonWidth = 260, kButtonHeight = 56, kButtonY = kChooseY - 52;
            constexpr float kOptionPitch = kButtonWidth + 40;  // 选项之间的留白
            constexpr float kNotesY = kButtonY - kButtonHeight / 2 - 25;  // 专属机制说明紧跟按钮
            for (int i = 0; i < kOptions; ++i) {
                const float x = stage::rowX(i, kOptions, kOptionPitch);
                panel({x - kButtonWidth / 2, kButtonY - kButtonHeight / 2}, {kButtonWidth, kButtonHeight},
                      mine.role == options[i] ? kPanelActive : kPanel);
                button(towerRoleName(options[i]), {x, kButtonY},
                       [this, options, i] { session_.chooseRole(options[i]); }, stage::font::emphasis);
            }

            // 每个角色的专属机制简述，方便玩家选择。
            const char* notes[] = {
                "回合开始保留护盾",
                "攻击时消耗中毒层数加伤",
                "格挡足够时消耗格挡加伤"
            };
            static_assert(sizeof(notes) / sizeof(notes[0]) == kOptions, "角色和说明应一一对应");
            for (int i = 0; i < kOptions; ++i) {
                const float x = stage::rowX(i, kOptions, kOptionPitch);
                text(notes[i], stage::font::note, {x, kNotesY}, kHintColor);
            }
        }

        button(mine.ready ? "取消准备" : "准备", {kReadyX, kButtonsY},
               [this, mine] { session_.setReady(!mine.ready); });

        // 只有房主能开始；客人只能等。
        if (session_.role() == NetRole::Host) {
            button(state.allReady() ? "开始冒险" : "等待双方准备",
                   {kStartX, kButtonsY}, [this] {
                       if (!session_.startAdventure()) {
                           message_ = session_.statusText();
                       }
                   });
        } else {
            text("等待房主开始冒险", stage::font::body, {kStartX, kButtonsY}, kHintColor);
        }

        button("离开房间", {kLeaveX, kHeaderY}, [this] { session_.close(); }, stage::font::hint);

        if (!message_.empty()) {
            text(message_, stage::font::hint, {stage::kCenterX, kMessageY}, stage::ink::warning);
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
            for (int col = 0; col < Campaign::kLaneCount; ++col) {
                if (row == Campaign::floors - 1 && col != Campaign::kBossLane) continue;

                trail::marker(
                    this,
                    state.campaign,
                    row,
                    col,
                    nodeName(state.campaign.node(row, col))
                );

                if (state.campaign.available(row, col)) {
                    // 任意一方都可以点，指令会经过房主校验。
                    trail::routeButton(this, row, col,
                        "coop-route-" + std::to_string(col),
                        [this, col] { session_.enterNode(col); }
                    );
                }
            }
        }

        // 顶部再补一行两人各自的生命和牌组，单机版只有一个人的数据。
        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            // 两行玩家数据分左右两栏，整体略靠左，为右侧前进提示留空间。
            constexpr float kFirstPlayerX = 300, kPlayerPitch = 400, kStatsY = 92;
            const float x = kFirstPlayerX + i * kPlayerPitch;
            text(
                std::string(i == 0 ? "房主 " : "客人 ") +
                towerRoleName(slot.role) + "  生命 " +
                std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp) +
                "  牌组 " + std::to_string(slot.deck.size()) + " 张",
                stage::font::hint, {x, kStatsY},
                slot.alive() ? kHintColor : stage::ink::warning
            );
        }

        button("离开房间", {kLeaveX, kHeaderY}, [this] { session_.close(); }, stage::font::hint);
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
    // battle::actor 默认使用单人站位并命名为 hero/enemy，
    // 这里画完立刻改名并挪位置，避免三个单位互相覆盖。
    void drawActorAt(TowerRole role, battle::Motion motion, float x,
                     bool facingLeft, const std::string& name) {
        battle::actor(this, battle::heroLook(role), motion, facingLeft);
        const char* source = facingLeft ? "enemy" : "hero";
        if (auto node = getChildByName(source)) {
            node->setPosition({x, kActorY});
            node->setName(name);
        }
    }

    void drawEnemyAt(const CoopState& state, battle::Motion motion, float x) {
        battle::actor(this, enemyLook(state), motion, false);
        if (auto node = getChildByName("hero")) {
            node->setPosition({x, kActorY});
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
        constexpr float kBarY = 606, kLabelY = kBarY + 22;  // 名称居于血条上方
        text(name + "   " + std::to_string(value) + " / " +
                 std::to_string(maximum),
             stage::font::emphasis, {x, kLabelY});
        constexpr float kMeterWidth = 240;  // 三人横排，血条比单人版略窄
        const Vec2 left(x - kMeterWidth / 2, kBarY);
        panel(left, {kMeterWidth, stage::kBarHeight}, stage::ink::barTrack);
        if (value > 0 && maximum > 0) {
            panel(left,
                  {kMeterWidth * value / maximum, stage::kBarHeight}, color);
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
        addChild(face, stage::kCardLayer);

        if (!interactive) return;

        const bool offensive = card.damage > 0 || card.poison > 0;
        // 攻击和毒牌拖到中间敌人；防御牌拖到自己的立绘。
        // 三个站位各占一块正方形判定区，留出单位之间的空隙。
        constexpr float kTargetSide = 240, kTargetBottom = 320;
        const auto target = battle::dropTarget(offensive ? stage::kCenterX : playerX(actorIndex),
                                                kTargetBottom, kTargetSide, kTargetSide);

        auto glow = DrawNode::create();
        glow->setVisible(false);
        addChild(glow, stage::kGlowLayer);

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
            face->setLocalZOrder(stage::kDragLayer);
            face->setScale(battle::kPickupScale);

            glow->setVisible(true);
            battle::highlight(glow, target);
            if (hint_) {
                hint_->setString(
                    (offensive ? "拖到敌人  ·  " : "拖到自己  ·  ") +
                    cardPreview(session_.view(), index));
            }
            return true;
        };

        listen->onTouchMoved = [=](Touch* touch, Event*) {
            const Vec2 point = convertToNodeSpace(touch->getLocation());
            if (point.distance(dragStart_) > battle::kTapSlop) movedCard_ = true;
            if (!movedCard_) return;

            face->setPosition(point + Vec2(0, battle::kDragOffsetY));
            face->setScale(battle::kDragScale);

            const bool matched = target.containsPoint(point);
            battle::highlight(glow, target, matched);
        };

        auto finish = [=](Touch* touch, bool cancel) {
            const Vec2 point = convertToNodeSpace(touch->getLocation());
            const bool tap = !movedCard_ && point.distance(dragStart_) <= battle::kTapSlop;

            glow->setVisible(false);
            face->setLocalZOrder(stage::kCardLayer);
            pending_ = false;

            if (!cancel && (tap || target.containsPoint(point))) {
                std::string reason;
                if (!session_.playCard(index, reason)) {
                    if (hint_) hint_->setString(reason);
                    battle::returnCard(face, origin);
                }
                return;
            }

            if (hint_) {
                hint_->setString(cancel || point.y < battle::kCancelHintY
                    ? "已取消出牌" : "目标不对，卡牌已收回");
            }
            battle::returnCard(face, origin);
        };

        listen->onTouchEnded = [finish](Touch* touch, Event*) { finish(touch, false); };
        listen->onTouchCancelled = [finish](Touch* touch, Event*) { finish(touch, true); };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listen, face);
    }

    void renderFight(const CoopState& state) {
        // 顶栏文字对齐奇数高度的上中点。两侧状态按角色脚下的基线向下排。
        constexpr float kHeaderTextY = stage::kHeight - static_cast<int>(kHeaderHeight / 2);
        constexpr float kUnitY = kActorY - 48, kPoisonY = kUnitY - 24;
        constexpr float kOverloadY = kPoisonY - 18, kRelicsY = 596;
        // 中间三行依次显示敌方意图、目标和当前行动者。
        constexpr float kIntentY = kUnitY - 37, kLinePitch = 25;
        constexpr float kTargetY = kIntentY - kLinePitch, kTurnY = kTargetY - kLinePitch;
        // 操作区在手牌下方，等待文案比结束回合按钮长，中心向左挪。
        constexpr float kControlsY = 58, kEnergyX = 170, kFinishX = stage::kWidth - 140;
        constexpr float kWaitX = kFinishX - 20;
        const Color4B header(18, 26, 40, 255);
        const Color3B relicName(190, 190, 150), targetName(230, 170, 150);
        // 战斗背景：两侧光环和石柱，和单机同一套。
        battle::backdrop(this);

        // 顶部信息条。
        panel({0, kHeaderY}, {stage::kWidth, kHeaderHeight}, header);
        text(
            "第 " + std::to_string(state.round) + " 回合 · 第 " +
            std::to_string(state.campaign.floor + 1) + " 层 · " +
            state.enemyName(),
            stage::font::control, {stage::kCenterX, kHeaderTextY}, stage::ink::title
        );

        // 三名单位的立绘：左房主、中敌人、右客人。
        drawActorAt(state.players[0].role,
                    state.players[0].alive() ? motionP0_ : battle::Motion::Fall,
                    playerX(0), false, "coop-p0");
        drawActorAt(state.players[1].role,
                    state.players[1].alive() ? motionP1_ : battle::Motion::Fall,
                    playerX(1), true, "coop-p1");
        drawEnemyAt(state,
                    state.enemy > 0 ? motionEnemy_ : battle::Motion::Fall,
                    stage::kCenterX);

        // 三条生命条。
        meter(playerX(0), towerRoleName(state.players[0].role),
              state.players[0].hp, state.players[0].maxHp, stage::ink::playerHealth);
        meter(stage::kCenterX, state.enemyName(), state.enemy,
              state.campaign.enemyHp(), stage::ink::enemyHealth);
        meter(playerX(1), towerRoleName(state.players[1].role),
              state.players[1].hp, state.players[1].maxHp, stage::ink::playerHealth);

        // 每个单位的格挡 / 能量 / 中毒 / 遗物。
        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            const float x = playerX(i);
            text("格挡 " + std::to_string(slot.block) +
                     "   能量 " + std::to_string(slot.energy),
                 stage::font::detail, {x, kUnitY}, stage::ink::playerStats);

            if (slot.poison > 0) {
                text("中毒 " + std::to_string(slot.poison), stage::font::compact,
                     {x, kPoisonY}, stage::ink::poison);
            }

            // 故障机器人的过载提示，和单机一致：
            // 告诉玩家现在格挡够不够触发专属机制。
            if (slot.role == TowerRole::FaultBot && slot.alive()) {
                const bool ready = slot.block >= spire::FaultBot::cost;
                text(battle::overloadHint(slot.block),
                     stage::font::compactHint, {x, kOverloadY}, ready ? kGoodColor : kHintColor);
            }

            // 遗物名字直接列在角色下方，替代单机的遗物面板按钮。
            std::string relicText;
            for (const auto& info : slot.relics.getRelicInfos()) {
                if (!relicText.empty()) relicText += " ";
                relicText += "[" + info.name + "]";
            }
            if (!relicText.empty()) {
                text(relicText, stage::font::footnote, {x, kRelicsY}, relicName);
            }
        }
        text("格挡 " + std::to_string(state.enemyBlock) +
                 "   力量 " + std::to_string(state.enemyStrength) +
                 "   毒 " + std::to_string(state.enemyPoison),
             stage::font::detail, {stage::kCenterX, kUnitY}, stage::ink::enemyStats);

        // 敌人意图和攻击目标。
        text("敌方意图  " + intentText(state), stage::font::emphasis, {stage::kCenterX, kIntentY},
             stage::ink::intent);
        text("目标：" + std::string(towerRoleName(
                 state.players[state.intentTarget].role)),
             stage::font::compact, {stage::kCenterX, kTargetY}, targetName);

        // 当前行动者。
        const int actor = state.actor;
        const bool mine = session_.myPlayerIndex() == actor;
        text(
            std::string("当前行动：") + towerRoleName(state.players[actor].role) +
            (mine ? "（你）" : "（等待对方）"),
            stage::font::body, {stage::kCenterX, kTurnY}, mine ? kGoodColor : kHintColor
        );

        // 战斗日志：左侧最近 3 条，过宽时自动缩小。
        if (!state.log.empty()) {
            constexpr float kLogWidth = 300, kLogPitch = 24;  // 左侧日志栏
            constexpr float kLogTitleY = 340;
            text("战斗日志", stage::font::logTitle, {kLogWidth / 2, kLogTitleY}, stage::ink::logHeading);
            const int shown = stage::kRecentEvents;
            const int first = std::max(
                0, static_cast<int>(state.log.size()) - shown);

            float y = kLogTitleY - kLogPitch;
            for (int i = first; i < static_cast<int>(state.log.size()); ++i) {
                const auto prefix = state.log[i].find(']');
                auto line = text(
                    prefix == std::string::npos
                        ? state.log[i]
                        : state.log[i].substr(prefix + 1),
                    stage::font::note, {kLogWidth / 2, y}, stage::ink::logLine);
                if (line->getContentSize().width > kLogWidth) {
                    line->setScale(kLogWidth / line->getContentSize().width);
                }
                y -= kLogPitch;
            }
        }

        // 手牌：显示当前行动者的手牌，只有轮到自己时才能操作。
        const PlayerSlot& handOwner = state.players[actor];
        const int count = static_cast<int>(handOwner.hand.size());
        if (count > 0) {
            // 联机牌间留 22 个设计单位，手牌略高于单人版。
            constexpr float kHandPitch = battle::kCardWidth + 22;
            constexpr float kHandY = 165;
            for (int i = 0; i < count; ++i) {
                const int cardIndex = handOwner.hand[i];
                const auto& card = handOwner.loadout().cards[cardIndex];
                attachCoopCard(i, card, {stage::rowX(i, count, kHandPitch), kHandY}, mine, actor);
            }
        }

        // 底部：能量、牌堆、操作提示、结束回合。
        const PlayerSlot& me = state.players[session_.myPlayerIndex()];
        text("能量 " + std::to_string(me.energy) + " / " +
                 std::to_string(me.loadout().maxEnergy) +
                 "   抽牌堆 " + std::to_string(me.drawPile.size()) +
                 "   弃牌堆 " + std::to_string(me.discard.size()),
             stage::font::hint, {kEnergyX, kControlsY}, stage::ink::energy);

        hint_ = text("攻击和毒牌拖到敌人，防御拖到自己。也可点牌。",
                     stage::font::compact, {stage::kCenterX, kControlsY}, kHintColor);
        hint_->setName("battleHint");

        if (mine) {
            button("结束回合  →", {kFinishX, kControlsY}, [this] {
                if (!session_.endTurn()) {
                    if (hint_) hint_->setString("现在还不能结束回合");
                }
            }, stage::font::control);
        } else {
            text("等待对方结束回合…", stage::font::hint, {kWaitX, kControlsY}, kHintColor);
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
                    {stage::kCenterX, kDamageY}, stage::ink::damage});
                motionEnemy_ = battle::Motion::Hurt;
                if (lastView_.actor == 0) motionP0_ = battle::Motion::Strike;
                else motionP1_ = battle::Motion::Strike;
            }

            if (current.enemyPoison > lastView_.enemyPoison) {
                feedback_.push_back({
                    "中毒 +" + std::to_string(
                        current.enemyPoison - lastView_.enemyPoison),
                    {stage::kCenterX, kStatusY}, stage::ink::poison});
                motionEnemy_ = battle::Motion::Venom;
            }

            for (int i = 0; i < kPlayers; ++i) {
                const float x = playerX(i);
                if (current.players[i].hp < lastView_.players[i].hp) {
                    feedback_.push_back({
                        "-" + std::to_string(
                            lastView_.players[i].hp - current.players[i].hp),
                        {x, kDamageY}, stage::ink::hurt});
                    if (i == 0) motionP0_ = battle::Motion::Hurt;
                    else motionP1_ = battle::Motion::Hurt;
                }

                const int gain =
                    current.players[i].block - lastView_.players[i].block;
                if (gain > 0) {
                    feedback_.push_back({
                        "格挡 +" + std::to_string(gain),
                        {x, kStatusY}, stage::ink::armor});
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
            auto label = text(effect.label, stage::font::section, effect.position, effect.color);
            battle::floatFeedback(label, kFloatLayer);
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

        // 联机营火在场景上半部展示两人回复预览，下方仍能看到营火。
        constexpr int kCampTitleFont = 32;
        constexpr float kTitleY = stage::kHeight - 80, kFirstY = kTitleY - 60, kPlayerPitch = 34;
        constexpr float kHealHintY = kFirstY - 90, kRestY = kHealHintY - 70;
        text("营火 · 休息", kCampTitleFont, {stage::kCenterX, kTitleY}, stage::ink::title);

        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            text(
                std::string(i == 0 ? "房主 " : "客人 ") +
                towerRoleName(slot.role) + "  生命 " +
                std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp) +
                "  →  +" + std::to_string(kCampRestHeal),
                stage::font::emphasis, {stage::kCenterX, kFirstY - i * kPlayerPitch}, kHintColor
            );
        }

        text("休息后两人各恢复 " + std::to_string(kCampRestHeal) + " 点生命",
             stage::font::hint, {stage::kCenterX, kHealHintY}, kHintColor);

        button("休息并继续", {stage::kCenterX, kRestY}, [this] {
            if (!session_.rest()) {
                message_ = "现在不能休息";
            }
        }, stage::font::heading);

        button("离开房间", {kLeaveX, kHeaderY}, [this] { session_.close(); }, stage::font::hint);
    }

    // ==================== 选牌 ====================

    void renderReward(const CoopState& state) {
        const int actor = state.rewardActor;
        const bool mine = actor == session_.myPlayerIndex();
        const PlayerSlot& slot = state.players[actor];

        // 联机共用战斗卡面，加入按钮在卡片下沿之外，跳过和等待提示共用底部区域。
        constexpr int kRewardTitleFont = 38;
        constexpr float kTitleY = stage::kHeight - 70, kChooserY = kTitleY - 45;
        constexpr float kCardY = stage::kCenterY - 20;
        constexpr float kJoinY = kCardY - battle::kCardHeight / 2 - 37;
        constexpr float kSkipY = kJoinY - 90, kWaitingY = kSkipY + 10;
        text("战斗胜利 · 战后选牌", kRewardTitleFont, {stage::kCenterX, kTitleY}, stage::ink::title);
        text(
            std::string("正在由 ") + towerRoleName(slot.role) +
            (mine ? "（你）" : "（对方）") + " 选择",
            stage::font::button, {stage::kCenterX, kChooserY}, mine ? kGoodColor : kHintColor
        );

        const auto& list = state.reward[actor];
        const int count = static_cast<int>(list.size());
        constexpr float kRewardPitch = battle::kCardWidth + 50;  // 给加入牌组按钮留白

        for (int i = 0; i < count; ++i) {
            const auto& card = slot.loadout().cards[list[i]];
            const float x = stage::rowX(i, count, kRewardPitch);

            auto face = battle::cardFace(card, true);
            face->setPosition({x, kCardY});
            addChild(face, stage::kPortraitLayer);

            if (mine) {
                button("加入牌组", {x, kJoinY}, [this, i] {
                    if (!session_.pickReward(i)) {
                        message_ = "现在不能选牌";
                    }
                }, stage::font::body);
            }
        }

        if (mine) {
            button("跳过，不拿牌", {stage::kCenterX, kSkipY}, [this] {
                if (!session_.skipReward()) {
                    message_ = "现在不能跳过";
                }
            }, stage::font::body);
        } else {
            text("等待对方选择…", stage::font::body, {stage::kCenterX, kWaitingY}, kHintColor);
        }

        if (!message_.empty()) {
            text(message_, stage::font::hint, {stage::kCenterX, kMessageY}, stage::ink::warning);
        }
    }

    // ==================== 结算 ====================

    void renderResult(const CoopState& state) {
        const bool win = state.campaign.complete;

        // 尖塔在两人结算文字后居中，原稿塔身全宽与高度相同。
        constexpr float kTowerBase = 90, kTowerHeight = 330, kTowerHalfWidth = kTowerHeight / 2;
        constexpr float kTitleY = stage::kHeight - 180, kResultY = kTitleY - 60;
        constexpr float kFirstY = kResultY - 70, kRowPitch = 32, kBackY = 240;
        // 和单机结算是同一套远景：天空、群山和尖塔。
        trail::sky(this, false);
        auto ink = trail::brush(this);
        trail::spireTower(ink, stage::kCenterX, kTowerBase, kTowerHeight, kTowerHalfWidth);

        text(win ? "登顶成功！" : "挑战失败", stage::font::banner, {stage::kCenterX, kTitleY},
             win ? stage::ink::title : stage::ink::warning);
        text(
            "第 " + std::to_string(state.campaign.floor + 1) + " 层 · 胜利 " +
            std::to_string(state.campaign.victories) + " 场",
            stage::font::heading, {stage::kCenterX, kResultY}, kHintColor
        );

        for (int i = 0; i < kPlayers; ++i) {
            const PlayerSlot& slot = state.players[i];
            text(
                std::string(i == 0 ? "房主 " : "客人 ") +
                towerRoleName(slot.role) + "  生命 " +
                std::to_string(slot.hp) + " / " + std::to_string(slot.maxHp) +
                "  牌组 " + std::to_string(slot.deck.size()) + " 张",
                stage::font::emphasis, {stage::kCenterX, kFirstY - i * kRowPitch},
                slot.alive() ? kHintColor : stage::ink::warning
            );
        }

        button("返回主菜单", {stage::kCenterX, kBackY}, [this] {
            Director::getInstance()->replaceScene(HelloWorld::createScene());
        }, stage::font::heading);
    }

    // ==================== 成员 ====================

    CoopSession session_;

    // 上一次重绘时使用的判定字符串。
    std::string lastKey_;

    // 本地提示，例如"能量不足""请先输入 IP"。
    std::string message_;

    std::vector<std::string> addresses_;
    std::size_t addressIndex_ = 0;
    float refreshIn_ = kAddressRefreshSeconds;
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

    stage::fit(layer);
    scene->addChild(layer);
    return scene;
}

}  // namespace coop
