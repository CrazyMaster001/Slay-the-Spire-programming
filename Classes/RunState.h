#pragma once
#include "Campaign.h"
#include "EnemyAI.h"
#include "TowerRoles.h"
#include <random>
#include <sstream>
#include <vector>

struct RunState {
    // 界面状态。数值会写进存档，新状态只能追加在末尾，
    // 否则旧存档会把 Result 读成别的界面。
    // Reward 是战斗胜利后的选牌界面，排在最后，值为 4。
    enum View { Map, Fight, Camp, Result, Reward } view=Map;
    Campaign campaign;
    int hp=60, enemy=42, block=0, energy=3, turn=0;
    int enemyBlock=0,enemyStrength=0;
    TowerRole role=TowerRole::Legacy;
    int enemyPoison=0;
    EnemyIntent intent;
    unsigned long long revision=0;
    std::vector<int> drawPile, discard, hand;

    // 本局冒险的完整牌组，存 loadout().cards 的下标，允许重复。
    // 每场战斗开始时由它生成抽牌堆；战后选到的牌会追加到这里，
    // 所以新牌会进入之后的战斗，并随存档一起保存。
    std::vector<int> deck;

    // 战后奖励界面当前展示的候选牌，存 loadout().cards 的下标。
    // 放在 RunState 而不是界面里，是为了在奖励界面退出再读档时，
    // 仍然能恢复同一组候选牌。
    std::vector<int> reward;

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
        // 新冒险从角色的初始牌组开始；
        // 之后每场战斗胜利只会向 deck 追加卡牌，不会重置它。
        deck = loadout().initialPile;
        reward.clear();
    }
    void beginFight() {
        hp = campaign.hp;
        enemy = campaign.enemyHp();
        enemyBlock = enemyStrength = enemyPoison = block = turn = 0;
        // 每场战斗都从本局牌组重新生成抽牌堆，
        // 这样战后选到的牌才会真正出现在下一场战斗中。
        drawPile = deck;
        discard.clear();
        hand.clear();
        reward.clear();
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

    // 战斗胜利后进入选牌界面。
    // 从当前角色的奖励卡池中随机抽至多 3 张不重复的卡作为候选。
    // 随机数来自 rng，而 rng 本身会被存档保存，所以同一存档的候选牌可复现。
    void beginReward() {
        reward.clear();
        std::vector<int> candidates = loadout().rewardPool;
        std::shuffle(candidates.begin(), candidates.end(), rng);
        const std::size_t count = std::min<std::size_t>(3, candidates.size());
        reward.assign(candidates.begin(), candidates.begin() + count);
        view = Reward;
        logEvent("战斗胜利，获得选牌机会");
    }

    // 选中第 index 张候选牌，把它追加到本局牌组，然后离开选牌界面。
    // 返回 false 表示当前不在选牌状态或下标非法，界面据此不做任何改动。
    // 注意：先取出卡牌下标再清空 reward，避免访问已失效的数据。
    bool takeReward(int index) {
        if (view != Reward || index < 0 || index >= static_cast<int>(reward.size())) {
            return false;
        }

        const int card = reward[index];
        deck.push_back(card);
        logEvent("将「" + loadout().cards[card].name + "」加入牌组");

        reward.clear();
        view = campaign.complete ? Result : Map;
        return true;
    }

    // 放弃本次奖励，牌组保持不变。
    bool skipReward() {
        if (view != Reward) {
            return false;
        }

        reward.clear();
        view = campaign.complete ? Result : Map;
        return true;
    }

    bool valid()const{
        const auto& c=campaign;
        if(role<TowerRole::Legacy||role>TowerRole::Alchemist)return false;
        // 牌组与候选牌都只能引用当前角色卡牌库中的下标。
        // 数量上限用于挡住损坏存档导致的异常膨胀。
        if(deck.size()>100||reward.size()>3)return false;
        for(int card:deck){
            if(card<0||static_cast<std::size_t>(card)>=loadout().cards.size())return false;
        }
        for(int card:reward){
            if(std::find(loadout().rewardPool.begin(),loadout().rewardPool.end(),card)==
               loadout().rewardPool.end())return false;
        }
        // 候选牌只在选牌界面存在；其他界面必须为空，避免读档后残留。
        if(view!=Reward&&!reward.empty())return false;
        if(view==Reward&&(c.complete||hp<=0||reward.empty()))return false;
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
            if(deck.empty())return false;
            if(c.current==Campaign::Rest||hp!=c.hp||turn<1||enemy>c.enemyHp()||hand.size()>5)return false;
            // 战斗中三个牌堆的并集必须与本局牌组完全一致：
            // 既不能凭空多出卡牌，也不能丢失卡牌。
            auto remaining = deck;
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
        // 版本 5 在牌堆之后新增了“本局牌组”和“战后候选牌”两个字段。
        // 旧版本读取时按顺序停在牌堆之后，因此新增字段不会破坏兼容性。
        const int version = 5;
        s<<"CARDTOWER "<<version<<' '<<revision<<' '<<int(view)<<' '<<campaign.hp<<' '<<campaign.floor<<' '
         <<campaign.lane<<' '<<campaign.victories<<' '<<campaign.active<<' '<<campaign.complete<<' '
         <<int(campaign.current)<<' '<<hp<<' '<<enemy<<' '<<block<<' '<<energy<<' '<<turn<<' ';
        s<<enemyBlock<<' '<<enemyStrength<<' '<<intent.damage<<' '<<intent.hits<<' '<<intent.guard<<' '<<intent.strengthGain<<' ';
        s<<int(role)<<' '<<enemyPoison<<' ';
        for(const auto* pile:{&drawPile,&discard,&hand}){s<<pile->size()<<' ';for(int v:*pile)s<<v<<' ';}
        // 本局牌组与候选牌统一使用“数量 + 下标”的写法，和牌堆保持一致。
        s<<deck.size()<<' ';for(int v:deck)s<<v<<' ';
        s<<reward.size()<<' ';for(int v:reward)s<<v<<' ';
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
        // 上限既用于挡住损坏的存档，也要给“60 条日志 + 100 张牌组”留出空间。
        if(data.size()>40000)return false;
        RunState t;std::istringstream s(data);std::string magic,end;int version,v,n;
        if(!(s>>magic>>version)||magic!="CARDTOWER"||version<1||version>5)return false;
        // 界面编号 4（Reward）是版本 5 才引入的，旧存档不允许出现。
        if(!(s>>t.revision>>v)||v<0||v>4)return false;
        if(version<5&&v>3)return false;
        t.view=View(v);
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
            // 牌组会随战后选牌增长，所以这里不能再用初始牌组的张数当上限。
            if(!(s>>n)||n<0||n>100)return false;
            for(int i=0;i<n;++i){if(!(s>>v)||v<0||size_t(v)>=t.loadout().cards.size())return false;pile->push_back(v);}
        }
        if(version>=5){
            // 版本 5 直接读取本局牌组与候选牌。
            if(!(s>>n)||n<0||n>100)return false;
            for(int i=0;i<n;++i){
                if(!(s>>v)||v<0||size_t(v)>=t.loadout().cards.size())return false;
                t.deck.push_back(v);
            }
            if(!(s>>n)||n<0||n>3)return false;
            for(int i=0;i<n;++i){
                if(!(s>>v)||std::find(t.loadout().rewardPool.begin(),t.loadout().rewardPool.end(),v)==
                   t.loadout().rewardPool.end())return false;
                t.reward.push_back(v);
            }
        }else{
            // 版本 5 之前的存档没有独立牌组字段。
            // 战斗中三个牌堆的并集就是本局全部卡牌，据此还原牌组；
            // 若牌堆都为空（例如刚创建冒险还没开战），退回初始牌组。
            for(const auto* pile:{&t.drawPile,&t.discard,&t.hand}){
                t.deck.insert(t.deck.end(),pile->begin(),pile->end());
            }
            if(t.deck.empty())t.deck=t.loadout().initialPile;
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
    // 这组牌堆正好是初始牌组的排列，因此牌组字段也取初始牌组。
    s.deck=s.loadout().initialPile;
    s.logEvent("测试日志：中文与 空格 都要还原");
    if(!RunState::decode(s.encode(),t)||s.encode()!=t.encode()||s.rng()!=t.rng())return 20;
    if(t.log.size()!=1||t.log[0]!=s.log[0])return 28;
    // 牌组必须原样读回，选牌界面之外的候选牌必须为空。
    if(t.deck!=s.deck||!t.reward.empty())return 29;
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
    // 三个牌堆合起来就是本局牌组，测试数据保持与初始牌组一致。
    fixture.deck=fixture.loadout().initialPile;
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

// 战后选牌的规则自测：覆盖候选牌生成、写入牌组、存档恢复和跳过奖励。
// 返回 0 表示全部通过，其他值指向第一条失败的检查，方便定位问题。
inline int rewardSelfTest(){
    // 1. 新冒险的牌组应等于角色的初始牌组。
    RunState s;
    s.chooseRole(TowerRole::Guardian);
    if(s.deck!=s.loadout().initialPile)return 60;

    // 2. 打完一场普通战斗后进入选牌界面，应得到 3 张互不相同的候选牌。
    s.campaign.enter(0);
    s.view=RunState::Fight;
    s.beginFight();
    s.enemy=0;
    s.campaign.hp=s.hp;
    if(!s.campaign.completeBattle(true))return 61;
    s.beginReward();
    if(s.view!=RunState::Reward||s.reward.size()!=3)return 62;
    for(int i=0;i<3;++i){
        // 候选牌必须来自奖励卡池。
        if(std::find(s.loadout().rewardPool.begin(),s.loadout().rewardPool.end(),s.reward[i])==
           s.loadout().rewardPool.end())return 63;
        // 同一次奖励中不能出现重复的卡。
        for(int j=0;j<i;++j)if(s.reward[i]==s.reward[j])return 64;
    }

    // 3. 奖励界面本身必须能存档并原样读回。
    RunState restored;
    if(!RunState::decode(s.encode(),restored))return 65;
    if(restored.view!=RunState::Reward||restored.reward!=s.reward||
       restored.deck!=s.deck)return 66;

    // 4. 选一张牌后，牌组应增加一张，并且回到地图。
    const int chosen=restored.reward[1];
    if(!restored.takeReward(1)||restored.view!=RunState::Map)return 67;
    if(restored.deck.size()!=s.deck.size()+1||restored.deck.back()!=chosen)return 68;

    // 5. 选牌结果也要随存档保存，读回后牌组不变。
    if(!RunState::decode(restored.encode(),s))return 69;
    if(s.deck!=restored.deck)return 70;

    // 6. 跳过奖励不应改动牌组。
    RunState skip;
    skip.chooseRole(TowerRole::Alchemist);
    skip.campaign.enter(0);
    skip.view=RunState::Fight;
    skip.beginFight();
    skip.enemy=0;
    skip.campaign.hp=skip.hp;
    skip.campaign.completeBattle(true);
    skip.beginReward();
    const auto before=skip.deck;
    if(!skip.skipReward()||skip.deck!=before||skip.view!=RunState::Map)return 71;

    // 7. 下一场战斗的抽牌堆应来自新牌组，而不是初始牌组。
    //    第 1 层第 1 列是普通战斗节点，可以直接进入。
    RunState next;
    next.chooseRole(TowerRole::Guardian);
    next.campaign.enter(0);
    next.view=RunState::Fight;
    next.beginFight();
    next.enemy=0;
    next.campaign.hp=next.hp;
    next.campaign.completeBattle(true);
    next.beginReward();
    if(!next.takeReward(0))return 72;
    if(!next.campaign.enter(1))return 73;
    next.beginFight();
    if(next.drawPile.size()!=next.deck.size())return 74;
    return 0;
}
