#include "MapMenuScene.h"
#include <algorithm>
#include <random>
#include <vector>
#include "Campaign.h"
USING_NS_CC;

class TowerScene : public Layer {
    Campaign campaign;
    enum View { Map, Fight, Camp, Result } view=Map;
    bool pending=false;
    int hp=60, enemy=42, block=0, energy=3, turn=0;
    std::vector<int> draw, discard, hand;
    std::mt19937 rng{std::random_device{}()};
    std::string message=u8"\u70b9\u51fb\u624b\u724c\u51fa\u724c\uff0c\u7136\u540e\u7ed3\u675f\u56de\u5408\u3002";
    Label* text(const std::string& s,float size,Vec2 p,Color3B c=Color3B::WHITE){
        auto l=Label::createWithSystemFont(s,"Microsoft YaHei",size);
        l->setPosition(p); l->setColor(c); addChild(l,2); return l;
    }
    void panel(Vec2 p,Size s,Color4B c){auto n=LayerColor::create(c,s.width,s.height);n->setPosition(p);addChild(n);}
    void button(const std::string& s,Vec2 p,const std::function<void()>& fn){
        auto l=Label::createWithSystemFont(s,"Microsoft YaHei",23);
        auto item=MenuItemLabel::create(l,[fn](Ref*){fn();});
        auto menu=Menu::create(item,nullptr);menu->setPosition(p);addChild(menu,3);
    }
    void refresh(){pending=true;scheduleOnce([this](float){pending=false;render();},0,"refresh");}
    void enterNode(int col){
        if(pending||!campaign.enter(col))return;
        if(campaign.current==Campaign::Rest){view=Camp;refresh();return;}
        hp=campaign.hp;enemy=campaign.enemyHp();turn=0;block=0;
        draw={0,0,0,0,0,1,1,1,1,1};discard.clear();hand.clear();
        std::shuffle(draw.begin(),draw.end(),rng);startTurn();
        message=u8"\u70b9\u51fb\u624b\u724c\u51fa\u724c\uff0c\u7136\u540e\u7ed3\u675f\u56de\u5408\u3002";view=Fight;refresh();
    }
    const char* nodeName(Campaign::Node n){
        return n==Campaign::Boss?u8"\u9996\u9886":n==Campaign::Elite?u8"\u7cbe\u82f1":n==Campaign::Rest?u8"\u8425\u706b":u8"\u6218\u6597";
    }
    void renderMap(){
        text(u8"\u7070\u70ec\u4e4b\u5854 \u00b7 \u722c\u5854\u8def\u7ebf",34,{550,650},{235,204,143});
        text(u8"\u751f\u547d "+std::to_string(campaign.hp)+u8" / 60     \u5df2\u83b7\u80dc "+std::to_string(campaign.victories)+u8" \u573a",22,{550,602});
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
        ++turn;energy=3;block=0;
        for(int i=0;i<5;++i){
            if(draw.empty()){draw.swap(discard);std::shuffle(draw.begin(),draw.end(),rng);}
            if(draw.empty())break;hand.push_back(draw.back());draw.pop_back();
        }
    }
    void play(int i){
        if(pending||view!=Fight||hp<=0||enemy<=0||i<0||i>=(int)hand.size())return;
        if(energy==0){message=u8"\u80fd\u91cf\u4e0d\u8db3\uff0c\u8bf7\u7ed3\u675f\u56de\u5408\u3002";refresh();return;}
        int card=hand.at(i);--energy;
        if(card==0){enemy=std::max(0,enemy-6);message=u8"\u4f60\u4f7f\u7528\u6253\u51fb\uff0c\u9020\u6210 6 \u70b9\u4f24\u5bb3\u3002";}
        else{block+=5;message=u8"\u4f60\u4f7f\u7528\u9632\u5fa1\uff0c\u83b7\u5f97 5 \u70b9\u683c\u6321\u3002";}
        discard.push_back(card);hand.erase(hand.begin()+i);
        if(enemy==0)message=u8"\u6218\u6597\u80dc\u5229\uff01\u4f60\u51fb\u8d25\u4e86\u5b88\u5854\u8005\u3002";
        refresh();
    }
    void endTurn(){
        if(pending||view!=Fight||hp<=0||enemy<=0)return;
        int damage=std::max(0,campaign.damage(turn)-block);hp=std::max(0,hp-damage);
        campaign.hp=hp;
        discard.insert(discard.end(),hand.begin(),hand.end());hand.clear();
        message=u8"\u654c\u4eba\u53cd\u51fb\uff0c\u4f60\u53d7\u5230 "+std::to_string(damage)+u8" \u70b9\u4f24\u5bb3\u3002";
        if(hp==0)message=u8"\u6311\u6218\u5931\u8d25\u3002\u518d\u8bd5\u4e00\u6b21\uff0c\u5408\u7406\u4f7f\u7528\u9632\u5fa1\u724c\u3002";
        else startTurn();refresh();
    }
    void render(){
        removeAllChildren();
        panel({0,0},{1100,700},{18,23,36,255});
        if(view==Map){renderMap();return;}
        if(view==Camp){
            text(u8"\u8425\u706b \u00b7 \u4f11\u606f",36,{550,510},{235,204,143});
            text(u8"\u5f53\u524d\u751f\u547d "+std::to_string(campaign.hp)+" / 60",27,{550,400});
            text(u8"\u4f11\u606f\u6062\u590d 20 \u70b9\u751f\u547d\uff0c\u6bcf\u5904\u8425\u706b\u53ea\u80fd\u4f7f\u7528\u4e00\u6b21\u3002",23,{550,340});
            button(u8"\u4f11\u606f\u5e76\u7ee7\u7eed\u722c\u5854",{550,230},[this]{if(!pending&&campaign.rest()){view=Map;refresh();}});return;
        }
        if(view==Result){
            text(u8"\u767b\u9876\u6210\u529f\uff01",44,{550,440},{235,204,143});
            text(u8"\u4f60\u51fb\u8d25\u4e86\u7070\u70ec\u5b88\u536b\uff0c\u5b8c\u6210\u672c\u6b21\u722c\u5854\u3002",26,{550,350});
            button(u8"\u5f00\u59cb\u65b0\u7684\u6311\u6218",{550,230},[]{Director::getInstance()->replaceScene(MapMenuScene::createScene());});return;
        }
        panel({0,300},{1100,2},{89,101,125,255});
        text(u8"\u7070\u70ec\u4e4b\u5854",36,{155,650},{235,204,143});
        text(u8"\u7b2c "+std::to_string(campaign.floor+1)+u8" \u5c42 \u00b7 "+nodeName(campaign.current),20,{850,650},{164,175,195});
        panel({140,360},{180,200},{40,78,100,255});
        panel({775,360},{180,200},{105,46,58,255});
        text(u8"\u65c5\u8005",32,{230,490});text(campaign.current==Campaign::Boss?u8"\u7070\u70ec\u5b88\u536b":campaign.current==Campaign::Elite?u8"\u7cbe\u82f1\u5b88\u536b":u8"\u5b88\u5854\u8005",32,{865,490});
        text(u8"\u751f\u547d "+std::to_string(hp)+" / 60",24,{230,430});
        text(u8"\u683c\u6321 "+std::to_string(block),22,{230,390},{122,204,240});
        text(u8"\u751f\u547d "+std::to_string(enemy)+" / "+std::to_string(campaign.enemyHp()),24,{865,430});
        text(u8"\u610f\u56fe\uff1a\u653b\u51fb "+std::to_string(campaign.damage(turn)),22,{865,390},{255,170,150});
        text(message,22,{550,330},{235,204,143});
        text(u8"\u80fd\u91cf "+std::to_string(energy)+" / 3",24,{100,270},{130,216,242});
        text(u8"\u56de\u5408 "+std::to_string(turn),21,{550,590},{164,175,195});
        text(u8"\u62bd\u724c\u5806 "+std::to_string(draw.size())+u8"   \u5f03\u724c\u5806 "+std::to_string(discard.size()),19,{870,270});
        if(hp>0&&enemy>0){
            float left=550-((int)hand.size()-1)*97.0f;
            for(int i=0;i<(int)hand.size();++i){
                float x=left+i*194.0f;bool attack=hand[i]==0;
                panel({x-85,80},{170,160},attack?Color4B(112,51,56,255):Color4B(40,79,107,255));
                button(attack?u8"\u6253\u51fb  \u00b7  1\n\n\u9020\u6210 6 \u70b9\u4f24\u5bb3":u8"\u9632\u5fa1  \u00b7  1\n\n\u83b7\u5f97 5 \u70b9\u683c\u6321",{x,166},[this,i]{play(i);});
            }
            button(u8"\u7ed3\u675f\u56de\u5408  \u2192",{940,40},[this]{endTurn();});
        }else if(enemy==0)button(u8"\u7ee7\u7eed\u722c\u5854  \u2192",{550,170},[this]{
            if(pending)return;campaign.hp=hp;
            if(campaign.completeBattle(true)){view=campaign.complete?Result:Map;refresh();}
        });
        else button(u8"\u91cd\u65b0\u6311\u6218",{550,170},[]{Director::getInstance()->replaceScene(MapMenuScene::createScene());});
        text(u8"\u6bcf\u56de\u5408\u62bd 5 \u5f20\u724c\uff0c\u6062\u590d 3 \u70b9\u80fd\u91cf\uff1b\u683c\u6321\u5728\u4e0b\u56de\u5408\u6e05\u7a7a\u3002",18,{480,40},{164,175,195});
    }
public:
    CREATE_FUNC(TowerScene);
    bool init()override{
        if(!Layer::init())return false;
        render();return true;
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
