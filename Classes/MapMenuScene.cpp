#include "MapMenuScene.h"
#include <algorithm>
#include <random>
#include <vector>
#include "Campaign.h"
#include "RunState.h"
#include "UIFont.h"
USING_NS_CC;

class TowerScene : public Layer, private RunState {
    bool home=true,hasSaved=false,saveFailed=false,foundSaveFile=false;
    RunState saved;
    bool pending=false;
    bool choosingRole=false;
    struct Feedback {std::string label;Vec2 position;Color3B color;};
    std::vector<Feedback> feedback;
    std::string message=u8"\u70b9\u51fb\u624b\u724c\u51fa\u724c\uff0c\u7136\u540e\u7ed3\u675f\u56de\u5408\u3002";
    Label* text(const std::string& s,float size,Vec2 p,Color3B c=Color3B::WHITE){
        auto l=Label::createWithSystemFont(s,uiFontName(),size);
        l->setPosition(p); l->setColor(c); addChild(l,2); return l;
    }
    LayerColor* panel(Vec2 p,Size s,Color4B c){auto n=LayerColor::create(c,s.width,s.height);n->setPosition(p);addChild(n);return n;}
    void button(const std::string& s,Vec2 p,const std::function<void()>& fn){
        auto l=Label::createWithSystemFont(s,uiFontName(),23);
        auto item=MenuItemLabel::create(l,[fn](Ref*){fn();});
        auto menu=Menu::create(item,nullptr);menu->setPosition(p);addChild(menu,3);
    }
    std::string savePath(int slot){return FileUtils::getInstance()->getWritablePath()+"cardtower-run-"+std::to_string(slot)+".dat";}
    void load(){
        for(int i=0;i<2;++i){
            auto f=FileUtils::getInstance();if(!f->isFileExist(savePath(i)))continue;
            foundSaveFile=true;
            RunState candidate;
            if(RunState::decode(f->getStringFromFile(savePath(i)),candidate)&&(!hasSaved||candidate.revision>saved.revision)){
                saved=candidate;hasSaved=true;
            }
        }
    }
    void persist(){
        if(home)return;
        ++revision;auto data=encode();auto path=savePath(int(revision%2));RunState verified;
        auto f=FileUtils::getInstance();
        saveFailed=!valid()||!f->writeStringToFile(data,path)||
            !RunState::decode(f->getStringFromFile(path),verified)||verified.encode()!=data;
        if(saveFailed){--revision;return;}
        saved=static_cast<RunState&>(*this);hasSaved=true;
    }
    void showRoleSelection() {
        if (pending) return;
        choosingRole = true;
        pending = true;
        scheduleOnce([this](float) { pending = false; render(); }, 0, "refresh");
    }
    void newRun(TowerRole selected){
        if(pending || !choosingRole)return;
        auto nextRevision=hasSaved?saved.revision:revision;
        static_cast<RunState&>(*this)=RunState();
        revision=nextRevision;
        chooseRole(selected);
        choosingRole=false;
        home=false;
        refresh();
    }
    void refresh(){persist();pending=true;scheduleOnce([this](float){
        render();bool animated=!feedback.empty();
        for(const auto& effect:feedback){
            auto label=text(effect.label,27,effect.position,effect.color);label->setLocalZOrder(8);
            label->runAction(Sequence::create(Spawn::create(MoveBy::create(.65f,{0,45}),FadeOut::create(.65f),nullptr),RemoveSelf::create(),nullptr));
            auto target=getChildByTag(effect.position.x<550?10:11);
            if(target)target->runAction(Sequence::create(ScaleTo::create(.08f,1.04f),ScaleTo::create(.12f,1),nullptr));
        }
        feedback.clear();
        if(animated)scheduleOnce([this](float){pending=false;},.22f,"unlock");else pending=false;
    },0,"refresh");}
    std::string intentText()const{
        if(intent.hits)return u8"\u653b\u51fb "+std::to_string(intent.damage)+(intent.hits>1?u8" \u00d7 "+std::to_string(intent.hits):"");
        std::string s=intent.guard?u8"\u683c\u6321 +"+std::to_string(intent.guard):"";
        if(intent.strengthGain)s+=(s.empty()?"":" / ")+std::string(u8"\u529b\u91cf +")+std::to_string(intent.strengthGain);
        return s;
    }
    void enterNode(int col){
        if(pending||!campaign.enter(col))return;
        if(campaign.current==Campaign::Rest){view=Camp;refresh();return;}
        beginFight();
        startTurn();
        message=u8"\u70b9\u51fb\u624b\u724c\u51fa\u724c\uff0c\u7136\u540e\u7ed3\u675f\u56de\u5408\u3002";view=Fight;refresh();
    }
    const char* nodeName(Campaign::Node n){
        return n==Campaign::Boss?u8"\u9996\u9886":n==Campaign::Elite?u8"\u7cbe\u82f1":n==Campaign::Rest?u8"\u8425\u706b":u8"\u6218\u6597";
    }
    void renderMap(){
        text(u8"\u7070\u70ec\u4e4b\u5854 \u00b7 \u722c\u5854\u8def\u7ebf",34,{550,650},{235,204,143});
        text(u8"\u751f\u547d "+std::to_string(campaign.hp)+" / "+std::to_string(loadout().maxHp)+u8"     \u5df2\u83b7\u80dc "+std::to_string(campaign.victories)+u8" \u573a     \u724c\u7ec4 "+std::to_string(deck.size())+u8" \u5f20",22,{550,602});
        auto lines=DrawNode::create();addChild(lines);
        for(int r=0;r<4;++r)for(int a=0;a<3;++a)for(int b=0;b<3;++b){
            if(std::abs(a-b)<=1&&(r!=3||b==1))
                lines->drawLine({300.0f+a*250,130.0f+r*95},{300.0f+b*250,225.0f+r*95},Color4F(.23f,.28f,.35f,1));
        }
        for(int r=0;r<5;++r)for(int col=0;col<3;++col){
            if(r==4&&col!=1)continue;
            float x=300.0f+col*250,y=130.0f+r*95;bool enabled=campaign.available(r,col);
            panel({x-72,y-28},{144,56},enabled?Color4B(112,86,43,255):Color4B(37,46,61,255));
            std::string title=nodeName(campaign.node(r,col));
            if(r<campaign.floor)title=u8"\u5df2\u901a\u8fc7\u5c42";
            if(enabled)button(title,{x,y},[this,col]{enterNode(col);});
            else text(title,21,{x,y},{128,140,158});
        }
        text(u8"\u9009\u62e9\u91d1\u8272\u8282\u70b9\u524d\u8fdb \u00b7 \u76f8\u90bb\u8def\u7ebf\u53ef\u5207\u6362 \u00b7 \u751f\u547d\u5728\u6218\u6597\u95f4\u4fdd\u7559",20,{550,55},{184,195,211});
    }
    void startTurn(){
        beginPlayerTurn();
        intent=planEnemy(campaign.current,turn,enemy<=campaign.enemyHp()/2,enemyStrength);
        for(int i=0;i<5;++i){
            if(drawPile.empty()){drawPile.swap(discard);std::shuffle(drawPile.begin(),drawPile.end(),rng);}
            if(drawPile.empty())break;hand.push_back(drawPile.back());drawPile.pop_back();
        }
    }
    void play(int i){
        if(pending||view!=Fight||hp<=0||enemy<=0||i<0||i>=(int)hand.size())return;
        const int cardIndex = hand[i];
        const auto& card = loadout().cards[cardIndex];
        if (energy < card.energyCost) {
            message = u8"能量不足";
            refresh();
            return;
        }
        const auto result = applyPlayerCard(card);
        message = u8"使用" + card.name;
        if (card.damage) {
            message += u8" · 伤害 " + std::to_string(result.hpLost);
            if (result.blockLost) message += u8" · 抵挡 " + std::to_string(result.blockLost);
            if (result.poisonConsumed) message += u8" · 毒伤加成 +" + std::to_string(result.bonusDamage);
            feedback.push_back({result.hpLost ? "-" + std::to_string(result.hpLost) : u8"格挡",
                                {865,550},{255,150,130}});
        }
        if (card.block) feedback.push_back({u8"格挡 +" + std::to_string(card.block),{230,550},{120,210,255}});
        if (card.poison) feedback.push_back({u8"中毒 +" + std::to_string(card.poison),{865,550},{155,220,140}});
        discard.push_back(cardIndex);
        hand.erase(hand.begin()+i);
        if(enemy==0)message=u8"\u6218\u6597\u80dc\u5229\uff01\u4f60\u51fb\u8d25\u4e86\u5b88\u5854\u8005\u3002";
        refresh();
    }
    void pickReward(int i){
        if(pending)return;
        if(i<0||i>=(int)reward.size())return;
        // 先记下卡牌下标：takeReward 成功后会清空 reward，
        // 之后就取不到这张卡的名字了。
        const int card=reward[i];
        if(!takeReward(i))return;
        feedback.push_back({u8"获得「"+loadout().cards[card].name+u8"」",{550,330},{235,204,143}});
        refresh();
    }
    void endTurn(){
        if(pending||view!=Fight||hp<=0||enemy<=0)return;
        const int poisonDamage = resolveEnemyPoison();
        if (poisonDamage) feedback.push_back({u8"毒伤 -" + std::to_string(poisonDamage),{865,550},{155,220,140}});
        if (!enemy) {
            message = u8"中毒伤害击败了敌人";
            refresh();
            return;
        }
        auto action=intent;auto description=intentText();int damage=resolveEnemy();
        discard.insert(discard.end(),hand.begin(),hand.end());hand.clear();
        message=u8"\u654c\u4eba"+description+u8"\uff1b\u4f60\u53d7\u5230 "+std::to_string(damage)+u8" \u70b9\u4f24\u5bb3\u3002";
        if(action.hits)feedback.push_back({damage?"-"+std::to_string(damage):u8"\u5168\u90e8\u683c\u6321",{230,550},damage?Color3B(255,140,120):Color3B(120,210,255)});
        else feedback.push_back({description,{865,550},{240,210,140}});
        if(hp==0)message=u8"\u6311\u6218\u5931\u8d25\u3002\u518d\u8bd5\u4e00\u6b21\uff0c\u5408\u7406\u4f7f\u7528\u9632\u5fa1\u724c\u3002";
        else startTurn();refresh();
    }
    void render(){
        removeAllChildren();
        panel({0,0},{1100,700},{18,23,36,255});
        if (choosingRole) {
            text(u8"选择角色", 36, {550,530}, {235,204,143});
            for (auto option : {TowerRole::Guardian, TowerRole::Alchemist}) {
                const float x = option==TowerRole::Guardian ? 330.0f : 770.0f;
                panel({x-185,250}, {370,180}, {37,46,61,255});
                button(towerRoleName(option), {x,382}, [this,option] { newRun(option); });
                text(u8"生命 " + std::to_string(towerLoadout(option).maxHp), 21, {x,330});
                text(option==TowerRole::Guardian ? u8"回合开始时保留部分格挡" : u8"叠加中毒，攻击时可消耗毒层",
                     18, {x,285}, {184,195,211});
            }
            button(u8"取消", {550,150}, [this] {
                if (pending) return;
                choosingRole = false;
                pending = true;
                scheduleOnce([this](float) { pending = false; render(); }, 0, "refresh");
            });
            return;
        }
        if(home){
            text(u8"\u7070\u70ec\u4e4b\u5854",46,{550,510},{235,204,143});
            text(u8"\u8def\u7ebf\u4e0e\u6218\u6597\u8fdb\u5ea6\u4f1a\u5728\u6bcf\u6b21\u64cd\u4f5c\u540e\u81ea\u52a8\u4fdd\u5b58\u3002",23,{550,420});
            if(foundSaveFile&&!hasSaved)text(u8"\u65e7\u5b58\u6863\u65e0\u6cd5\u8bfb\u53d6\uff0c\u8bf7\u5f00\u59cb\u65b0\u7684\u5192\u9669\u3002",20,{550,365},{255,160,130});
            if(hasSaved){
                button(u8"\u7ee7\u7eed\u6e38\u620f",{550,320},[this]{
                    if(pending)return;static_cast<RunState&>(*this)=saved;home=false;
                    message=u8"\u5df2\u6062\u590d\u4e0a\u6b21\u7684\u6218\u6597\u4e0e\u8def\u7ebf\u72b6\u6001\u3002";refresh();
                });
                text(std::string(towerRoleName(saved.role))+u8" · 第 "+std::to_string(std::min(5,saved.campaign.floor+1))+u8" 层 · 生命 "+
                     std::to_string(saved.campaign.hp)+" / "+std::to_string(saved.loadout().maxHp),21,{550,365});
            }
            button(hasSaved?u8"\u91cd\u65b0\u5f00\u59cb\uff08\u8986\u76d6\u65e7\u8fdb\u5ea6\uff09":u8"\u5f00\u59cb\u5192\u9669",{550,235},[this]{showRoleSelection();});return;
        }
        text(saveFailed?u8"\u4fdd\u5b58\u5931\u8d25\uff0c\u8bf7\u52ff\u9000\u51fa":u8"\u8fdb\u5ea6\u5df2\u81ea\u52a8\u4fdd\u5b58",16,{125,685},saveFailed?Color3B(255,120,110):Color3B(150,180,160));
        button(u8"\u8fd4\u56de\u9996\u9875",{970,685},[this]{if(!pending){persist();if(!saveFailed)home=true;refresh();}});
        if(view==Map){renderMap();return;}
        if(view==Camp){
            text(u8"\u8425\u706b \u00b7 \u4f11\u606f",36,{550,510},{235,204,143});
            text(u8"\u5f53\u524d\u751f\u547d "+std::to_string(campaign.hp)+" / "+std::to_string(loadout().maxHp),27,{550,400});
            text(u8"\u4f11\u606f\u6062\u590d 20 \u70b9\u751f\u547d\uff0c\u6bcf\u5904\u8425\u706b\u53ea\u80fd\u4f7f\u7528\u4e00\u6b21\u3002",23,{550,340});
            button(u8"\u4f11\u606f\u5e76\u7ee7\u7eed\u722c\u5854",{550,230},[this]{if(!pending&&campaign.rest(loadout().maxHp)){view=Map;refresh();}});return;
        }
        if(view==Reward){
            // \u6218\u540e\u9009\u724c\uff1a\u6700\u591a\u4e09\u5f20\u5019\u9009\u5361\u6a2a\u5411\u6392\u5217\uff0c\u70b9\u51fb\u201c\u52a0\u5165\u724c\u7ec4\u201d\u5373\u9009\u4e2d\u3002
            // \u4e5f\u53ef\u4ee5\u8df3\u8fc7\uff0c\u8df3\u8fc7\u4e0d\u4f1a\u6539\u53d8\u73b0\u6709\u724c\u7ec4\u3002
            text(u8"\u6218\u6597\u80dc\u5229 \u00b7 \u9009\u62e9\u4e00\u5f20\u5361\u724c\u52a0\u5165\u724c\u7ec4",36,{550,585},{235,204,143});
            text(u8"\u9009\u4e2d\u7684\u724c\u4f1a\u8fdb\u5165\u4e4b\u540e\u7684\u6218\u6597\uff1b\u4e5f\u53ef\u4ee5\u8df3\u8fc7\uff0c\u53ea\u4fdd\u7559\u73b0\u6709\u724c\u7ec4\u3002",20,{550,535},{184,195,211});
            const int count=static_cast<int>(reward.size());
            const float gap=280.0f;
            const float left=550.0f-(count-1)*gap/2.0f;
            for(int i=0;i<count;++i){
                const float x=left+i*gap;
                const auto& card=loadout().cards[reward[i]];
                // \u5361\u724c\u5e95\u8272\u6cbf\u7528\u6218\u6597\u754c\u9762\u7684\u914d\u8272\uff1a\u653b\u51fb\u7ea2\u3001\u9632\u5fa1\u84dd\u3001\u5176\u4ed6\uff08\u4e2d\u6bd2\uff09\u7eff\u3002
                const auto color=card.damage?Color4B(112,51,56,255):card.block?Color4B(40,79,107,255):Color4B(48,79,48,255);
                panel({x-105,245},{210,250},color);
                text(card.name,28,{x,450});
                std::string detail=u8"\u6d88\u8017 "+std::to_string(card.energyCost)+u8" \u80fd\u91cf";
                if(card.damage)detail+=u8"\n\u9020\u6210 "+std::to_string(card.damage)+u8" \u70b9\u4f24\u5bb3";
                if(card.block)detail+=u8"\n\u83b7\u5f97 "+std::to_string(card.block)+u8" \u70b9\u683c\u6321";
                if(card.poison)detail+=u8"\n\u65bd\u52a0 "+std::to_string(card.poison)+u8" \u5c42\u4e2d\u6bd2";
                text(detail,20,{x,360},{230,235,245});
                button(u8"\u52a0\u5165\u724c\u7ec4",{x,285},[this,i]{pickReward(i);});
            }
            button(u8"\u8df3\u8fc7\uff0c\u4e0d\u62ff\u724c",{550,175},[this]{
                if(pending)return;
                if(RunState::skipReward())refresh();
            });
            return;
        }
        if(view==Result){
            text(u8"\u767b\u9876\u6210\u529f\uff01",44,{550,440},{235,204,143});
            text(u8"\u4f60\u51fb\u8d25\u4e86\u7070\u70ec\u5b88\u536b\uff0c\u5b8c\u6210\u672c\u6b21\u722c\u5854\u3002",26,{550,350});
            button(u8"\u5f00\u59cb\u65b0\u7684\u6311\u6218",{550,230},[this]{showRoleSelection();});return;
        }
        panel({0,300},{1100,2},{89,101,125,255});
        text(u8"\u7070\u70ec\u4e4b\u5854",36,{155,650},{235,204,143});
        text(u8"\u7b2c "+std::to_string(campaign.floor+1)+u8" \u5c42 \u00b7 "+nodeName(campaign.current),20,{850,650},{164,175,195});
        panel({140,360},{180,200},{40,78,100,255})->setTag(10);
        panel({775,360},{180,200},{105,46,58,255})->setTag(11);
        panel({140,565},{180,8},{60,60,70,255});panel({140,565},{180.0f*hp/loadout().maxHp,8},{90,185,140,255});
        panel({775,565},{180,8},{60,60,70,255});panel({775,565},{180.0f*enemy/campaign.enemyHp(),8},{210,95,95,255});
        text(towerRoleName(role),32,{230,490});text(campaign.current==Campaign::Boss?u8"\u7070\u70ec\u5b88\u536b":campaign.current==Campaign::Elite?u8"\u7cbe\u82f1\u5b88\u536b":u8"\u5b88\u5854\u8005",32,{865,490});
        text(u8"\u751f\u547d "+std::to_string(hp)+" / "+std::to_string(loadout().maxHp),24,{230,430});
        text(u8"\u683c\u6321 "+std::to_string(block),22,{230,390},{122,204,240});
        text(u8"\u751f\u547d "+std::to_string(enemy)+" / "+std::to_string(campaign.enemyHp()),24,{865,450});
        text(u8"格挡 "+std::to_string(enemyBlock)+u8" · 力量 "+std::to_string(enemyStrength)+u8" · 毒 "+std::to_string(enemyPoison),18,{865,415},{155,200,240});
        text(enemy>0?u8"\u610f\u56fe\uff1a"+intentText():u8"\u5df2\u51fb\u8d25",20,{865,375},{255,190,150});
        text(message,22,{550,330},{235,204,143});
        // 战斗日志：显示最近 4 条，越靠下越新，便于看清效果结算的先后顺序。
        if(!log.empty()){
            text(u8"战斗日志",15,{550,540},{110,124,146});
            const int shown=4;
            const int first=std::max(0,(int)log.size()-shown);
            float y=515.0f;
            for(int i=first;i<(int)log.size();++i){
                text(log[i],15,{550,y},{150,166,188});
                y-=20.0f;
            }
        }
        text(u8"\u80fd\u91cf "+std::to_string(energy)+" / "+std::to_string(loadout().maxEnergy),24,{100,270},{130,216,242});
        text(u8"\u56de\u5408 "+std::to_string(turn),21,{550,590},{164,175,195});
        text(u8"\u62bd\u724c\u5806 "+std::to_string(drawPile.size())+u8"   \u5f03\u724c\u5806 "+std::to_string(discard.size()),19,{870,270});
        if(hp>0&&enemy>0){
            float left=550-((int)hand.size()-1)*97.0f;
            for(int i=0;i<(int)hand.size();++i){
                const float x = left+i*194.0f;
                const auto& card = loadout().cards[hand[i]];
                const auto color = card.damage ? Color4B(112,51,56,255) : card.block ? Color4B(40,79,107,255) : Color4B(48,79,48,255);
                panel({x-85,80},{170,160},color);
                auto title = card.name + u8" · " + std::to_string(card.energyCost);
                if (card.damage) title += u8"\n伤害 " + std::to_string(card.damage);
                if (card.block) title += u8"\n格挡 " + std::to_string(card.block);
                if (card.poison) title += u8"\n中毒 " + std::to_string(card.poison);
                button(title,{x,166},[this,i]{play(i);});
            }
            button(u8"\u7ed3\u675f\u56de\u5408  \u2192",{940,40},[this]{endTurn();});
        }else if(enemy==0)button(u8"\u7ee7\u7eed\u722c\u5854  \u2192",{550,170},[this]{
            if(pending)return;campaign.hp=hp;
            if(campaign.completeBattle(true)){
                // \u666e\u901a\u6218\u6597\u548c\u7cbe\u82f1\u6218\u80dc\u5229\u540e\u5148\u8fdb\u5165\u9009\u724c\u754c\u9762\uff1b
                // \u9996\u9886\u6218\u7ed3\u675f\u6574\u7ae0\uff0c\u76f4\u63a5\u8fdb\u5165\u767b\u9876\u7ed3\u7b97\uff0c\u4e0d\u518d\u53d1\u724c\u3002
                if(campaign.complete)view=Result;
                else if(campaign.current==Campaign::Combat||campaign.current==Campaign::Elite)beginReward();
                else view=Map;
                refresh();
            }
        });
        else button(u8"\u91cd\u65b0\u6311\u6218",{550,170},[this]{showRoleSelection();});
        text(u8"每回合抽 5 张牌，恢复能量。",18,{480,40},{164,175,195});
    }
public:
    CREATE_FUNC(TowerScene);
    bool init()override{
        if(!Layer::init())return false;
        load();render();return true;
    }
};

cocos2d::Scene* MapMenuScene::createScene() {
    auto scene=cocos2d::Scene::create();
    auto content=TowerScene::create();
    if(!scene||!content)return nullptr;
    auto director=cocos2d::Director::getInstance();
    auto size=director->getVisibleSize();auto origin=director->getVisibleOrigin();
    float scale=std::min(size.width/1100.0f,size.height/700.0f);
    content->setAnchorPoint(cocos2d::Vec2::ZERO);
    content->setIgnoreAnchorPointForPosition(true);
    content->setScale(scale);
    content->setPosition(origin+cocos2d::Vec2((size.width-1100*scale)/2,(size.height-700*scale)/2));
    scene->addChild(content);return scene;
}
