#pragma once
#include "Campaign.h"
#include "EnemyAI.h"
#include "TowerRoles.h"
#include <random>
#include <sstream>
#include <vector>

struct RunState {
    enum View { Map, Fight, Camp, Result } view=Map;
    Campaign campaign;
    int hp=60, enemy=42, block=0, energy=3, turn=0;
    int enemyBlock=0,enemyStrength=0;
    TowerRole role=TowerRole::Legacy;
    int enemyPoison=0;
    EnemyIntent intent;
    unsigned long long revision=0;
    std::vector<int> drawPile, discard, hand;
    std::mt19937 rng{std::random_device{}()};

    // 战斗日志：按发生顺序记录关键事件，随存档一起保存。
    // 只保留最近 maxLogLines 条，避免存档无限增长。
    static const std::size_t maxLogLines = 60;
    std::vector<std::string> log;

    // 记录一条日志，自动带上当前回合数。
    void logEvent(const std::string& text) {
        log.push_back("[第 " + std::to_string(turn) + " 回合] " + text);
        if (log.size() > maxLogLines) {
            log.erase(log.begin());
        }
    }

    const TowerLoadout& loadout() const { return towerLoadout(role); }
    void chooseRole(TowerRole selected) {
        role = selected;
        hp = campaign.hp = loadout().maxHp;
        energy = loadout().maxEnergy;
    }
    void beginFight() {
        hp = campaign.hp;
        enemy = campaign.enemyHp();
        enemyBlock = enemyStrength = enemyPoison = block = turn = 0;
        drawPile = loadout().initialPile;
        discard.clear();
        hand.clear();
        log.clear();
        std::shuffle(drawPile.begin(), drawPile.end(), rng);
        logEvent("战斗开始，敌人生命 " + std::to_string(enemy));
    }
    void beginPlayerTurn() {
        ++turn;
        auto character = makeTowerCharacter(role);
        if (character) {
            character->gainBlock(block);
            character->beginTurn();
            block = character->block();
            energy = character->energy();
        } else {
            block = 0;
            energy = loadout().maxEnergy;
        }
        logEvent("回合开始，能量 " + std::to_string(energy) + "，格挡 " + std::to_string(block));
    }
    bool valid()const{
        const auto& c=campaign;
        if(role<TowerRole::Legacy||role>TowerRole::Alchemist)return false;
        if(c.hp<0||c.hp>loadout().maxHp||c.floor<0||c.floor>5||c.lane< -1||c.lane>2||
           c.victories<0||c.victories>4||c.current<Campaign::Combat||c.current>Campaign::Boss||
           hp<0||hp>loadout().maxHp||enemy<0||enemy>60||block<0||block>1000||energy<0||energy>loadout().maxEnergy||turn<0||turn>100000||
           enemyBlock<0||enemyBlock>30||enemyStrength<0||enemyStrength>50||enemyPoison<0||enemyPoison>1000||!intent.valid())return false;
        if(c.complete!=(c.floor==5)||c.active!=(view==Fight||view==Camp))return false;
        if(view==Result&&!c.complete)return false;
        if(view==Map&&(c.complete||c.hp==0))return false;
        if(c.active&&(c.lane<0||c.floor>=5||c.current!=c.node(c.floor,c.lane)))return false;
        if(view==Camp&&(c.current!=Campaign::Rest||c.hp==0))return false;
        if(view==Fight){
            if(c.current==Campaign::Rest||hp!=c.hp||turn<1||enemy>c.enemyHp()||hand.size()>5)return false;
            auto remaining = loadout().initialPile;
            for (const auto* pile : {&drawPile,&discard,&hand}) {
                for (int card : *pile) {
                    const auto match = std::find(remaining.begin(), remaining.end(), card);
                    if (match == remaining.end()) return false;
                    remaining.erase(match);
                }
            }
            if (!remaining.empty()) return false;
        }
        return true;
    }
    std::string encode()const{
        std::ostringstream s;
        const int version = 4;
        s<<"CARDTOWER "<<version<<' '<<revision<<' '<<int(view)<<' '<<campaign.hp<<' '<<campaign.floor<<' '
         <<campaign.lane<<' '<<campaign.victories<<' '<<campaign.active<<' '<<campaign.complete<<' '
         <<int(campaign.current)<<' '<<hp<<' '<<enemy<<' '<<block<<' '<<energy<<' '<<turn<<' ';
        s<<enemyBlock<<' '<<enemyStrength<<' '<<intent.damage<<' '<<intent.hits<<' '<<intent.guard<<' '<<intent.strengthGain<<' ';
        s<<int(role)<<' '<<enemyPoison<<' ';
        for(const auto* pile:{&drawPile,&discard,&hand}){s<<pile->size()<<' ';for(int v:*pile)s<<v<<' ';}
        s<<rng<<' ';
        // 战斗日志含空格，写入时把空格替换成分隔符 0x1F，读档时再换回来，
        // 这样每条日志都是一个不含空白的词，普通 >> 即可完整读回。
        s<<log.size()<<' ';
        for(const auto& line:log){
            std::string token=line;
            std::replace(token.begin(),token.end(),' ','\x1f');
            s<<token<<' ';
        }
        s<<"END";return s.str();
    }
    static bool decode(const std::string& data,RunState& out){
        if(data.size()>20000)return false;
        RunState t;std::istringstream s(data);std::string magic,end;int version,v,n;
        if(!(s>>magic>>version)||magic!="CARDTOWER"||version<1||version>4)return false;
        if(!(s>>t.revision>>v)||v<0||v>3)return false;t.view=View(v);
        if(!(s>>t.campaign.hp>>t.campaign.floor>>t.campaign.lane>>t.campaign.victories
              >>t.campaign.active>>t.campaign.complete>>n)||n<0||n>3)return false;
        t.campaign.current=Campaign::Node(n);
        if(!(s>>t.hp>>t.enemy>>t.block>>t.energy>>t.turn))return false;
        if(version>=2){
            if(!(s>>t.enemyBlock>>t.enemyStrength>>t.intent.damage>>t.intent.hits>>t.intent.guard>>t.intent.strengthGain))return false;
        }else if(t.view==Fight){t.intent.damage=t.campaign.damage(t.turn);t.intent.hits=1;}
        if(version>=3){
            // 版本 4 起无论什么角色都会写入角色编号，因此 Legacy（0）也是合法值。
            if(!(s>>v>>t.enemyPoison)||v<int(TowerRole::Legacy)||v>int(TowerRole::Alchemist))return false;
            t.role=TowerRole(v);
        }
        for(auto* pile:{&t.drawPile,&t.discard,&t.hand}){
            if(!(s>>n)||n<0||size_t(n)>t.loadout().initialPile.size())return false;
            for(int i=0;i<n;++i){if(!(s>>v)||v<0||size_t(v)>=t.loadout().cards.size())return false;pile->push_back(v);}
        }
        // VS2017's random-engine reader throws on a truncated state.
        try { if(!(s>>t.rng))return false; }
        catch(const std::exception&) { return false; }
        if(version>=4){
            std::size_t count=0;
            if(!(s>>count)||count>maxLogLines)return false;
            for(std::size_t i=0;i<count;++i){
                std::string token;
                if(!(s>>token)||token.size()>300)return false;
                std::replace(token.begin(),token.end(),'\x1f',' ');
                t.log.push_back(token);
            }
        }
        if(!(s>>end)||end!="END"||!t.valid())return false;
        s>>std::ws;if(!s.eof())return false;
        out=t;return true;
    }
    int hitEnemy(int damage){
        const int absorbed=std::min(enemyBlock,damage);enemyBlock-=absorbed;
        int loss=std::min(enemy,damage-absorbed);enemy-=loss;return loss;
    }
    spire::AttackResult applyPlayerCard(const spire::CardDefinition& card) {
        spire::AttackResult result;
        logEvent("打出「" + card.name + "」");
        auto character = makeTowerCharacter(role);
        if (character) {
            spire::Combatant target(campaign.enemyHp());
            target.takeDamage(campaign.enemyHp() - enemy);
            target.gainBlock(enemyBlock);
            target.addPoison(enemyPoison);
            result = character->attack(target, card.damage);
            target.addPoison(card.poison);
            enemy = target.hp();
            enemyBlock = target.block();
            enemyPoison = target.poison();
            character->gainBlock(block + card.block);
            block = character->block();
        } else {
            const int previousBlock = enemyBlock;
            result.hpLost = hitEnemy(card.damage);
            result.blockLost = previousBlock - enemyBlock;
            block += card.block;
        }
        energy -= card.energyCost;

        // 按结算顺序记录效果，便于战斗日志追溯先后。
        if (result.hpLost) logEvent("造成 " + std::to_string(result.hpLost) + " 点伤害");
        if (result.blockLost) logEvent("敌人护盾抵挡 " + std::to_string(result.blockLost) + " 点");
        if (result.bonusDamage) logEvent("毒刃消耗中毒，额外 " + std::to_string(result.bonusDamage) + " 点伤害");
        if (card.block) logEvent("获得 " + std::to_string(card.block) + " 点格挡");
        if (card.poison) logEvent("施加 " + std::to_string(card.poison) + " 层中毒");
        return result;
    }
    int resolveEnemyPoison() {
        if (!enemyPoison || !enemy) return 0;
        spire::Combatant target(campaign.enemyHp());
        target.takeDamage(campaign.enemyHp() - enemy);
        target.addPoison(enemyPoison);
        const int loss = target.resolvePoison();
        enemy = target.hp();
        enemyPoison = target.poison();
        if (loss) logEvent("敌人受到 " + std::to_string(loss) + " 点毒伤，剩余中毒 " + std::to_string(enemyPoison) + " 层");
        return loss;
    }
    int resolveEnemy(){
        if(hp<=0||enemy<=0)return 0;
        enemyBlock=0;const int before=hp;
        for(int hit=0;hit<intent.hits&&hp>0;++hit){
            int absorbed=std::min(block,intent.damage);block-=absorbed;
            hp=std::max(0,hp-(intent.damage-absorbed));
        }
        enemyBlock=intent.guard;enemyStrength=std::min(50,enemyStrength+intent.strengthGain);
        campaign.hp=hp;
        const int dealt=before-hp;
        if(intent.hits)logEvent("敌人攻击 "+std::to_string(intent.hits)+" 次，你受到 "+std::to_string(dealt)+" 点伤害");
        if(intent.guard)logEvent("敌人获得 "+std::to_string(intent.guard)+" 点格挡");
        if(intent.strengthGain)logEvent("敌人力量 +"+std::to_string(intent.strengthGain));
        return dealt;
    }
};

