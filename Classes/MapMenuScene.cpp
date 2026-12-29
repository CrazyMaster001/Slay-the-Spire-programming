#include "MapMenuScene.h"
#include "HelloWorldScene.h"
#include "Campaign.h"
#include "RunState.h"
#include "RunArchive.h"
#include <map>
#include "UIFont.h"
#include "SummitStage.h"

#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <vector>

USING_NS_CC;

namespace {
const Color3B kEnemyBuff(240, 210, 140);  // 敌人获得增益时的金色浮字
constexpr int kTextLayer = 2, kMenuLayer = kTextLayer + 1;  // 按钮覆盖普通文字
const Color3B kArchiveError(255, 150, 130);  // 记录读写失败时的警示色
// 三种列表的可用空间不同，分别按历史按钮、卡面和日志行高确定每页容量。
constexpr int kHistoryRows = 5;
constexpr int kDeckColumns = 5;
constexpr int kLogRows = 8;
// 行距取自原版排版。历史项是可点击按钮，日志行只展示文字，因而后者更密。
constexpr float kListTitleY = stage::kHeight - 80;
constexpr float kPageButtonOffset = 250;  // 左右翻页按钮分别偏离页码的距离
constexpr float kLogPagerOffset = 290;    // 日志页码旁还有保留条数，额外让出文字宽度
constexpr int kFeedbackFont = 27, kLogHeadingFont = 30;
// 进度和历史记录均轮换写入两个文件，读写必须遍历同一组槽位。
constexpr int kSaveSlots = 2;
constexpr float kHistoryPitch = 65;
constexpr float kLogPitch = 49;
constexpr float kDeckPitch = battle::kCardWidth + 22;
constexpr float kHomePitch = 85;  // 首页从底部向上依次排四个入口
constexpr float kHomeBottom = 65;
enum HomeRow { BackToMenu, History, Start, ContinueRun };
constexpr float homeButtonY(int row) { return kHomeBottom + row * kHomePitch; }

int pageCount(int count, int capacity) {
    // 向上取整，空列表仍显示第 1 页。
    return std::max(1, (count + capacity - 1) / capacity);
}
}  // namespace

class TowerScene : public Layer, private RunState {
private:
    bool home = true;
    bool hasSaved = false;
    bool saveFailed = false;
    bool foundSaveFile = false;

    RunState saved;
    RunArchive archive;
    bool archiveFailed = false;
    bool showingHistory = false;
    int historyIndex = -1;
    int historyPage = 0;
    // 顺序与结算页签数组一致。
    enum SummaryTab { Overview, Deck, Relics };
    int summaryTab = Overview;
    int summaryPage = 0;


    bool pending = false;
    battle::Motion heroMotion = battle::Motion::Idle;
    battle::Motion enemyMotion = battle::Motion::Idle;
    Vec2 dragStart;
    bool movedCard = false;
    bool choosingRole = false;
    bool showingRelics = false;
    bool showingLog = false;
    int logPage = 0;

    struct Feedback {
        std::string label;
        Vec2 position;
        Color3B color;
    };

    std::vector<Feedback> feedback;

    std::string message =
        u8"拖到目标松手出牌，拖回手牌区取消。";

    Label* text(
        const std::string& value,
        float size,
        Vec2 position,
        Color3B color = Color3B::WHITE) {

        auto label = Label::createWithSystemFont(
            value,
            uiFontName(),
            size
        );

        label->setPosition(position);
        label->setColor(color);
        addChild(label, kTextLayer);

        return label;
    }

    LayerColor* panel(
        Vec2 position,
        Size size,
        Color4B color) {

        auto node = LayerColor::create(
            color,
            size.width,
            size.height
        );

        node->setPosition(position);
        addChild(node);

        return node;
    }

    void button(
        const std::string& title,
        Vec2 position,
        const std::function<void()>& callback) {

        auto label = Label::createWithSystemFont(
            title,
            uiFontName(),
            stage::font::button
        );

        auto item = MenuItemLabel::create(
            label,
            [callback](Ref*) {
                callback();
            }
        );

        auto menu = Menu::create(item, nullptr);
        menu->setPosition(position);
        addChild(menu, kMenuLayer);
    }

    std::string savePath(int slot) {
        return FileUtils::getInstance()->getWritablePath() +
               "cardtower-run-" +
               std::to_string(slot) +
               ".dat";
    }

    void load() {
        auto files = FileUtils::getInstance();

        for (int i = 0; i < kSaveSlots; ++i) {
            if (!files->isFileExist(savePath(i))) {
                continue;
            }

            foundSaveFile = true;

            RunState candidate;

            if (RunState::decode(
                    files->getStringFromFile(savePath(i)),
                    candidate) &&
                (!hasSaved ||
                 candidate.revision > saved.revision)) {

                saved = candidate;
                hasSaved = true;
            }
        }
    }

    void persist() {
        if (home) {
            return;
        }

        ensureRunId();
        ++revision;

        const auto data = encode();
        const auto path = savePath(int(revision % kSaveSlots));

        RunState verified;
        auto files = FileUtils::getInstance();

        saveFailed =
            !valid() ||
            !files->writeStringToFile(data, path) ||
            !RunState::decode(
                files->getStringFromFile(path),
                verified
            ) ||
            verified.encode() != data;

        if (saveFailed) {
            --revision;
            return;
        }

        saved = static_cast<RunState&>(*this);
        hasSaved = true;
        archiveResult();
    }

    std::string archivePath(int slot) const {
        return FileUtils::getInstance()->getWritablePath() + "cardtower-history-" +
               std::to_string(slot) + ".dat";
    }

