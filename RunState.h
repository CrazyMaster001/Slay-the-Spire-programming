#pragma once
#include "Campaign.h"
#include "EnemyAI.h"
#include <random>
#include <sstream>
#include <vector>

struct RunState {
    enum View { Map, Fight, Camp, Result } view=Map;
    Campaign campaign;
    int hp=60, enemy=42, block=0, energy=3, turn=0;
    int enemyBlock=0,enemyStrength=0;
    EnemyIntent intent;
    unsigned long long revision=0;
    std::vector<int> drawPile, discard, hand;
    std::mt19937 rng{std::random_device{}()};
    bool valid()const{
        const auto& c=campaign;
        if(c.hp<0||c.hp>60||c.floor<0||c.floor>5||c.lane< -1||c.lane>2||
           c.victories<0||c.victories>4||c.current<Campaign::Combat||c.current>Campaign::Boss||
           hp<0||hp>60||enemy<0||enemy>60||block<0||block>1000||energy<0||energy>3||turn<0||turn>100000||
           enemyBlock<0||enemyBlock>30||enemyStrength<0||enemyStrength>50||!intent.valid())return false;
        if(c.complete!=(c.floor==5)||c.active!=(view==Fight||view==Camp))return false;
        if(view==Result&&!c.complete)return false;
        if(view==Map&&(c.complete||c.hp==0))return false;
        if(c.active&&(c.lane<0||c.floor>=5||c.current!=c.node(c.floor,c.lane)))return false;
        if(view==Camp&&(c.current!=Campaign::Rest||c.hp==0))return false;
        if(view==Fight){
            if(c.current==Campaign::Rest||hp!=c.hp||turn<1||enemy>c.enemyHp()||hand.size()>5)return false;
            int strikes=0,defends=0;
            for(const auto* pile:{&drawPile,&discard,&hand})for(int card:*pile){
                if(card==0)++strikes;else if(card==1)++defends;else return false;
            }
            if(strikes!=5||defends!=5)return false;
        }
        return true;
    }
    std::string encode()const{
        std::ostringstream s;
        s<<"CARDTOWER 2 "<<revision<<' '<<int(view)<<' '<<campaign.hp<<' '<<campaign.floor<<' '
         <<campaign.lane<<' '<<campaign.victories<<' '<<campaign.active<<' '<<campaign.complete<<' '
         <<int(campaign.current)<<' '<<hp<<' '<<enemy<<' '<<block<<' '<<energy<<' '<<turn<<' ';
        s<<enemyBlock<<' '<<enemyStrength<<' '<<intent.damage<<' '<<intent.hits<<' '<<intent.guard<<' '<<intent.strengthGain<<' ';
        for(const auto* pile:{&drawPile,&discard,&hand}){s<<pile->size()<<' ';for(int v:*pile)s<<v<<' ';}
        s<<rng<<" END";return s.str();
    }
    static bool decode(const std::string& data,RunState& out){
        if(data.size()>20000)return false;
        RunState t;std::istringstream s(data);std::string magic,end;int version,v,n;
        if(!(s>>magic>>version)||magic!="CARDTOWER"||(version!=1&&version!=2))return false;
        if(!(s>>t.revision>>v)||v<0||v>3)return false;t.view=View(v);
        if(!(s>>t.campaign.hp>>t.campaign.floor>>t.campaign.lane>>t.campaign.victories
              >>t.campaign.active>>t.campaign.complete>>n)||n<0||n>3)return false;
        t.campaign.current=Campaign::Node(n);
        if(!(s>>t.hp>>t.enemy>>t.block>>t.energy>>t.turn))return false;
        if(version==2){
            if(!(s>>t.enemyBlock>>t.enemyStrength>>t.intent.damage>>t.intent.hits>>t.intent.guard>>t.intent.strengthGain))return false;
        }else if(t.view==Fight){t.intent.damage=t.campaign.damage(t.turn);t.intent.hits=1;}
        for(auto* pile:{&t.drawPile,&t.discard,&t.hand}){
            if(!(s>>n)||n<0||n>10)return false;
            for(int i=0;i<n;++i){if(!(s>>v)||v<0||v>1)return false;pile->push_back(v);}
        }
        // VS2017's random-engine reader throws on a truncated state.
        try { if(!(s>>t.rng>>end))return false; }
        catch(const std::exception&) { return false; }
        if(end!="END"||!t.valid())return false;
        s>>std::ws;if(!s.eof())return false;
        out=t;return true;
    }
    int hitEnemy(int damage){
        const int absorbed=std::min(enemyBlock,damage);enemyBlock-=absorbed;
        int loss=std::min(enemy,damage-absorbed);enemy-=loss;return loss;
    }
    int resolveEnemy(){
        if(hp<=0||enemy<=0)return 0;
        enemyBlock=0;const int before=hp;
        for(int hit=0;hit<intent.hits&&hp>0;++hit){
            int absorbed=std::min(block,intent.damage);block-=absorbed;
            hp=std::max(0,hp-(intent.damage-absorbed));
        }
        enemyBlock=intent.guard;enemyStrength=std::min(50,enemyStrength+intent.strengthGain);
        campaign.hp=hp;return before-hp;
    }
};

inline int saveStateSelfTest(){
    RunState s,t;s.campaign.enter(1);s.view=RunState::Fight;s.turn=3;s.hp=s.campaign.hp=23;
    s.enemy=12;s.block=5;s.energy=1;s.drawPile={0,0,1};s.hand={0,1};s.discard={0,0,1,1,1};s.revision=42;
    if(!RunState::decode(s.encode(),t)||s.encode()!=t.encode()||s.rng()!=t.rng())return 20;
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
    auto old=fixture.encode();old.replace(0,11,"CARDTOWER 1");
    std::istringstream input(old);std::string token;std::ostringstream legacy;
    for(int i=0;input>>token;++i)if(i<16||i>=22)legacy<<token<<' ';
    if(!RunState::decode(legacy.str(),restored)||restored.intent.damage!=fixture.campaign.damage(1)||restored.intent.hits!=1)return 57;
    return 0;
}
