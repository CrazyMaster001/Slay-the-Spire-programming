#include "MapMenuScene.h"
#include "Campaign.h"
#include "RunState.h"
#include "RunArchive.h"
#include <map>
#include "UIFont.h"
#include "BattleStage.h"

#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <vector>

USING_NS_CC;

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
    int summaryTab = 0;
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
        addChild(label, 2);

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
            23
        );

        auto item = MenuItemLabel::create(
            label,
            [callback](Ref*) {
                callback();
            }
        );

        auto menu = Menu::create(item, nullptr);
        menu->setPosition(position);
        addChild(menu, 3);
    }

    std::string savePath(int slot) {
        return FileUtils::getInstance()->getWritablePath() +
               "cardtower-run-" +
               std::to_string(slot) +
               ".dat";
    }

    void load() {
        auto files = FileUtils::getInstance();

        for (int i = 0; i < 2; ++i) {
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
        const auto path = savePath(int(revision % 2));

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

    std::string archivePath(int slot) {
        return FileUtils::getInstance()->getWritablePath() + "cardtower-history-" + std::to_string(slot) + ".dat";
    }

    void loadArchive() {
        auto files = FileUtils::getInstance(); bool found=false, loaded=false;
        for (int slot=0;slot<2;++slot) {
            const auto path=archivePath(slot);
            if (!files->isFileExist(path)) continue;
            found=true;RunArchive candidate;
            if (RunArchive::decode(files->getStringFromFile(path),candidate) &&
                (!loaded || candidate.revision>archive.revision)) {
                archive=candidate;loaded=true;
            }
        }
        archiveFailed=found&&!loaded;
    }

    void archiveResult() {
        if (!runFinished(*this) || archive.contains(runId)) return;
        auto candidate=archive;
        if (!candidate.add(*this,static_cast<long long>(std::time(nullptr)))) return;
        const auto path=archivePath(static_cast<int>(candidate.revision%2));
        auto files=FileUtils::getInstance();RunArchive verified;
        archiveFailed=!files->writeStringToFile(candidate.encode(),path) ||
            !RunArchive::decode(files->getStringFromFile(path),verified) ||
            verified.encode()!=candidate.encode();
        if (!archiveFailed) archive=candidate;
    }

    void redrawSummary() {
        pending=true;
        scheduleOnce([this](float){pending=false;render();},0,"refresh");
    }

    void renderHistory() {
        text(u8"冒险记录",36,{550,620},{235,204,143});
        text(u8"最近 10 局 · 点击查看结算、路线、牌组与遗物",21,{550,565});
        if (archive.records.empty()) text(u8"还没有已结束的冒险，完成一局后会自动记录。",23,{550,360});
        const int pages=std::max(1,(static_cast<int>(archive.records.size())+4)/5);
        historyPage=std::max(0,std::min(historyPage,pages-1));
        for (int i=historyPage*5;i<static_cast<int>(archive.records.size())&&i<historyPage*5+5;++i) {
            const auto& record=archive.records[i];const auto& state=record.state;
            const auto title=recordDate(record.endedAt)+"   "+towerRoleName(state.role)+
                (state.campaign.complete ? u8" · 通关" : u8" · 失败")+
                u8" · 第 "+std::to_string(std::min(5,state.campaign.floor+1))+u8" 层";
            button(title,{550,480.0f-(i%5)*65},[this,i]{
                if(pending)return;historyIndex=i;summaryTab=summaryPage=0;redrawSummary();
            });
        }
        text(std::to_string(historyPage+1)+" / "+std::to_string(pages),20,{550,155});
        if(historyPage>0)button(u8"上一页",{300,155},[this]{if(pending)return;--historyPage;redrawSummary();});
        if(historyPage+1<pages)button(u8"下一页",{800,155},[this]{if(pending)return;++historyPage;redrawSummary();});
        button(u8"返回首页",{550,85},[this]{if(pending)return;showingHistory=false;home=true;redrawSummary();});
    }

    void renderSummary(const RunState& state, bool historical) {
        const auto& c=state.campaign;
        text(c.complete ? u8"登顶成功 · 本局结算" : u8"挑战失败 · 本局结算",34,{550,615},{235,204,143});
        if(historical)text(recordDate(archive.records[historyIndex].endedAt)+u8"（北京时间）",17,{550,578},{160,180,195});
        const char* tabs[]={u8"概览",u8"最终牌组",u8"持有遗物"};
        for(int tab=0;tab<3;++tab)button((summaryTab==tab ? u8"[ ":"")+std::string(tabs[tab])+(summaryTab==tab?" ]":""),
            {300.0f+tab*250,535},[this,tab]{if(pending)return;summaryTab=tab;summaryPage=0;redrawSummary();});
        if(summaryTab==0) {
            text(std::string(towerRoleName(state.role))+u8" · 到达第 "+std::to_string(std::min(5,c.floor+1))+
                u8" 层 · 生命 "+std::to_string(state.hp)+" / "+std::to_string(state.loadout().maxHp),23,{550,470});
            int normal=0,elite=0,boss=0;bool unknown=false;
            for(int row=0;row<c.floor;++row) {
                if(c.path[row]<0){unknown=true;continue;}
                const auto type=c.node(row,c.path[row]);
                normal+=type==Campaign::Combat;elite+=type==Campaign::Elite;boss+=type==Campaign::Boss;
            }
            text(u8"战斗胜利 "+std::to_string(c.victories)+u8" 场 · "+(unknown?u8"已知普通 ":u8"普通 ")+
                std::to_string(normal)+u8" / 精英 "+std::to_string(elite)+u8" / 首领 "+std::to_string(boss),22,{550,420});
            text(u8"最终牌组 "+std::to_string(state.deck.size())+u8" 张 · 遗物 "+std::to_string(state.relics.size())+u8" 件",22,{550,375});
            text(u8"本局路线",24,{550,315},{235,204,143});
            std::string route[2];
            for(int row=0;row<=c.positionRow()&&row<5;++row) {
                auto& line=route[row/3];if(!line.empty())line+=u8" → ";
                line+=std::to_string(row+1)+u8"层·";
                line+=c.path[row]<0 ? u8"未知" : std::string(nodeName(c.node(row,c.path[row])))+"("+std::to_string(c.path[row]+1)+u8"路)";
            }
            text(route[0],20,{550,270});text(route[1],20,{550,230});
            if(unknown)text(u8"旧存档未记录的早期路线显示为未知。",17,{550,185},{160,180,195});
        } else if(summaryTab==1) {
            std::map<int,int> counts;for(int card:state.deck)++counts[card];
            std::vector<std::pair<int,int>> entries(counts.begin(),counts.end());
            const int pages=std::max(1,(static_cast<int>(entries.size())+4)/5);
            summaryPage=std::max(0,std::min(summaryPage,pages-1));
            for(int i=summaryPage*5;i<static_cast<int>(entries.size())&&i<summaryPage*5+5;++i) {
                const auto& card=state.loadout().cards[entries[i].first];
                text(card.name+u8" × "+std::to_string(entries[i].second)+u8"    费用 "+std::to_string(card.energyCost),23,{550,465.0f-(i%5)*53});
            }
            text(u8"共 "+std::to_string(state.deck.size())+u8" 张 · "+std::to_string(summaryPage+1)+" / "+std::to_string(pages),19,{550,170});
            if(summaryPage>0)button(u8"上一页",{300,170},[this]{if(pending)return;--summaryPage;redrawSummary();});
            if(summaryPage+1<pages)button(u8"下一页",{800,170},[this]{if(pending)return;++summaryPage;redrawSummary();});
        } else {
            const auto infos=state.relics.getRelicInfos();
            if(infos.empty())text(u8"本局没有获得遗物",24,{550,370});
            for(int i=0;i<static_cast<int>(infos.size());++i) {
                text(infos[i].name,24,{550,465.0f-i*100},{235,204,143});
                text(infos[i].description,20,{550,430.0f-i*100});
            }
        }
        if(historical)button(u8"返回记录列表",{550,85},[this]{if(pending)return;historyIndex=-1;redrawSummary();});
        else {
            button(u8"开始新的挑战",{350,85},[this]{showRoleSelection();});
            button(u8"查看冒险记录",{750,85},[this]{
                if(pending)return;archiveResult();showingHistory=true;historyIndex=-1;historyPage=0;redrawSummary();
            });
            if(archiveFailed)text(u8"本局记录保存失败，请稍后重试。",17,{550,40},{255,150,130});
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
        summaryTab = summaryPage = 0;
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
                        27,
                        effect.position,
                        effect.color
                    );

                    label->setLocalZOrder(8);

                    label->runAction(
                        Sequence::create(
                            Spawn::create(
                                MoveBy::create(.65f, {0, 45}),
                                FadeOut::create(.65f),
                                nullptr
                            ),
                            RemoveSelf::create(),
                            nullptr
                        )
                    );

                }

                feedback.clear();

                if (animated) {
                    scheduleOnce(
                        [this](float) {
                            pending = false;
                        },
                        .38f,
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
        text(u8"战斗日志 · 按结算顺序", 30, {550, 620}, {235,204,143});
        const int pages = std::max(1, (static_cast<int>(log.size())+7)/8);
        logPage = std::max(0, std::min(logPage, pages-1));
        for (int i=logPage*8; i<static_cast<int>(log.size()) && i<logPage*8+8; ++i) {
            auto label=text(std::to_string(i+1)+". "+log[i],18,{550,550.0f-(i%8)*49});
            label->setDimensions(960,46);
            label->setAlignment(TextHAlignment::LEFT,TextVAlignment::CENTER);
        }
        text(std::to_string(logPage+1)+" / "+std::to_string(pages)+u8" · 保留最近 60 条事件",18,{550,115});
        if(logPage>0)button(u8"上一页",{260,115},[this]{if(pending)return;--logPage;redrawSummary();});
        if(logPage+1<pages)button(u8"下一页",{840,115},[this]{if(pending)return;++logPage;redrawSummary();});
        button(u8"返回",{550,55},[this]{if(pending)return;showingLog=false;redrawSummary();});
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
        text(
            campaign.generated ? u8"灰烬之塔 · 随机路线" : u8"灰烬之塔 · 经典路线",
            34,
            {550, 650},
            {235, 204, 143}
        );

        text(
            u8"生命 " +
            std::to_string(campaign.hp) + " / " +
            std::to_string(loadout().maxHp) +
            u8"     已获胜 " +
            std::to_string(campaign.victories) +
            u8" 场     牌组 " +
            std::to_string(deck.size()) + u8" 张",
            22,
            {550, 602}
        );

        auto lines = DrawNode::create();
        addChild(lines);

        for (int row = 0; row < 4; ++row) {
            for (int from = 0; from < 3; ++from) {
                for (int to = 0; to < 3; ++to) {
                    if (campaign.connected(row, from, to)) {

                        lines->drawLine(
                            {
                                300.0f + from * 250,
                                130.0f + row * 95
                            },
                            {
                                300.0f + to * 250,
                                225.0f + row * 95
                            },
                            (campaign.visited(row, from) && campaign.visited(row+1, to))
                                ? Color4F(.28f, .8f, .57f, 1)
                                : Color4F(.23f, .28f, .35f, 1)
                        );
                    }
                }
            }
        }

        for (int row = 0; row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if (row == 4 && column != 1) {
                    continue;
                }

                const float x = 300.0f + column * 250;
                const float y = 130.0f + row * 95;

                const bool enabled =
                    campaign.available(row, column);

                const bool walked = campaign.visited(row, column);
                const bool position = walked && row == campaign.positionRow();
                panel(
                    {x - 72, y - 28},
                    {144, 56},
                    enabled
                        ? Color4B(112, 86, 43, 255)
                        : walked ? Color4B(33, 94, 75, 255)
                                  : Color4B(37, 46, 61, 255)
                );

                std::string title =
                    nodeName(campaign.node(row, column));

                if (position) title = u8"当前位置";
                else if (walked) title = u8"已走·" + title;
                else if (row < campaign.floor) title = u8"未选择";


                if (enabled) {
                    button(
                        title,
                        {x, y},
                        [this, column] {
                            enterNode(column);
                        }
                    );
                } else {
                    text(
                        title,
                        21,
                        {x, y},
                        walked ? Color3B(195, 245, 219) : Color3B(128, 140, 158)
                    );
                }
            }
        }

        text(
            u8"金色：可前进  绿色：已走路线  灰色：未选择或未解锁",
            20,
            {550, 55},
            {184, 195, 211}
        );
    }

    void startTurn() {
        beginPlayerTurn();

        updateEnemyIntent();
        drawCards(5);
    }

    std::string cardPreview(int index) const {
        RunState copy = static_cast<const RunState&>(*this);
        spire::AttackResult result{};
        std::string reason;
        if (!copy.playHandCard(index,result,reason)) return reason;
        std::string preview;
        if (copy.enemy!=enemy) preview+=u8"敌方生命 -"+std::to_string(enemy-copy.enemy);
        if (copy.enemyBlock<enemyBlock) preview+=u8"  破盾 "+std::to_string(enemyBlock-copy.enemyBlock);
        if (copy.block!=block) preview+=u8"  我方格挡 +"+std::to_string(copy.block-block);
        if (copy.enemyPoison!=enemyPoison) preview+=u8"  毒层 "+std::to_string(enemyPoison)+u8" → "+std::to_string(copy.enemyPoison);
        return preview;
    }

    void attachCard(int index, const spire::CardDefinition& card, Vec2 origin) {
        auto face=battle::cardFace(card,card.energyCost<=energy);
        face->setName("hand-"+std::to_string(index));
        face->setPosition(origin);
        addChild(face,4);
        const bool offensive=card.damage>0 || card.poison>0;
        const Rect target(offensive?715.f:80.f,348,300,270);
        auto glow=DrawNode::create();
        glow->setVisible(false);
        addChild(glow,5);
        auto hint=static_cast<Label*>(getChildByName("battleHint"));
        auto listen=EventListenerTouchOneByOne::create();
        listen->setSwallowTouches(true);
        listen->onTouchBegan=[=](Touch* touch, Event*) {
            if(pending || !face->getBoundingBox().containsPoint(convertToNodeSpace(touch->getLocation()))) return false;
            std::string reason;
            if(!canPlayCard(index,reason)) {
                hint->setString(reason);
                return false;
            }
            pending=true;
            movedCard=false;
            dragStart=convertToNodeSpace(touch->getLocation());
            face->stopAllActions();
            face->setPosition(origin);
            face->setLocalZOrder(7);
            face->setScale(1.08f);
            glow->setVisible(true);
            glow->clear();
            glow->drawRect(target.origin,target.origin+Vec2(300,270),battle::tint(0xffcc7c));
            hint->setString((offensive?u8"拖到敌人  ·  ":u8"拖到自己  ·  ")+cardPreview(index));
            return true;
        };
        listen->onTouchMoved=[=](Touch* touch,Event*) {
            const Vec2 point=convertToNodeSpace(touch->getLocation());
            if(point.distance(dragStart)>10) movedCard=true;
            if(!movedCard) return;
            face->setPosition(point+Vec2(0,-44));
            face->setScale(.76f);
            const bool matched=target.containsPoint(point);
            glow->clear();
            if(matched) glow->drawSolidRect(target.origin,target.origin+Vec2(300,270),battle::tint(0x6aface,.14f));
            glow->drawRect(target.origin,target.origin+Vec2(300,270),battle::tint(matched?0x7bffcb:0xffcc7c));
        };
        auto finish=[=](Touch* touch,bool cancel) {
            const Vec2 point=convertToNodeSpace(touch->getLocation());
            const bool tap=!movedCard && point.distance(dragStart)<=10;
            glow->setVisible(false);
            face->setLocalZOrder(4);
            pending=false;
            if(!cancel && (tap || target.containsPoint(point))) {
                play(index);
                return;
            }
            hint->setString(cancel || point.y<300?u8"已取消出牌":u8"目标不对，卡牌已收回");
            face->runAction(Spawn::create(EaseSineOut::create(MoveTo::create(.15f,origin)),
                                          ScaleTo::create(.15f,1),nullptr));
        };
        listen->onTouchEnded=[finish](Touch* touch,Event*) {finish(touch,false);};
        listen->onTouchCancelled=[finish](Touch* touch,Event*) {finish(touch,true);};
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listen,face);
    }

    void play(int index) {
        if (pending) return;
        spire::AttackResult result;
        std::string reason;
        // Copy the definition before the validated operation removes the hand entry.
        if (!canPlayCard(index, reason)) {
            message = reason;
            redrawSummary();
            return;
        }
        const auto card = loadout().cards[hand[index]];
        if (!playHandCard(index, result, reason)) return;

        heroMotion=card.poison ? battle::Motion::Venom : card.damage ? battle::Motion::Strike : battle::Motion::Guard;
        if(card.damage || card.poison) enemyMotion=battle::Motion::Hurt;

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
                {865, 550},
                {255, 150, 130}
            });
        }

        if (card.block) {
            feedback.push_back({
                u8"格挡 +" + std::to_string(card.block),
                {230, 550},
                {120, 210, 255}
            });
        }

        if (card.poison) {
            feedback.push_back({
                u8"中毒 +" + std::to_string(card.poison),
                {865, 550},
                {155, 220, 140}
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

        feedback.push_back({
            u8"获得「" + loadout().cards[card].name + u8"」",
            {550, 330},
            {235, 204, 143}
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
                {230, 550},
                {120, 210, 255}
            });
        }

        const int poisonDamage = resolveEnemyPoison();

        if (poisonDamage) {
            feedback.push_back({
                u8"毒伤 -" + std::to_string(poisonDamage),
                {865, 550},
                {155, 220, 140}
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
        enemyMotion=action.hits ? battle::Motion::Strike : battle::Motion::Guard;
        if(action.hits) heroMotion=damage ? battle::Motion::Hurt : battle::Motion::Guard;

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
                {230, 550},
                damage
                    ? Color3B(255, 140, 120)
                    : Color3B(120, 210, 255)
            });
        } else {
            feedback.push_back({
                description,
                {865, 550},
                {240, 210, 140}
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
        text(
            u8"我的遗物",
            36,
            {550, 610},
            {235, 204, 143}
        );

        const auto infos = relics.getRelicInfos();

        if (infos.empty()) {
            text(u8"当前没有遗物", 24, {550, 400});
        }

        float y = 510;

        for (const auto& info : infos) {
            panel(
                {100, y - 70},
                {900, 100},
                {37, 46, 61, 255}
            );

            text(
                info.name,
                26,
                {550, y},
                {235, 204, 143}
            );

            text(
                info.description,
                20,
                {550, y - 40},
                {230, 235, 245}
            );

            y -= 130;
        }

        button(
            u8"返回",
            {550, 100},
            [this] {
                toggleRelicPanel();
            }
        );
    }

    void render() {
        removeAllChildren();

        panel(
            {0, 0},
            {1100, 700},
            {18, 23, 36, 255}
        );

        if (showingHistory) {
            if (historyIndex >= 0 && historyIndex < static_cast<int>(archive.records.size()))
                renderSummary(archive.records[historyIndex].state, true);
            else renderHistory();
            return;
        }

        if (choosingRole) {
            text(
                u8"选择角色",
                36,
                {550, 530},
                {235, 204, 143}
            );

            for (auto option :
                 {TowerRole::Guardian, TowerRole::Alchemist}) {

                const float x =
                    option == TowerRole::Guardian
                        ? 330.0f
                        : 770.0f;

                panel(
                    {x - 185, 250},
                    {370, 180},
                    {37, 46, 61, 255}
                );

                button(
                    towerRoleName(option),
                    {x, 382},
                    [this, option] {
                        newRun(option);
                    }
                );

                text(
                    u8"生命 " +
                    std::to_string(towerLoadout(option).maxHp),
                    21,
                    {x, 330}
                );

                text(
                    option == TowerRole::Guardian
                        ? u8"回合开始时保留部分格挡"
                        : u8"叠加中毒，攻击时可消耗毒层",
                    18,
                    {x, 285},
                    {184, 195, 211}
                );

                text(
                    option == TowerRole::Guardian
                        ? u8"起始遗物：守护徽章"
                        : u8"起始遗物：淬毒瓶",
                    18,
                    {x, 225},
                    {235, 204, 143}
                );
            }

            button(
                u8"取消",
                {550, 150},
                [this] {
                    if (pending) {
                        return;
                    }

                    choosingRole = false;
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
            );

            return;
        }

        if (home) {
            text(
                u8"灰烬之塔",
                46,
                {550, 510},
                {235, 204, 143}
            );

            text(
                u8"路线与战斗进度会在每次操作后自动保存。",
                23,
                {550, 420}
            );

            if (foundSaveFile && !hasSaved) {
                text(
                    u8"旧存档无法读取，请开始新的冒险。",
                    20,
                    {550, 365},
                    {255, 160, 130}
                );
            }

            if (hasSaved) {
                button(
                    runFinished(saved) ? u8"查看本局结算" : u8"继续游戏",
                    {550, 320},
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
                        std::min(5, saved.campaign.floor + 1)
                    ) +
                    u8" 层 · 生命 " +
                    std::to_string(saved.campaign.hp) +
                    " / " +
                    std::to_string(saved.loadout().maxHp),
                    21,
                    {550, 365}
                );
            }

            button(
                hasSaved
                    ? u8"重新开始（覆盖旧进度）"
                    : u8"开始冒险",
                {550, 235},
                [this] {
                    showRoleSelection();
                }
            );

            button(u8"冒险记录 (" + std::to_string(archive.records.size()) + ")",
                {550, 150}, [this] {
                    if (pending) return;
                    showingHistory = true; historyIndex = -1; historyPage = 0;
                    redrawSummary();
                });
            if (archiveFailed) text(u8"记录文件读取或保存失败，原记录未覆盖", 17, {550, 95}, {255,150,130});
            return;
        }

        text(
            saveFailed
                ? u8"保存失败，请勿退出"
                : u8"进度已自动保存",
            16,
            {125, 685},
            saveFailed
                ? Color3B(255, 120, 110)
                : Color3B(150, 180, 160)
        );

        button(
            u8"返回首页",
            {970, 685},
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
            {430, 685},
            [this] {
                showingLog = false;
                toggleRelicPanel();
            }
        );

        if (!log.empty()) button(u8"战斗日志", {650, 685}, [this] {
            if (pending) return;
            showingLog = !showingLog; showingRelics = false;
            logPage = std::max(0, (static_cast<int>(log.size())-1)/8);
            redrawSummary();
        });
        if (showingLog) { renderCombatLog(); return; }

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
            text(
                u8"营火 · 休息",
                36,
                {550, 510},
                {235, 204, 143}
            );

            text(
                u8"当前生命 " +
                std::to_string(campaign.hp) +
                " / " +
                std::to_string(loadout().maxHp),
                27,
                {550, 400}
            );

            text(
                u8"休息恢复 20 点生命，每处营火只能使用一次。",
                23,
                {550, 340}
            );

            button(
                u8"休息并继续爬塔",
                {550, 230},
                [this] {
                    if (!pending &&
                        campaign.rest(loadout().maxHp)) {
                        view = Map;
                        refresh();
                    }
                }
            );

            return;
        }

        if (view == Reward) {
            text(
                u8"战斗胜利 · 选择一张卡牌加入牌组",
                36,
                {550, 585},
                {235, 204, 143}
            );

            text(
                u8"选中的牌会进入之后的战斗；也可以跳过，只保留现有牌组。",
                20,
                {550, 535},
                {184, 195, 211}
            );

            const int count = static_cast<int>(reward.size());
            const float gap = 280.0f;
            const float left =
                550.0f - (count - 1) * gap / 2.0f;

            for (int i = 0; i < count; ++i) {
                const float x = left + i * gap;
                const auto& card = loadout().cards[reward[i]];

                const auto color =
                    card.damage
                        ? Color4B(112, 51, 56, 255)
                        : card.block
                            ? Color4B(40, 79, 107, 255)
                            : Color4B(48, 79, 48, 255);

                panel(
                    {x - 105, 245},
                    {210, 250},
                    color
                );

                text(card.name, 28, {x, 450});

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
                    20,
                    {x, 360},
                    {230, 235, 245}
                );

                button(
                    u8"加入牌组",
                    {x, 285},
                    [this, i] {
                        pickReward(i);
                    }
                );
            }

            button(
                u8"跳过，不拿牌",
                {550, 175},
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

        battle::backdrop(this);
        text(u8"第 " + std::to_string(campaign.floor+1) + u8" 层  /  " + nodeName(campaign.current),
             20,{550,640},{235,204,143});
        using battle::Look;
        using battle::Motion;
        const auto opponent=campaign.current==Campaign::Boss ? Look::Monarch :
            campaign.current==Campaign::Elite ? Look::Elite : enemyVariant ? Look::Sentry : Look::Warden;
        battle::actor(this,role==TowerRole::Alchemist?Look::Herbalist:Look::Knight,
                      hp>0?heroMotion:Motion::Fall,false);
        battle::actor(this,opponent,enemy>0?enemyMotion:Motion::Fall,true);
        heroMotion=enemyMotion=Motion::Idle;
        const auto meter=[this](float center,const std::string& name,int health,int maximum,Color4B color) {
            text(name+"   "+std::to_string(health)+" / "+std::to_string(maximum),22,{center,605});
            panel({center-124,580},{248,8},{54,60,76,255});
            if(health>0) panel({center-124,580},{248.f*health/maximum,8},color);
        };
        meter(230,towerRoleName(role),hp,loadout().maxHp,{96,203,181,255});
        meter(865,enemyName(),enemy,campaign.enemyHp(),{239,118,106,255});
        text(u8"格挡 "+std::to_string(block),20,{230,371},{147,212,248});
        text(u8"格挡 "+std::to_string(enemyBlock)+u8"    力量 "+std::to_string(enemyStrength)+
             u8"    毒 "+std::to_string(enemyPoison),19,{865,371},{236,194,163});
        text(enemy>0?u8"敌方意图  "+intentText():u8"已击败",20,{550,393},{255,185,138});
        text(message,20,{550,324},{235,204,143})->setName("battleHint");

        if (!log.empty()) {
            text(
                u8"战斗日志",
                15,
                {550, 540},
                {110, 124, 146}
            );

            const int shown = 3;
            const int first = std::max(
                0,
                static_cast<int>(log.size()) - shown
            );

            float y = 515.0f;

            for (int i = first;
                 i < static_cast<int>(log.size());
                 ++i) {

                const auto prefix = log[i].find(']');
                auto line = text(prefix == std::string::npos ? log[i] : log[i].substr(prefix+1),
                                 17, {550, y}, {179, 194, 211});
                if (line->getContentSize().width > 314)
                    line->setScale(314 / line->getContentSize().width);
                y -= 26.0f;
            }
        }

        text(
            u8"能量 " +
            std::to_string(energy) +
            " / " +
            std::to_string(loadout().maxEnergy),
            24,
            {100, 270},
            {130, 216, 242}
        );

        text(
            u8"回合 " + std::to_string(turn),
            21,
            {550, 590},
            {164, 175, 195}
        );

        text(
            u8"抽牌堆 " +
            std::to_string(drawPile.size()) +
            u8"   弃牌堆 " +
            std::to_string(discard.size()),
            19,
            {870, 270}
        );

        if (hp > 0 && enemy > 0) {
            const float left =
                550 - (static_cast<int>(hand.size()) - 1) * 97.0f;

            for (int i = 0;
                 i < static_cast<int>(hand.size());
                 ++i) {

                const float x = left + i * 194.0f;
                const auto& card = loadout().cards[hand[i]];

                attachCard(i,card,{x,159});
            }

            button(
                u8"结束回合  →",
                {940, 40},
                [this] {
                    endTurn();
                }
            );
        } else if (enemy == 0) {
            button(
                u8"继续爬塔  →",
                {550, 170},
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
                            {550, 640},
                            {235, 204, 143}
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
                {550, 170},
                [this] {
                    showRoleSelection();
                }
            );
        }

        text(
            u8"攻击和毒牌拖到敌人，防御拖到自己。也可点牌。",
            18,
            {480, 40},
            {164, 175, 195}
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

    auto director = cocos2d::Director::getInstance();

    const auto size = director->getVisibleSize();
    const auto origin = director->getVisibleOrigin();

    const float scale = std::min(
        size.width / 1100.0f,
        size.height / 700.0f
    );

    content->setAnchorPoint(cocos2d::Vec2::ZERO);
    content->setIgnoreAnchorPointForPosition(true);
    content->setScale(scale);

    content->setPosition(
        origin + cocos2d::Vec2(
            (size.width - 1100 * scale) / 2,
            (size.height - 700 * scale) / 2
        )
    );

    scene->addChild(content);
    return scene;
}