    // 两个历史文件轮流写入。读取时跳过坏文件，保留版本号最大的有效记录。
    void loadArchive() {
        auto files = FileUtils::getInstance();
        bool foundFile = false, loadedValidArchive = false;
        for (int slot = 0; slot < kSaveSlots; ++slot) {
            const auto path = archivePath(slot);
            if (!files->isFileExist(path)) {
                continue;
            }
            foundFile = true;
            RunArchive candidate;
            if (RunArchive::decode(files->getStringFromFile(path), candidate) &&
                (!loadedValidArchive || candidate.revision > archive.revision)) {
                archive = candidate;
                loadedValidArchive = true;
            }
        }
        archiveFailed = foundFile && !loadedValidArchive;
    }

    void archiveResult() {
        if (!runFinished(*this) || archive.contains(runId)) {
            return;
        }
        // 写盘并回读验证成功后再替换内存中的历史，失败时仍可查看上一版。
        auto candidate = archive;
        if (!candidate.add(*this, static_cast<long long>(std::time(nullptr)))) {
            return;
        }
        const auto path = archivePath(static_cast<int>(candidate.revision % kSaveSlots));
        auto files = FileUtils::getInstance();
        RunArchive verified;
        archiveFailed = !files->writeStringToFile(candidate.encode(), path) ||
                        !RunArchive::decode(files->getStringFromFile(path), verified) ||
                        verified.encode() != candidate.encode();
        if (!archiveFailed) {
            archive = candidate;
        }
    }

    void redrawSummary() {
        pending = true;
        scheduleOnce(
            [this](float) {
                pending = false;
                render();
            },
            0, "refresh");
    }

    void renderHistory() {
        constexpr float kFirstRowY = 480, kPagerY = 155;  // 标题下方到翻页按钮之间排五行
        constexpr float kDescriptionY = kListTitleY - 55;
        constexpr float kEmptyY = stage::kCenterY + 10;  // 空状态略高于画布中心
        constexpr float kBackY = kPagerY - 70;
        text(u8"冒险记录", stage::font::pageTitle, {stage::kCenterX, kListTitleY}, stage::ink::title);
        text(u8"最近 " + std::to_string(RunArchive::kMaxRecords) + u8" 局 · 点击查看结算、路线、牌组与遗物", stage::font::emphasis, {stage::kCenterX, kDescriptionY});
        if (archive.records.empty()) {
            text(u8"还没有已结束的冒险，完成一局后会自动记录。", stage::font::button, {stage::kCenterX, kEmptyY});
        }
        const int pages = pageCount(static_cast<int>(archive.records.size()), kHistoryRows);
        historyPage = std::max(0, std::min(historyPage, pages - 1));
        for (int i = historyPage * kHistoryRows;
             i < static_cast<int>(archive.records.size()) && i < (historyPage + 1) * kHistoryRows; ++i) {
            const auto& record = archive.records[i];
            const auto& state = record.state;
            const auto title = recordDate(record.endedAt) + "   " + towerRoleName(state.role) +
                               (state.campaign.complete ? u8" · 通关" : u8" · 失败") + u8" · 第 " +
                               std::to_string(state.campaign.displayFloor()) + u8" 层";
            button(title, {stage::kCenterX, kFirstRowY - (i % kHistoryRows) * kHistoryPitch}, [this, i] {
                if (pending) {
                    return;
                }
                historyIndex = i;
                summaryTab = Overview;
                summaryPage = 0;
                redrawSummary();
            });
        }
        text(std::to_string(historyPage + 1) + " / " + std::to_string(pages), stage::font::body, {stage::kCenterX, kPagerY});
        if (historyPage > 0) {
            button(u8"上一页", {stage::kCenterX - kPageButtonOffset, kPagerY}, [this] {
                if (pending) {
                    return;
                }
                --historyPage;
                redrawSummary();
            });
        }
        if (historyPage + 1 < pages) {
            button(u8"下一页", {stage::kCenterX + kPageButtonOffset, kPagerY}, [this] {
                if (pending) {
                    return;
                }
                ++historyPage;
                redrawSummary();
            });
        }
        button(u8"返回首页", {stage::kCenterX, kBackY}, [this] {
            if (pending) {
                return;
            }
            showingHistory = false;
            home = true;
            redrawSummary();
        });
    }

    void renderSummary(const RunState& state, bool historical) {
        const auto date =
            historical ? recordDate(archive.records[historyIndex].endedAt) : std::string();
        // 结算页底部按钮成对居中，单个返回按钮占用同一行。错误信息放在按钮下方。
        constexpr float kActionY = 56, kActionPitch = 332, kErrorY = kActionY - 42;
        constexpr float kDeckPagerY = 122, kEmptyRelicY = 226;
        summit::vista(this, state, date);
        const std::string tabs[] = {u8"概览", u8"最终牌组  " + std::to_string(state.deck.size()),
                                    u8"持有遗物  " + std::to_string(state.relics.size())};
        constexpr int kTabCount = sizeof(tabs) / sizeof(tabs[0]);
        for (int tab = 0; tab < kTabCount; ++tab) {
            summit::tab(this, tab, kTabCount, tabs[tab], summaryTab == tab, [this, tab] {
                if (pending || summaryTab == tab) {
                    return;
                }
                summaryTab = tab;
                summaryPage = 0;
                redrawSummary();
            });
        }
        if (summaryTab == Overview) {
            summit::routeLine(this, state.campaign);
        } else if (summaryTab == Deck) {
            std::map<int, int> counts;
            for (int card : state.deck) {
                ++counts[card];
            }
            const std::vector<std::pair<int, int>> entries(counts.begin(), counts.end());
            const int total = static_cast<int>(entries.size());
            const int pages = pageCount(total, kDeckColumns);
            summaryPage = std::max(0, std::min(summaryPage, pages - 1));
            const int start = summaryPage * kDeckColumns;
            const int shown = std::min(kDeckColumns, total - start);
            for (int index = 0; index < shown; ++index) {
                const auto& entry = entries[start + index];
                summit::deckCard(this, state.loadout().cards[entry.first], entry.second,
                                 stage::rowX(index, shown, kDeckPitch));
            }
            text(std::to_string(summaryPage + 1) + " / " + std::to_string(pages), stage::font::detail, {stage::kCenterX, kDeckPagerY});
            if (summaryPage > 0) {
                button(u8"上一页", {stage::kCenterX - kPageButtonOffset, kDeckPagerY}, [this] {
                    if (pending) {
                        return;
                    }
                    --summaryPage;
                    redrawSummary();
                });
            }
            if (summaryPage + 1 < pages) {
                button(u8"下一页", {stage::kCenterX + kPageButtonOffset, kDeckPagerY}, [this] {
                    if (pending) {
                        return;
                    }
                    ++summaryPage;
                    redrawSummary();
                });
            }
        } else {
            const auto infos = state.relics.getRelicInfos();
            if (infos.empty()) {
                text(u8"本局没有获得遗物", stage::font::heading, {stage::kCenterX, kEmptyRelicY});
            }
            for (int index = 0; index < static_cast<int>(infos.size()); ++index) {
                summit::relicDisplay(this, infos[index], index, static_cast<int>(infos.size()));
            }
        }
        if (historical) {
            summit::action(this, {stage::kCenterX, kActionY}, u8"返回记录列表", "back-list", false, [this] {
                if (pending) {
                    return;
                }
                historyIndex = -1;
                redrawSummary();
            });
        } else {
            summit::action(this, {stage::kCenterX - kActionPitch / 2, kActionY}, u8"开始新的挑战", "new-challenge", true,
                           [this] { showRoleSelection(); });
            summit::action(this, {stage::kCenterX + kActionPitch / 2, kActionY}, u8"查看冒险记录", "history", false, [this] {
                if (pending) {
                    return;
                }
                archiveResult();
                showingHistory = true;
                historyIndex = -1;
                historyPage = 0;
                redrawSummary();
            });
            if (archiveFailed) {
                text(u8"本局记录保存失败，请稍后重试。", stage::font::compact, {stage::kCenterX, kErrorY}, kArchiveError);
            }
        }
    }