inline int saveStateSelfTest(){
    RunState s,t;s.campaign.enter(1);s.view=RunState::Fight;s.turn=3;s.hp=s.campaign.hp=23;
    s.enemy=12;s.block=5;s.energy=1;s.drawPile={0,0,1};s.hand={0,1};s.discard={0,0,1,1,1};s.revision=42;
    s.logEvent("测试日志：中文与 空格 都要还原");
    if(!RunState::decode(s.encode(),t)||s.encode()!=t.encode()||s.rng()!=t.rng())return 20;
    if(t.log.size()!=1||t.log[0]!=s.log[0])return 28;
    if(RunState::decode("CARDTOWER 99",t)||RunState::decode(s.encode()+" garbage",t))return 21;
    auto bad=s;bad.hand.push_back(0);if(RunState::decode(bad.encode(),t))return 22;
    bad=s;bad.energy=4;if(RunState::decode(bad.encode(),t))return 23;
    bad=s;bad.campaign.hp=24;if(RunState::decode(bad.encode(),t))return 24;
    for(size_t i=0;i<s.encode().size();i+=97)if(RunState::decode(s.encode().substr(0,i),t))return 25;
    RunState camp;camp.campaign.enter(0);camp.campaign.completeBattle(true);camp.campaign.enter(0);
    camp.view=RunState::Camp;if(!RunState::decode(camp.encode(),t)||!t.campaign.rest())return 26;
    t.view=RunState::Map;if(!RunState::decode(t.encode(),camp))return 27;
    return 0;
}

