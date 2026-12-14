#pragma once
#include "BattleStage.h"
#include "Campaign.h"
#include <cmath>

namespace trail {
using namespace cocos2d;
using battle::shape;
using battle::tint;
using battle::gem;

inline DrawNode* brush(Node* parent, Vec2 position=Vec2::ZERO, int depth=0) {
    auto ink=DrawNode::create();
    ink->setPosition(position);
    parent->addChild(ink,depth);
    return ink;
}

inline Label* caption(Node* parent, const std::string& value, float size, Vec2 position, unsigned color=0xffedc1) {
    auto label=Label::createWithSystemFont(value,uiFontName(),size);
    label->setColor(Color3B(Color4B(tint(color))));
    label->setPosition(position);
    parent->addChild(label,3);
    return label;
}

inline void halo(DrawNode* ink, Vec2 center, float radius, unsigned color, float alpha, float squash=1) {
    for(int band=1;band<=12;++band)
        ink->drawSolidCircle(center,radius*band/12,0,48,1,squash,tint(color,alpha));
}

inline void pulse(Node* node,float speed,float scale) {
    node->runAction(RepeatForever::create(Sequence::create(
        EaseSineInOut::create(ScaleTo::create(speed,scale)),
        EaseSineInOut::create(ScaleTo::create(speed,1)),nullptr)));
}

inline void pine(DrawNode* ink,Vec2 base,float height,unsigned shade,unsigned edge) {
    auto point=[=](float along,float up){return base+Vec2(along*height,up*height);};
    ink->drawTriangle(point(-.035f,0),point(.035f,0),point(0,.92f),tint(shade));
    for(int tier=0;tier<5;++tier) {
        float wide=.26f-tier*.036f;
        float level=.08f+tier*.15f;
        Vec2 tip=point(0,level+.32f);
        ink->drawTriangle(point(-wide,level),point(wide,level+.045f),tip,tint(shade));
        ink->drawTriangle(point(-wide,level),point(-.04f,level+.1f),tip,tint(edge));
    }
}

inline void peak(DrawNode* ink, Vec2 tip, float span, unsigned left, unsigned right, unsigned snow) {
    auto at=[=](float along,float down){return tip+Vec2(along*span,-down*span);};
    ink->drawTriangle(at(-1,.85f),tip,at(1,.85f),tint(right));
    ink->drawTriangle(at(-1,.85f),tip,at(-.09f,.85f),tint(left));
    ink->drawTriangle(at(-.45f,.39f),tip,at(-.11f,.26f),tint(snow));
    ink->drawTriangle(at(-.11f,.26f),tip,at(-.01f,.13f),tint(snow));
    ink->drawTriangle(at(-.01f,.13f),tip,at(.23f,.2f),tint(snow,.54f));
    ink->drawTriangle(at(.16f,.33f),tip,at(.24f,.29f),tint(snow,.42f));
    ink->drawTriangle(at(-.3f,.55f),at(-.08f,.29f),at(-.12f,.38f),tint(right,.55f));
}

inline void sky(Node* scene,bool camping) {
    auto ink=brush(scene);
    const auto dusk=tint(camping?0x102043:0x212149);
    unsigned horizon=camping?0x608899:0xf5946c;
    const auto low=tint(horizon);
    for(int index=0;index<180;++index) {
        float fade=std::pow(index/180.f,1.65f);
        Color4F paint(dusk.r+(low.r-dusk.r)*fade,dusk.g+(low.g-dusk.g)*fade,
                      dusk.b+(low.b-dusk.b)*fade,1);
        ink->drawSolidRect({0,664.f-index*2},{1100,666.f-index*2},paint);
    }
    for(int index=1;index<144;++index) {
        Vec2 point(9.f+index*283%1081,385.f+index*index*47%273);
        if(point.x<475 && point.y>576)continue;
        ink->drawDot(point,.65f+(index%4)*.33f,tint(0xffedcb,.36f+(index%5)*.1f));
        if(index%13==0) gem(ink,point,4.5f,0xffe0ab);
    }
    Vec2 moon=camping?Vec2(725,552):Vec2(925,525);
    halo(ink,moon,camping?112.f:139.f,0xffbe80,.038f);
    ink->drawSolidCircle(moon,camping?54.f:81.f,0,84,tint(camping?0xffefd4:0xffdb9e));
    for(int index=0;index<19;++index) {
        float width=32.f+index*47%165;
        float start=12.f+index*197%900;
        float level=405.f+index*57%137;
        ink->drawTriangle({start,level},{start+width,level+6},{start+width*.63f,level+11},
                          tint(camping?0xc6e4ff:0xffccaa,.17f));
    }
    ink->drawSolidRect({0,0},{1100,306},tint(horizon));
    for(int index=0;index<8;++index) {
        peak(ink,{index*168.f,370.f+index*93%121},276,
             camping?0x476588:0x92617b,camping?0x32466b:0x694966,camping?0xa7bcd5:0xffbc9c);
    }
    for(int index=0;index<10;++index)
        peak(ink,{index*127.f,277.f+index*79%115},230,0x384669,0x293756,0x72748b);
    ink->drawSolidRect({0,0},{1100,226},tint(0x243650));
    for(int index=0;index<84;++index) {
        float along=index*13.5f;
        float level=218+49*std::cos(along*.01f)+23*std::sin(along*.018f);
        ink->drawSolidRect({along,0},{along+14,level+15},tint(0x192d46));
        pine(ink,{along,level},44.f+index*77%73,0x192d46,0x203a51);
    }
    for(int index=0;index<43;++index)
        pine(ink,{26.f*index,45},75.f+index*49%123,0x0e192d,0x13233b);
}

inline void spireTower(DrawNode* ink,float center,float base,float height,float wide) {
    const float roof=base+height*.69f;
    ink->drawSolidRect({center-wide,base},{center+wide,roof},tint(0x171934));
    ink->drawSolidRect({center-wide,base},{center-.3f*wide,roof},tint(0x51324b));
    ink->drawTriangle({center-wide*1.25f,roof},{center+wide*1.25f,roof},{center,base+height},tint(0x17172e));
    ink->drawTriangle({center-wide*1.25f,roof},{center-.4f*wide,roof},{center,base+height},tint(0x943f50));
    ink->drawSegment({center-wide,roof},{center+wide,roof},1.6f,tint(0xffb368));
    for(float level=roof-16;level>base;level-=24)
        ink->drawSolidRect({center-2,level},{center+2,level+9},tint(0xffb158));
}

inline Vec2 landmark(int row,int lane) {
    const Vec2 points[][3]={
        {{124,153},{98,325},{146,490}},
        {{308,179},{330,346},{302,525}},
        {{521,159},{503,314},{545,478}},
        {{724,184},{742,353},{710,522}},
        {{0,0},{952,363},{0,0}}
    };
    return points[row][lane];
}

inline void road(DrawNode* ink,Vec2 first,Vec2 last,bool crossed,bool next) {
    const auto color=tint(crossed?0x70ffe4:next?0xffda7e:0xffedc0,next||crossed?1.f:.73f);
    const float radius=next||crossed?3.6f:2.45f;
    const int steps=static_cast<int>(first.distance(last)/13.f);
    for(int step=1;step<steps;++step) {
        float progress=float(step)/steps;
        Vec2 dot=first.lerp(last,progress);
        dot.y-=16*std::sin(progress*3.141593f);
        ink->drawDot(dot,radius+1.7f,tint(0x130e25,.62f));
        ink->drawDot(dot,radius,color);
    }
}

inline void emblem(DrawNode* ink, Campaign::Node kind,unsigned color) {
    if(kind==Campaign::Rest) {
        ink->drawTriangle({-16,-6},{0,-14},{5,20},tint(0xff8b44));
        ink->drawTriangle({-5,-11},{14,-7},{10,9},tint(0xffb146));
        gem(ink,{0,-4},11,0xffea90);
        ink->drawSegment({-15,-12},{15,-16},2,tint(color));
        ink->drawSegment({15,-12},{-15,-16},2,tint(color));
    } else if(kind==Campaign::Boss) {
        shape(ink,color,{{-15,-9},{-21,12},{0,2},{21,12},{15,-9}});
        gem(ink,{0,6},13,color);
        gem(ink,{0,0},6,0x8a3048);
        ink->drawSegment({-14,-14},{14,-14},1.6f,tint(color));
    } else {
        for(float side:{-1.f,1.f}) {
            ink->drawTriangle({side*6,8},{side*21,17},{side*13,1},tint(color));
            if(kind==Campaign::Elite) gem(ink,{side*14,12},9,0xff7157);
        }
        shape(ink,color,{{-13,9},{0,15},{13,9},{12,-6},{0,-16},{-12,-6}});
        for(float side:{-1.f,1.f})
            ink->drawSegment({side*8,2},{side*4,0},2.4f,tint(0x22192a));
        if(kind==Campaign::Elite)gem(ink,{0,13},8,0xff7951);
    }
}

inline MenuItem* hotspot(Node* parent,Vec2 point,Size area,const std::string& name,
                         const std::function<void()>& action) {
    auto item=MenuItem::create([action](Ref*){action();});
    item->setContentSize(area);
    item->setName(name);
    auto menu=Menu::create(item,nullptr);
    menu->setPosition(point);
    parent->addChild(menu,5);
    return item;
}

inline void marker(Node* scene,const Campaign& route,int row,int lane,const std::string& title) {
    auto point=landmark(row,lane);
    auto kind=route.node(row,lane);
    bool here=route.visited(row,lane) && route.positionRow()==row;
    bool visited=route.visited(row,lane);
    bool next=route.available(row,lane);
    unsigned edge=next?0xffda79:visited?0x65e4cf:kind==Campaign::Boss?0xff9474:0xa7b1c5;
    auto ink=brush(scene,point);
    if(kind==Campaign::Boss) {
        shape(ink,0x18192d,{{-90,-23},{-56,65},{40,75},{107,8},{148,-228},{-13,-208}});
        shape(ink,0x332540,{{-90,-23},{-56,65},{-25,47},{-47,-130}});
        spireTower(ink,-63,24,141,14);
        spireTower(ink,48,24,169,18);
        spireTower(ink,-12,35,223,23);
        spireTower(ink,-33,13,115,16);
        spireTower(ink,17,17,105,15);
        shape(ink,0xb44342,{{-12,223},{-12,205},{-66,214}});
        pine(ink,{69,-11},99,0x101b31,0x283048);
    } else {
        shape(ink,0x181e32,{{-59,-18},{-33,4},{23,3},{58,-13},{36,-51},{-14,-69}});
        shape(ink,0x3c3550,{{-59,-18},{-20,-36},{-14,-69}});
        shape(ink,0x413d53,{{28,-29},{58,-13},{36,-51},{20,-60}});
        pine(ink,{-39,-16},49.f+row*4,0x102b38,0x396263);
        pine(ink,{39,-16},42.f+lane*6,0x13263a,0x31505b);
    }
    if(next || here) {
        auto glow=brush(scene,point);
        halo(glow,{},52,edge,.062f);
        glow->drawCircle({},36,0,48,false,tint(edge));
        pulse(glow,.87f,1.12f);
        ink=brush(scene,point);
        if(kind!=Campaign::Boss)gem(ink,{0,49},8,edge);
    }
    ink->drawSolidCircle({},32,0,44,tint(0x091220));
    ink->drawSolidCircle({},30,0,44,tint(edge));
    ink->drawSolidCircle({},next?26.f:28.f,0,44,tint(next?0x57311c:kind==Campaign::Boss?0x521d38:0x1d253c));
    if(visited) {
        ink->drawSegment({-13,0},{-3,-10},3,tint(edge));
        ink->drawSegment({-3,-10},{14,10},3,tint(edge));
    } else emblem(ink,kind,next?0xffedb2:edge);
    const float width=here?58.f:42.f;
    shape(ink,next?0xffd17a:0x101a2c,{{-width,-42},{-width+8,-27},{width-8,-27},
                                      {width,-42},{width-8,-56},{-width+8,-56}});
    caption(scene,here?u8"当前位置":title,20,point+Vec2(0,-41),next?0x281925:edge);
}

inline void heading(Node* scene,const std::string& title,const std::string& subtitle) {
    auto ink=brush(scene,{54,614});
    ink->drawCircle({},23,0,48,false,tint(0xe7b870));
    gem(ink,{},32,0xffd890);
    gem(ink,{},24,0x241f40);
    gem(ink,{},10,0xffe3b3);
    auto name=caption(scene,title,32,{94,616});
    name->setAnchorPoint({0,.5f});
    auto detail=caption(scene,subtitle,20,{94+name->getContentSize().width+20,613},0xffcb8c);
    detail->setAnchorPoint({0,.5f});
    ink->drawSegment({-54,51},{1046,51},1,tint(0xe8b674,.56f));
}

inline void valley(Node* scene,const Campaign& route, int maximum, size_t cards) {
    sky(scene,false);
    heading(scene,u8"灰烬之塔",u8"第 "+std::to_string(route.floor+1)+u8" / 5 层");
    auto ink=brush(scene);
    for(int row=0;row<4;++row)
        for(int from=0;from<3;++from)
            for(int to=0;to<3;++to) {
                if(!route.connected(row,from,to))continue;
                bool walked=route.visited(row,from);
                road(ink,landmark(row,from),landmark(row+1,to),
                     walked && route.visited(row+1,to),walked && route.available(row+1,to));
            }
    ink->drawSolidRect({0,0},{1100,63},tint(0x0c1424));
    ink->drawSegment({0,63},{1100,63},1,tint(0xbe9860));
    gem(ink,{38,31},13,0xf17e77);
    caption(scene,u8"生命  "+std::to_string(route.hp)+" / "+std::to_string(maximum),21,{123,31});
    caption(scene,u8"牌组  "+std::to_string(cards)+u8" 张     胜利  "+std::to_string(route.victories)+u8" 场",20,{351,31},0xc5d3e7);
    caption(scene,u8"点击金色路标前进   →",21,{927,31},0xffd382);
}

inline void tent(DrawNode* ink) {
    shape(ink,0x7d3841,{{722,253},{811,413},{945,388},{1022,247}});
    shape(ink,0xb55443,{{811,413},{945,388},{971,329},{861,324}});
    shape(ink,0xe88148,{{700,251},{811,413},{909,234}});
    shape(ink,0x3b2032,{{726,248},{810,397},{881,239}});
    shape(ink,0x99463a,{{737,248},{807,371},{853,242}});
    shape(ink,0xffb65a,{{737,248},{777,316},{799,244}});
    shape(ink,0x5b2b3e,{{810,397},{881,239},{852,242},{808,313}});
    for(int index=0;index<5;++index){
        float along=index*19.f;
        ink->drawTriangle({831+along,376},{848+along,373},{853+along,355},tint(0xffbe6f));
    }
    ink->drawSegment({805,424},{921,220},3,tint(0x3d2731));
    ink->drawSegment({816,426},{690,228},3,tint(0x733b32));
    ink->drawSegment({810,414},{655,228},1,tint(0xf7a759));
    ink->drawSegment({660,239},{652,219},3,tint(0x47242e));
    ink->drawSegment({735,273},{735,317},1,tint(0x241b29));
    ink->drawSolidRect({725,253},{745,281},tint(0x402335));
    ink->drawSolidRect({728,258},{742,277},tint(0xffdf86));
    halo(ink,{735,267},46,0xffae3e,.06f);
}

inline void flame(Node* scene,Vec2 foot,float height,float bend,unsigned shade,float period) {
    auto fire=brush(scene,foot,2);
    auto at=[=](float along,float up){return Vec2(along*height+bend*up,up*height);};
    shape(fire,shade,{at(-.25f,.24f),at(0,0),at(.26f,.15f),at(.18f,.48f),at(-.08f,.66f)});
    shape(fire,shade,{at(-.08f,.3f),at(.18f,.48f),at(-.04f,1),at(-.09f,.61f)});
    fire->runAction(RepeatForever::create(Sequence::create(
        ScaleTo::create(period,1.12f,.72f),ScaleTo::create(period*.74f,.92f,1.05f),
        ScaleTo::create(period*.8f,1,.9f),ScaleTo::create(period,1,1),nullptr)));
    fire->runAction(RepeatForever::create(Sequence::create(
        RotateTo::create(period*1.3f,6),RotateTo::create(period*1.7f,-7),nullptr)));
}

inline void campfire(Node* scene) {
    auto light=brush(scene,{550,259},1);
    light->setName("firelight");
    halo(light,{},234,0xff6722,.05f);
    halo(light,{0,-52},199,0xff902d,.065f,.27f);
    pulse(light,.31f,1.075f);
    auto ink=brush(scene,{550,223},2);
    for(int index=0;index<12;++index) {
        float angle=index*.5236f;
        Vec2 spot(104*std::cos(angle),25*std::sin(angle)-14);
        ink->drawSolidCircle(spot,20,0,7,1,.72f,tint(0x352135));
        ink->drawSolidCircle(spot+Vec2(0,6),19,0,7,1,.55f,tint(0x965044));
    }
    for(float side:{1.f,-1.f}) {
        Vec2 end(side*65,-16);
        ink->drawSegment({-side*57,12},end,13,tint(0x522534));
        ink->drawDot(end,11,tint(0xd26c39));
        ink->drawDot(end,6,tint(0x873337));
    }
    flame(scene,{518,219},102,-15,0xf65022,.22f);
    flame(scene,{556,215},147,15,0xff6825,.19f);
    flame(scene,{589,220},86,8,0xff8b27,.27f);
    flame(scene,{548,215},115,-11,0xffb12c,.17f);
    flame(scene,{569,217},80,6,0xffda55,.225f);
    flame(scene,{540,215},64,8,0xfff4a3,.24f);
    for(int index=0;index<34;++index) {
        Vec2 start(513.f+index*17%78,254.f+index*7%46);
        auto spark=brush(scene,start,3);
        gem(spark,{},2.f+index%4,index%2?0xffad38:0xffeea1);
        float duration=1.3f+index*.037f;
        spark->runAction(RepeatForever::create(Sequence::create(
            DelayTime::create(index*.065f),
            Spawn::create(MoveBy::create(duration,{-51.f+index*23%127,103.f+index*13%115}),
                          ScaleTo::create(duration,.05f),nullptr),
            Place::create(start),ScaleTo::create(.01f,1),nullptr)));
    }
}

inline void campsite(Node* scene,TowerRole role,int current,int maximum,int heal) {
    sky(scene,true);
    heading(scene,u8"松林营火",u8"休整一晚，明日再出发");
    auto ink=brush(scene);
    for(int index=0;index<10;++index) {
        float side=index%2?1.f:-1.f;
        pine(ink,{550+side*(544-index*26),195},444.f-index*29,0x0d1c30,0x193246);
    }
    shape(ink,0x171729,{{0,0},{0,280},{550,238},{1100,270},{1100,0}});
    halo(ink,{548,221},510,0x9c4839,.091f,.23f);
    for(int index=0;index<100;++index) {
        Vec2 base(index*247%1087+5.f,117.f+index*41%119);
        ink->drawSegment(base,base+Vec2(3.f+index%13,2),1.3f,tint(0xee8050,.22f));
    }
    tent(ink);
    for(int index=0;index<2;++index){
        Vec2 end(345.f+index*9,217.f+index*25);
        ink->drawSegment({133,end.y+4},end,19,tint(0x392030));
        ink->drawSegment({136,end.y+12},end+Vec2(0,12),3,tint(0x8b4541));
        ink->drawDot(end,18,tint(0xbc6243));
        ink->drawDot(end,12,tint(0x703436));
    }
    for(int index=0;index<14;++index)
        pine(ink,{index%2?1090.f-index*12:12.f+index*12,70},
             230.f-index*13,0x0b1220,0x112031);
    battle::actor(scene,role==TowerRole::Alchemist?battle::Look::Herbalist:battle::Look::Knight,
                  battle::Motion::Rest,false);
    auto hero=scene->getChildByName("hero");
    hero->setPosition(309,210);
    hero->setScale(1.16f);
    hero->runAction(RepeatForever::create(Sequence::create(
        EaseSineInOut::create(RotateTo::create(1.8f,6)),
        EaseSineInOut::create(RotateTo::create(1.8f,1)),nullptr)));
    campfire(scene);
    auto bar=brush(scene,{550,79},2);
    shape(bar,0xffd280,{{-161,0},{-139,32},{139,32},{161,0},{139,-32},{-139,-32}});
    shape(bar,0x743926,{{-156,0},{-137,29},{137,29},{156,0},{137,-29},{-137,-29}});
    gem(bar,{-130,0},8,0xffcf78);
    gem(bar,{130,0},8,0xffcf78);
    caption(scene,u8"生命  "+std::to_string(current)+" / "+std::to_string(maximum),22,{550,151})->setName("health");
    bar->drawSolidRect({-128,45},{128,53},tint(0x472e3e));
    float fill=-128+256.f*current/maximum;
    bar->drawSolidRect({-128,45},{fill,53},tint(0x54ccac));
    if(heal>0) {
        bar->drawSolidRect({fill,45},{fill+256.f*heal/maximum,53},tint(0xffcc77));
        auto recovery=brush(scene,{550+fill,124},2);
        recovery->setName("recovery");
        recovery->drawSolidRect({0,0},{256.f*heal/maximum,8},tint(0x54ccac));
        recovery->setScaleX(0);
    }
    auto prompt=caption(scene,heal>0?u8"休息  ·  恢复 "+std::to_string(heal)+u8" 生命":u8"满血  ·  继续前进",23,{550,79});
    prompt->setName("restCaption");
}
}