    void showRoleSelection() {
        if (pending) {
            return;
        }

        choosingRole = true;
        pending = true;

        scheduleOnce(
            [this](float) {
                pending = false;
                render();
            },
            0,
            "refresh"
        );
    }

    void newRun(TowerRole selected) {
        if (pending || !choosingRole) {
            return;
        }

        const auto nextRevision =
            hasSaved ? saved.revision : revision;

        static_cast<RunState&>(*this) = RunState();

        revision = nextRevision;
        campaign.generate(rng);
        chooseRole(selected);

        choosingRole = false;
        showingRelics = false;
        showingHistory = false;
        showingLog = false;
        summaryTab = Overview;
        summaryPage = 0;
        home = false;

        refresh();
    }

    void refresh() {
        persist();
        pending = true;

        scheduleOnce(
            [this](float) {
                render();

                const bool animated = !feedback.empty();

                for (const auto& effect : feedback) {
                    auto label = text(
                        effect.label,
                        kFeedbackFont,
                        effect.position,
                        effect.color
                    );

                    battle::floatFeedback(label, stage::kFeedbackLayer);
                }

                feedback.clear();

                if (animated) {
                    // 原版在挥击收招后即允许下一次操作，不等待浮字完全消失。
                    constexpr float kInputLockSeconds = .38f;
                    scheduleOnce(
                        [this](float) {
                            pending = false;
                        },
                        kInputLockSeconds,
                        "unlock"
                    );
                } else {
                    pending = false;
                }
            },
            0,
            "refresh"
        );
    }

    void renderCombatLog() {
        constexpr float kFirstRowY = 550, kPagerY = 115;  // 顶部留标题，底部留操作区
        constexpr float kLogMargin = 70, kLineGap = 3;  // 日志正文与画布边、相邻行的净距
        constexpr float kBackY = kPagerY - 60;
        text(u8"战斗日志 · 按结算顺序", kLogHeadingFont, {stage::kCenterX, kListTitleY}, stage::ink::title);
        const int pages = pageCount(static_cast<int>(log.size()), kLogRows);
        logPage = std::max(0, std::min(logPage, pages - 1));
        for (int i = logPage * kLogRows; i < static_cast<int>(log.size()) && i < (logPage + 1) * kLogRows; ++i) {
            auto label =
                text(std::to_string(i + 1) + ". " + log[i], stage::font::hint, {stage::kCenterX, kFirstRowY - (i % kLogRows) * kLogPitch});
            label->setDimensions(stage::kWidth - 2 * kLogMargin, kLogPitch - kLineGap);  // 两侧留白，行间留缝
            label->setAlignment(TextHAlignment::LEFT, TextVAlignment::CENTER);
        }
        text(
            std::to_string(logPage + 1) + " / " + std::to_string(pages) + u8" · 保留最近 " +
                std::to_string(maxLogLines) + u8" 条事件",
            stage::font::hint, {stage::kCenterX, kPagerY});
        if (logPage > 0) {
            button(u8"上一页", {stage::kCenterX - kLogPagerOffset, kPagerY}, [this] {
                if (pending) {
                    return;
                }
                --logPage;
                redrawSummary();
            });
        }
        if (logPage + 1 < pages) {
            button(u8"下一页", {stage::kCenterX + kLogPagerOffset, kPagerY}, [this] {
                if (pending) {
                    return;
                }
                ++logPage;
                redrawSummary();
            });
        }
        button(u8"返回", {stage::kCenterX, kBackY}, [this] {
            if (pending) {
                return;
            }
            showingLog = false;
            redrawSummary();
        });
    }

    std::string intentText() const {
        if (intent.hits) {
            return u8"攻击 " +
                   std::to_string(intent.damage) +
                   (intent.hits > 1
                        ? u8" × " + std::to_string(intent.hits)
                        : "");
        }

        std::string result =
            intent.guard
                ? u8"格挡 +" + std::to_string(intent.guard)
                : "";

        if (intent.strengthGain) {
            result += (result.empty() ? "" : " / ");
            result += u8"力量 +" +
                      std::to_string(intent.strengthGain);
        }

        return result;
    }