inline int enemySelfTest(){
    auto multi=planEnemy(Campaign::Elite,1,false,0);
    if(multi.damage!=5||multi.hits!=2)return 50;
    RunState s;s.hp=60;s.block=7;s.intent=multi;
    if(s.resolveEnemy()!=3||s.block!=0||s.hp!=57)return 51;
    s.intent=planEnemy(Campaign::Elite,2,false,0);s.resolveEnemy();
    if(s.enemyBlock!=8||s.enemyStrength!=1||s.hitEnemy(6)!=0||s.enemyBlock!=2)return 52;
    if(s.hitEnemy(6)!=4||s.enemyBlock!=0)return 53;
    s.block=100;s.intent=planEnemy(Campaign::Boss,3,true,2);
    if(s.intent.damage!=18||s.resolveEnemy()!=0)return 54;
    s.enemy=0;s.intent=multi;int hp=s.hp;if(s.resolveEnemy()!=0||s.hp!=hp)return 55;
    RunState fixture;fixture.campaign.enter(1);fixture.view=RunState::Fight;fixture.turn=1;
    fixture.enemy=fixture.campaign.enemyHp();
    fixture.intent=multi;fixture.enemyBlock=6;fixture.enemyStrength=2;
    fixture.hand={0,0,0,0,0};fixture.drawPile={1,1,1,1,1};RunState restored;
    if(!RunState::decode(fixture.encode(),restored)||restored.encode()!=fixture.encode())return 56;
    // 显式构造一份版本 1 的旧存档，验证旧格式仍能读入并推导出敌人意图。
    // 版本 1 没有意图字段和角色字段，读档时应按当前层数重新计算意图。
    std::ostringstream legacy;
    legacy<<"CARDTOWER 1 "<<fixture.revision<<' '<<int(fixture.view)<<' '
          <<fixture.campaign.hp<<' '<<fixture.campaign.floor<<' '<<fixture.campaign.lane<<' '
          <<fixture.campaign.victories<<' '<<fixture.campaign.active<<' '<<fixture.campaign.complete<<' '
          <<int(fixture.campaign.current)<<' '
          <<fixture.hp<<' '<<fixture.enemy<<' '<<fixture.block<<' '<<fixture.energy<<' '<<fixture.turn<<' ';
    for(const auto* pile:{&fixture.drawPile,&fixture.discard,&fixture.hand}){
        legacy<<pile->size()<<' ';for(int v:*pile)legacy<<v<<' ';
    }
    legacy<<fixture.rng<<" END";
    if(!RunState::decode(legacy.str(),restored)||restored.intent.damage!=fixture.campaign.damage(1)||restored.intent.hits!=1)return 57;
    return 0;
}