    const char* nodeName(Campaign::Node node) {
        if (node == Campaign::Boss) return u8"首领";
        if (node == Campaign::Elite) return u8"精英";
        if (node == Campaign::Rest) return u8"营火";
        return u8"战斗";
    }

    void enterNode(int column) {
        if (pending || !campaign.enter(column)) {
            return;
        }

        if (campaign.current == Campaign::Rest) {
            view = Camp;
            refresh();
            return;
        }

        beginFight();
        startTurn();

        message = u8"拖到目标松手出牌，拖回手牌区取消。";
        view = Fight;

        refresh();
    }

    void renderMap() {
        trail::valley(this, campaign, loadout().maxHp, deck.size());
        for (int row = 0; row < Campaign::floors; ++row) {
            for (int column = 0; column < Campaign::kLaneCount; ++column) {
                if (row == Campaign::floors - 1 && column != Campaign::kBossLane) {
                    continue;
                }
                trail::marker(this, campaign, row, column, nodeName(campaign.node(row, column)));
                if (campaign.available(row, column)) {
                    trail::routeButton(this, row, column,
                                   "route-" + std::to_string(column),
                                   [this, column] { enterNode(column); });
                }
            }
        }
    }

    void renderCamp() {
        const int maximum = loadout().maxHp;
        // 预览只在副本上休息。点击后才推进真实楼层，满血时也能离开营火。
        Campaign preview = campaign;
        preview.rest(maximum);
        const int heal = preview.hp - campaign.hp;
        trail::campsite(this, role, campaign.hp, maximum, heal);
        trail::hotspot(this, trail::restCenter(),
                       {2 * trail::kRestHalfWidth, 2 * trail::kRestHalfHeight}, "rest", [this, maximum, heal] {
            if (pending || view != Camp || !campaign.rest(maximum)) {
                return;
            }
            pending = true;
            hp = campaign.hp;
            view = Map;
            persist();
            static_cast<Label*>(getChildByName("restCaption"))->setString(u8"整装出发");
            static_cast<Label*>(getChildByName("health"))
                ->setString(u8"生命  " + std::to_string(hp) + " / " + std::to_string(maximum));
            // 血条先填满，浮字继续上升，最后停留片刻再切回地图。
            constexpr float kHealSeconds = .55f, kRiseSeconds = .85f, kLeaveSeconds = 1.05f;
            if (auto recovery = getChildByName("recovery")) {
                recovery->runAction(ScaleTo::create(kHealSeconds, 1, 1));
            }
            // 回复量从营地角色上方浮出，浅绿色与血条相呼应。
            const Vec2 healOrigin(320, 435);
            constexpr float kRise = 48;
            constexpr int kHealFont = 30;
            constexpr unsigned kHealColor = 0x8fffd2;
            auto gain =
                trail::caption(this, heal > 0 ? u8"生命 +" + std::to_string(heal) : u8"精力充沛",
                               kHealFont, healOrigin, kHealColor);
            gain->runAction(MoveBy::create(kRiseSeconds, {0, kRise}));
            scheduleOnce(
                [this](float) {
                    render();
                    pending = false;
                },
                kLeaveSeconds, "leaveCamp");
        });
    }

    void startTurn() {
        beginPlayerTurn();

        updateEnemyIntent();
        drawCards(kHandLimit);
    }

    std::string cardPreview(int index) const {
        RunState copy = static_cast<const RunState&>(*this);
        spire::AttackResult result{};
        std::string reason;
        if (!copy.playHandCard(index, result, reason)) {
            return reason;
        }
        std::string preview;
        if (copy.enemy != enemy) preview += u8"敌方生命 -" + std::to_string(enemy - copy.enemy);
        if (copy.enemyBlock < enemyBlock) preview += u8"  破盾 " + std::to_string(enemyBlock - copy.enemyBlock);
        if (result.blockSpent)
            preview += u8"  过载 +" + std::to_string(result.bonusDamage);
        if (copy.block != block || result.blockSpent)
            preview += u8"  我方格挡 " + std::to_string(block) + u8" → " + std::to_string(copy.block);
        if (copy.enemyPoison != enemyPoison) preview += u8"  毒层 " + std::to_string(enemyPoison) + u8" → " +std::to_string(copy.enemyPoison);
        return preview;
    }

    void attachCard(int index, const spire::CardDefinition& card, Vec2 origin) {
        auto face = battle::cardFace(card, card.energyCost <= energy);
        face->setName("hand-" + std::to_string(index));
        face->setPosition(origin);
        addChild(face, stage::kCardLayer);
        const bool offensive = card.damage > 0 || card.poison > 0;
        // 单人目标从台面上沿延伸到角色名上方，左右各留半个目标宽度。
        constexpr float kTargetBottom = 348, kTargetWidth = 300, kTargetHeight = 270;
        const auto target = battle::dropTarget(offensive ? battle::kEnemyX : battle::kHeroX,
                                                kTargetBottom, kTargetWidth, kTargetHeight);
        auto glow = DrawNode::create();
        glow->setVisible(false);
        addChild(glow, stage::kGlowLayer);
        auto hint = static_cast<Label*>(getChildByName("battleHint"));
        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [=](Touch* touch, Event*) {
            if (pending ||
                !face->getBoundingBox().containsPoint(convertToNodeSpace(touch->getLocation()))) {
                return false;
            }
            std::string reason;
            if (!canPlayCard(index, reason)) {
                hint->setString(reason);
                return false;
            }
            pending = true;
            movedCard = false;
            dragStart = convertToNodeSpace(touch->getLocation());
            face->stopAllActions();
            face->setPosition(origin);
            face->setLocalZOrder(stage::kDragLayer);
            face->setScale(battle::kPickupScale);
            glow->setVisible(true);
            battle::highlight(glow, target);
            hint->setString((offensive ? u8"拖到敌人  ·  " : u8"拖到自己  ·  ") +
                            cardPreview(index));
            return true;
        };
        listener->onTouchMoved = [=](Touch* touch, Event*) {
            const Vec2 point = convertToNodeSpace(touch->getLocation());
            if (point.distance(dragStart) > battle::kTapSlop) {
                movedCard = true;
            }
            if (!movedCard) {
                return;
            }
            face->setPosition(point + Vec2(0, battle::kDragOffsetY));
            face->setScale(battle::kDragScale);
            const bool matched = target.containsPoint(point);
            battle::highlight(glow, target, matched);
        };
        // 轻触可直接出牌。拖动后必须命中目标，系统取消触摸时一律收回。
        const auto finishDrag = [=](Touch* touch, bool cancel) {
            const Vec2 point = convertToNodeSpace(touch->getLocation());
            const bool tap = !movedCard && point.distance(dragStart) <= battle::kTapSlop;
            glow->setVisible(false);
            face->setLocalZOrder(stage::kCardLayer);
            pending = false;
            if (!cancel && (tap || target.containsPoint(point))) {
                play(index);
                return;
            }
            hint->setString(cancel || point.y < battle::kCancelHintY ? u8"已取消出牌" : u8"目标不对，卡牌已收回");
            battle::returnCard(face, origin);
        };
        listener->onTouchEnded = [finishDrag](Touch* touch, Event*) {
            finishDrag(touch, false);
        };
        listener->onTouchCancelled = [finishDrag](Touch* touch, Event*) {
            finishDrag(touch, true);
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, face);
    }

    void play(int index) {
        if (pending) {
            return;
        }
        spire::AttackResult result;
        std::string reason;
        // Copy the definition before the validated operation removes the hand entry.
        if (!canPlayCard(index, reason)) {
            message = reason;
            redrawSummary();
            return;
        }
        const auto card = loadout().cards[hand[index]];
        const int oldBlock = block;
        if (!playHandCard(index, result, reason)) {
            return;
        }

        heroMotion = card.poison   ? battle::Motion::Venom
                     : card.damage ? battle::Motion::Strike
                                   : battle::Motion::Guard;
        if (card.damage || card.poison) {
            enemyMotion = battle::Motion::Hurt;
        }

        message = u8"使用" + card.name;

        if (card.damage) {
            message += u8" · 伤害 " +
                       std::to_string(result.hpLost);

            if (result.blockLost) {
                message += u8" · 抵挡 " +
                           std::to_string(result.blockLost);
            }

            if (result.poisonConsumed) {
                message += u8" · 毒伤加成 +" +
                           std::to_string(result.bonusDamage);
            }

            feedback.push_back({
                result.hpLost
                    ? "-" + std::to_string(result.hpLost)
                    : u8"格挡",
                {battle::kEnemyX, battle::kFeedbackY},
                stage::ink::damage
            });
        }

        if (result.blockSpent) {
            message += u8" · 过载消耗 " + std::to_string(result.blockSpent) +
                       u8" 格挡，伤害 +" + std::to_string(result.bonusDamage);
        }
        if (block != oldBlock || result.blockSpent) {
            feedback.push_back({
                u8"格挡 " + std::to_string(oldBlock) + u8" → " + std::to_string(block),
                {battle::kHeroX, battle::kFeedbackY}, stage::ink::armor
            });
        }

        if (card.poison) {
            feedback.push_back({
                u8"中毒 +" + std::to_string(card.poison),
                {battle::kEnemyX, battle::kFeedbackY},
                stage::ink::poison
            });
        }

        if (enemy == 0) {
            message = u8"战斗胜利！你击败了" + std::string(enemyName()) + u8"。";
        }

        refresh();
    }

    void pickReward(int index) {
        if (pending ||
            index < 0 ||
            index >= static_cast<int>(reward.size())) {
            return;
        }

        const int card = reward[index];

        if (!takeReward(index)) {
            return;
        }

        constexpr float kPickMessageY = stage::kCenterY - 20;  // 选牌反馈避开中间的标题
        feedback.push_back({
            u8"获得「" + loadout().cards[card].name + u8"」",
            {stage::kCenterX, kPickMessageY},
            stage::ink::title
        });

        refresh();
    }

    void endTurn() {
        if (pending ||
            view != Fight ||
            hp <= 0 ||
            enemy <= 0) {
            return;
        }

        // 遗物先结算，再执行敌人的中毒和行动。
        const int previousBlock = block;

        applyTurnEndRelics();

        if (block > previousBlock) {
            feedback.push_back({
                u8"遗物格挡 +" +
                std::to_string(block - previousBlock),
                {battle::kHeroX, battle::kFeedbackY},
                stage::ink::armor
            });
        }

        const int poisonDamage = resolveEnemyPoison();

        if (poisonDamage) {
            feedback.push_back({
                u8"毒伤 -" + std::to_string(poisonDamage),
                {battle::kEnemyX, battle::kFeedbackY},
                stage::ink::poison
            });
        }

        if (!enemy) {
            message = u8"中毒伤害击败了敌人";
            refresh();
            return;
        }

        const auto action = intent;
        const auto description = intentText();
        const int damage = resolveEnemy();
        enemyMotion = action.hits ? battle::Motion::Strike : battle::Motion::Guard;
        if (action.hits) {
            heroMotion = damage ? battle::Motion::Hurt : battle::Motion::Guard;
        }

        discard.insert(
            discard.end(),
            hand.begin(),
            hand.end()
        );

        hand.clear();

        message =
            u8"敌人" + description +
            u8"；你受到 " + std::to_string(damage) +
            u8" 点伤害。";

        if (action.hits) {
            feedback.push_back({
                damage
                    ? "-" + std::to_string(damage)
                    : u8"全部格挡",
                {battle::kHeroX, battle::kFeedbackY},
                damage
                    ? stage::ink::hurt
                    : stage::ink::armor
            });
        } else {
            feedback.push_back({
                description,
                {battle::kEnemyX, battle::kFeedbackY},
                kEnemyBuff
            });
        }

        if (hp == 0) {
            message =
                u8"挑战失败。再试一次，合理使用防御牌。";
        } else {
            startTurn();
        }

        refresh();
    }

    void toggleRelicPanel() {
        if (pending) {
            return;
        }

        showingRelics = !showingRelics;
        pending = true;

        scheduleOnce(
            [this](float) {
                pending = false;
                render();
            },
            0,
            "refresh"
        );
    }

    void renderRelics() {
        // 遗物名在框内靠上，说明与名称围绕面板中心上下对称。
        constexpr float kTitleY = stage::kHeight - 90;
        constexpr float kEmptyY = stage::kCenterY + 50, kBackY = 100;
        constexpr float kTextHalfGap = 20;
        const Color4B relicSurface(37, 46, 61, 255);
        text(
            u8"我的遗物",
            stage::font::pageTitle,
            {stage::kCenterX, kTitleY},
            stage::ink::title
        );

        const auto infos = relics.getRelicInfos();

        if (infos.empty()) {
            text(u8"当前没有遗物", stage::font::heading, {stage::kCenterX, kEmptyY});
        }

        constexpr float kPanelWidth = 900, kPanelHeight = 100;
        constexpr float kPanelGap = 30;  // 相邻遗物说明框之间的空白
        float y = kTitleY - kPanelHeight;

        for (const auto& info : infos) {
            panel(
                {stage::kCenterX - kPanelWidth / 2, y - kTextHalfGap - kPanelHeight / 2},
                {kPanelWidth, kPanelHeight},
                relicSurface
            );

            text(
                info.name,
                stage::font::section,
                {stage::kCenterX, y},
                stage::ink::title
            );

            text(
                info.description,
                stage::font::body,
                {stage::kCenterX, y - 2 * kTextHalfGap},
                stage::ink::body
            );

            y -= kPanelHeight + kPanelGap;
        }

        button(
            u8"返回",
            {stage::kCenterX, kBackY},
            [this] {
                toggleRelicPanel();
            }
        );
    }

    void render() {
        removeAllChildren();

        const Color4B canvasColor(18, 23, 36, 255);  // 冒险页的深蓝底色
        panel(
            {0, 0},
            {stage::kWidth, stage::kHeight},
            canvasColor
        );

        if (showingHistory) {
            if (historyIndex >= 0 && historyIndex < static_cast<int>(archive.records.size())) {
                renderSummary(archive.records[historyIndex].state, true);
            } else {
                renderHistory();
            }
            return;
        }

        if (choosingRole) {
            selection::hall(this);
            // 取消区居中于选角页底栏，点击范围向左右延伸，便于触摸。
            const Size cancelArea(158, 53);
            constexpr unsigned kCancelText = 0xe6d9c2;
            for (auto role : {TowerRole::Guardian, TowerRole::FaultBot, TowerRole::Alchemist}) {
                selection::portal(this, role, [this, role] { newRun(role); });
            }
            trail::caption(this, u8"取 消", stage::font::control, {stage::kCenterX, selection::kCancelY}, kCancelText);
            trail::hotspot(this, {stage::kCenterX, selection::kCancelY}, cancelArea, "cancel", [this] {
                if (pending) {
                    return;
                }
                choosingRole = false;
                redrawSummary();
            });
            return;
        }

        if (home) {
            // 主标题、保存说明和进度行均以最上方的继续按钮为基准。
            constexpr float kProgressY = homeButtonY(ContinueRun) + 45;
            constexpr float kSaveHintY = kProgressY + 55;
            constexpr float kTitleY = kSaveHintY + 90;
            // 错误信息置于底部两按钮之间，按原稿向下取整。
            constexpr float kErrorY = homeButtonY(BackToMenu) + static_cast<int>(kHomePitch / 2);
            text(
                u8"灰烬之塔",
                stage::font::banner,
                {stage::kCenterX, kTitleY},
                stage::ink::title
            );

            text(
                u8"路线与战斗进度会在每次操作后自动保存。",
                stage::font::button,
                {stage::kCenterX, kSaveHintY}
            );

            if (foundSaveFile && !hasSaved) {
                text(
                    u8"旧存档无法读取，请开始新的冒险。",
                    stage::font::body,
                    {stage::kCenterX, kProgressY},
                    stage::ink::warning
                );
            }

            if (hasSaved) {
                button(
                    runFinished(saved) ? u8"查看本局结算" : u8"继续游戏",
                    {stage::kCenterX, homeButtonY(ContinueRun)},
                    [this] {
                        if (pending) {
                            return;
                        }

                        static_cast<RunState&>(*this) = saved;

                        home = false;
                        showingRelics = false;

                        message =
                            u8"已恢复上次的战斗与路线状态。";

                        refresh();
                    }
                );

                text(
                    std::string(towerRoleName(saved.role)) +
                    u8" · 第 " +
                    std::to_string(
                        saved.campaign.displayFloor()
                    ) +
                    u8" 层 · 生命 " +
                    std::to_string(saved.campaign.hp) +
                    " / " +
                    std::to_string(saved.loadout().maxHp),
                    stage::font::emphasis,
                    {stage::kCenterX, kProgressY}
                );
            }

            button(
                hasSaved
                    ? u8"重新开始（覆盖旧进度）"
                    : u8"开始冒险",
                {stage::kCenterX, homeButtonY(Start)},
                [this] {
                    showRoleSelection();
                }
            );

            button(u8"冒险记录 (" + std::to_string(archive.records.size()) + ")",
                {stage::kCenterX, homeButtonY(History)}, [this] {
                    if (pending) {
                        return;
                    }
                    showingHistory = true;
                    historyIndex = -1;
                    historyPage = 0;
                    redrawSummary();
                });
            button(u8"返回主菜单", {stage::kCenterX, homeButtonY(0)}, [this] {
                if (pending) return;
                if (auto menu = HelloWorld::createScene()) {
                    pending = true;
                    Director::getInstance()->replaceScene(menu);
                }
            });
            if (archiveFailed) text(u8"记录文件读取或保存失败，原记录未覆盖", stage::font::compact, {stage::kCenterX, kErrorY}, kArchiveError);
            return;
        }

        // 顶栏左右放保存状态、返回入口，中间两项各自按中文标题宽度留白。
        constexpr float kToolbarY = stage::kHeight - 15;
        constexpr float kSaveX = 125, kBackX = stage::kWidth - 130;
        constexpr float kRelicsX = stage::kCenterX - 120, kLogX = stage::kCenterX + 100;
        const Color3B saveError(255, 120, 110), saveSuccess(150, 180, 160);
        text(
            saveFailed
                ? u8"保存失败，请勿退出"
                : u8"进度已自动保存",
            stage::font::note,
            {kSaveX, kToolbarY},
            saveFailed
                ? saveError
                : saveSuccess
        );

        button(
            u8"返回关卡",
            {kBackX, kToolbarY},
            [this] {
                if (pending) {
                    return;
                }

                persist();

                if (!saveFailed) {
                    home = true;
                    showingRelics = false;
                    showingLog = false;
                }

                refresh();
            }
        );

        button(
            u8"遗物 (" + std::to_string(relics.size()) + ")",
            {kRelicsX, kToolbarY},
            [this] {
                showingLog = false;
                toggleRelicPanel();
            }
        );

        if (!log.empty()) {
            button(u8"战斗日志", {kLogX, kToolbarY}, [this] {
                if (pending) {
                    return;
                }
                showingLog = !showingLog;
                showingRelics = false;
                logPage = pageCount(static_cast<int>(log.size()), kLogRows) - 1;
                redrawSummary();
            });
        }
        if (showingLog) {
            renderCombatLog();
            return;
        }

        if (showingRelics) {
            renderRelics();
            return;
        }

        if (runFinished(*this)) {
            renderSummary(*this, false);
            return;
        }

        if (view == Map) {
            renderMap();
            return;
        }

        if (view == Camp) {
            renderCamp();
            return;
        }

        if (view == Reward) {
            // 标题和提示在卡面之上。卡内三个纵向锚点从上沿或下沿量取。
            constexpr float kTitleY = stage::kHeight - 115, kHintY = kTitleY - 50;
            constexpr float kBottom = 245;
            const Color3B rewardHint(184, 195, 211);
            const Color4B attack(112, 51, 56, 255), defense(40, 79, 107, 255), poison(48, 79, 48, 255);
            text(
                u8"战斗胜利 · 选择一张卡牌加入牌组",
                stage::font::pageTitle,
                {stage::kCenterX, kTitleY},
                stage::ink::title
            );

            text(
                u8"选中的牌会进入之后的战斗；也可以跳过，只保留现有牌组。",
                stage::font::body,
                {stage::kCenterX, kHintY},
                rewardHint
            );

            const int count = static_cast<int>(reward.size());
            // 奖励卡有多行说明，比战斗手牌宽，两张之间留 70。
            constexpr float kRewardWidth = 210, kRewardHeight = 250;
            constexpr float kRewardPitch = kRewardWidth + 70;

            constexpr float kNameY = kBottom + kRewardHeight - 45;
            constexpr float kTextY = kBottom + 115, kChooseY = kBottom + 40, kSkipY = kBottom - 70;
            for (int i = 0; i < count; ++i) {
                const float x = stage::rowX(i, count, kRewardPitch);
                const auto& card = loadout().cards[reward[i]];

                const auto color =
                    card.damage
                        ? attack
                        : card.block
                            ? defense
                            : poison;

                panel(
                    {x - kRewardWidth / 2, kBottom},
                    {kRewardWidth, kRewardHeight},
                    color
                );

                text(card.name, stage::font::cardTitle, {x, kNameY});

                std::string detail =
                    u8"消耗 " +
                    std::to_string(card.energyCost) +
                    u8" 能量";

                if (card.damage) {
                    detail +=
                        u8"\n造成 " +
                        std::to_string(card.damage) +
                        u8" 点伤害";
                }

                if (card.block) {
                    detail +=
                        u8"\n获得 " +
                        std::to_string(card.block) +
                        u8" 点格挡";
                }

                if (card.poison) {
                    detail +=
                        u8"\n施加 " +
                        std::to_string(card.poison) +
                        u8" 层中毒";
                }

                text(
                    detail,
                    stage::font::body,
                    {x, kTextY},
                    stage::ink::body
                );

                button(
                    u8"加入牌组",
                    {x, kChooseY},
                    [this, i] {
                        pickReward(i);
                    }
                );
            }

            button(
                u8"跳过，不拿牌",
                {stage::kCenterX, kSkipY},
                [this] {
                    if (pending) {
                        return;
                    }

                    if (RunState::skipReward()) {
                        refresh();
                    }
                }
            );

            return;
        }

        // 单人战场分为顶部楼层、角色状态、手牌信息和底部操作四个区域。
        // 回合和日志在中间一列，敌我状态在脚下，左右使用同一条基线。
        constexpr float kFloorY = stage::kHeight - 60, kTurnY = kFloorY - 50;
        constexpr float kLogTitleY = kTurnY - 50, kFirstLogY = kLogTitleY - 25;
        constexpr float kStateY = battle::kFootY - 28, kIntentY = kStateY + 22;
        constexpr float kHintY = 324, kPilesY = 270, kControlsY = 40;
        constexpr float kEnergyX = 100, kPilesX = stage::kWidth - 230;
        constexpr float kFinishX = stage::kWidth - 160, kGuideX = stage::kCenterX - 70;
        constexpr float kResultY = 170;  // 战斗结束后在原手牌区显示继续或重试
        const Color3B guide(164, 175, 195);
        battle::backdrop(this);
        text(u8"第 " + std::to_string(campaign.floor + 1) + u8" 层  /  " +
                 nodeName(campaign.current),
             stage::font::body, {stage::kCenterX, kFloorY}, stage::ink::title);
        using battle::Look;
        using battle::Motion;
        const auto opponent = campaign.current == Campaign::Boss    ? Look::Monarch :
            campaign.current == Campaign::Elite ? Look::Elite : enemyVariant ? Look::Sentry : Look::Warden;
        battle::actor(this, battle::heroLook(role), hp > 0 ? heroMotion : Motion::Fall, false);
        battle::actor(this, opponent, enemy > 0 ? enemyMotion : Motion::Fall, true);
        heroMotion = enemyMotion = Motion::Idle;
        const auto meter = [this](float center, const std::string& name, int health, int maximum,
                                  Color4B color) {
            constexpr float kWidth = 248, kBarY = 580, kNameY = kBarY + 25;  // 与单人角色名居中对齐
            const Vec2 left(center - kWidth / 2, kBarY);
            text(name + "   " + std::to_string(health) + " / " + std::to_string(maximum), stage::font::control,
                 {center, kNameY});
            panel(left, {kWidth, stage::kBarHeight}, stage::ink::barTrack);
            if (health > 0) {
                panel(left, {kWidth * health / maximum, stage::kBarHeight}, color);
            }
        };
        meter(battle::kHeroX, towerRoleName(role), hp, loadout().maxHp, stage::ink::playerHealth);
        meter(battle::kEnemyX, enemyName(), enemy, campaign.enemyHp(), stage::ink::enemyHealth);
        std::string status = u8"格挡 " + std::to_string(block);
        const bool showOverload = role == TowerRole::FaultBot && hp > 0 && enemy > 0;
        if (showOverload) {
            status += u8"  ·  " + battle::overloadHint(block);
        }
        text(status,showOverload ? stage::font::hint : stage::font::body,{battle::kHeroX, kStateY},stage::ink::playerStats);
        text(u8"格挡 " + std::to_string(enemyBlock) + u8"    力量 " +std::to_string(enemyStrength) +
             u8"    毒 " + std::to_string(enemyPoison),stage::font::detail, {battle::kEnemyX, kStateY}, stage::ink::enemyStats);
        text(enemy > 0 ? u8"敌方意图  " + intentText() : u8"已击败", stage::font::body, {stage::kCenterX, kIntentY},stage::ink::intent);
        text(message, stage::font::body, {stage::kCenterX, kHintY}, stage::ink::title)->setName("battleHint");

        if (!log.empty()) {
            text(
                u8"战斗日志",
                stage::font::logTitle,
                {stage::kCenterX, kLogTitleY},
                stage::ink::logHeading
            );

            const int shown = stage::kRecentEvents;
            const int first = std::max(
                0,
                static_cast<int>(log.size()) - shown
            );

            constexpr float kTextWidth = 314, kLinePitch = 26;  // 两个角色之间的日志栏
            float y = kFirstLogY;

            for (int i = first;
                 i < static_cast<int>(log.size());
                 ++i) {

                const auto prefix = log[i].find(']');
                auto line = text(prefix == std::string::npos ? log[i] : log[i].substr(prefix + 1),
                                 stage::font::compact, {stage::kCenterX, y}, stage::ink::logLine);
                if (line->getContentSize().width > kTextWidth) {
                    line->setScale(kTextWidth / line->getContentSize().width);
                }
                y -= kLinePitch;
            }
        }

        text(
            u8"能量 " +
            std::to_string(energy) +
            " / " +
            std::to_string(loadout().maxEnergy),
            stage::font::heading,
            {kEnergyX, kPilesY},
            stage::ink::energy
        );

        text(
            u8"回合 " + std::to_string(turn),
            stage::font::emphasis,
            {stage::kCenterX, kTurnY},
            guide
        );

        text(
            u8"抽牌堆 " +
            std::to_string(drawPile.size()) +
            u8"   弃牌堆 " +
            std::to_string(discard.size()),
            stage::font::detail,
            {kPilesX, kPilesY}
        );

        if (hp > 0 && enemy > 0) {
            // 单人牌间留 24 个设计单位，联机另有更紧凑的间隔。
            constexpr float kHandPitch = battle::kCardWidth + 24;
            constexpr float kHandY = 159;

            for (int i = 0;
                 i < static_cast<int>(hand.size());
                 ++i) {

                const float x = stage::rowX(i, static_cast<int>(hand.size()), kHandPitch);
                const auto& card = loadout().cards[hand[i]];

                attachCard(i, card, {x, kHandY});
            }

            button(
                u8"结束回合  →",
                {kFinishX, kControlsY},
                [this] {
                    endTurn();
                }
            );
        } else if (enemy == 0) {
            button(
                u8"继续爬塔  →",
                {stage::kCenterX, kResultY},
                [this] {
                    if (pending) {
                        return;
                    }

                    campaign.hp = hp;

                    if (!campaign.completeBattle(true)) {
                        return;
                    }

                    if (awardEliteRelic()) {
                        feedback.push_back({
                            u8"获得遗物：坚守护符",
                            {stage::kCenterX, kFloorY},
                            stage::ink::title
                        });
                    }

                    if (campaign.complete) {
                        view = Result;
                    } else if (
                        campaign.current == Campaign::Combat ||
                        campaign.current == Campaign::Elite) {

                        beginReward();
                    } else {
                        view = Map;
                    }

                    refresh();
                }
            );
        } else {
            button(
                u8"重新挑战",
                {stage::kCenterX, kResultY},
                [this] {
                    showRoleSelection();
                }
            );
        }

        text(
            u8"攻击和毒牌拖到敌人，防御拖到自己。也可点牌。",
            stage::font::hint,
            {kGuideX, kControlsY},
            guide
        );
    }

public:
    CREATE_FUNC(TowerScene);

    bool init() override {
        if (!Layer::init()) {
            return false;
        }

        loadArchive();
        load();
        render();

        return true;
    }
};

cocos2d::Scene* MapMenuScene::createScene() {
    auto scene = cocos2d::Scene::create();
    auto content = TowerScene::create();

    if (!scene || !content) {
        return nullptr;
    }

    stage::fit(content);
    scene->addChild(content);
    return scene;
}
