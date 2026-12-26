#pragma once
#include "cocos2d.h"
#include "UIFont.h"
#include "TowerRoles.h"
#include <initializer_list>

namespace battle {
using namespace cocos2d;
enum class Motion { Idle, Strike, Venom, Guard, Hurt, Fall, Rest };
enum class Look { Knight, Herbalist, Warden, Sentry, Elite, Monarch, FaultBot };

inline Look heroLook(TowerRole role) {
    switch (role) {
    case TowerRole::Alchemist: return Look::Herbalist;
    case TowerRole::FaultBot: return Look::FaultBot;
    default: return Look::Knight;
    }
}

inline Color4F tint(unsigned rgb, float alpha = 1) {
    return Color4F(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f,
                   alpha);
}

inline void shape(DrawNode* ink, unsigned color, std::initializer_list<Vec2> vertices) {
    ink->drawSolidPoly(vertices.begin(), static_cast<unsigned>(vertices.size()), tint(color));
}

inline void gem(DrawNode* ink, Vec2 center, float radius, unsigned color) {
    shape(ink, color,
          {center + Vec2(0, radius), center + Vec2(radius * .62f, 0), center - Vec2(0, radius),
           center - Vec2(radius * .62f, 0)});
}

inline void backdrop(Node* parent) {
    auto ink = DrawNode::create();
    parent->addChild(ink);
    ink->drawSolidRect({0, 302}, {1100, 616}, tint(0x192334));
    for (float center : {230.f, 865.f}) {
        for (int ring = 0; ring < 5; ++ring) {
            ink->drawSolidCircle({center, 463}, 145.f - ring * 19, 0, 60,
                                 tint(center < 550 ? 0x70d6ed : 0xe88162, .045f));
        }
        for (float radius : {107.f, 114.f}) {
            ink->drawCircle({center, 463}, radius, 0, 64, false, tint(0xc5ab7e, .4f));
        }
        for (float side : {-1.f, 1.f}) {
            const float pillar = center + side * 167;
            ink->drawSolidRect({pillar - 12, 346}, {pillar + 12, 615}, tint(0x121c2b));
            ink->drawSegment({pillar, 363}, {pillar, 600}, 1, tint(0x374358));
            gem(ink, {pillar, 486}, 8, 0xc5ab7e);
        }
        ink->drawSolidCircle({center, 399}, 90, 0, 50, 1, .13f, tint(0x090f19, .8f));
    }
    ink->drawSolidRect({0, 302}, {1100, 346}, tint(0x101725));
    ink->drawSegment({0, 301}, {1100, 301}, 1, tint(0x786145));
    for (int index = 0; index < 55; ++index) {
        const Vec2 pos(16.f + (index * 137) % 1060, 354.f + (index * 79) % 244);
        ink->drawDot(pos, index % 4 ? 1.f : 2.f, tint(0xffd194, .38f));
    }
}

inline void drawFaultBot(DrawNode* body, DrawNode* head, DrawNode* arm, Motion motion) {
    const unsigned dark = 0x16142e, shell = 0xa699e7, rim = 0xffbe73;
    const unsigned glow = motion == Motion::Fall ? 0x695c80 : 0x79fff1;
    const bool rest = motion == Motion::Rest;

    // 分节腿、铜色足垫和背部散热片。
    for (float side : {-1.f, 1.f}) {
        const float x = 18 * side;
        body->drawSegment({x,44},{x,10},8,tint(dark));
        body->drawSegment({x,25},{x,15},10,tint(shell));
        body->drawSegment({x-8,6},{x+13,6},6,tint(rim));
        shape(body,0x625291,{{side*24,84},{side*48,95},{side*42,60},{side*23,51}});
        body->drawSegment({side*30,79},{side*42,86},2,tint(glow));
    }
    shape(body,dark,{{-33,85},{-19,98},{22,98},{34,79},{23,33},{-23,33}});
    shape(body,shell,{{-30,83},{-16,94},{19,94},{30,81},{18,42},{-18,42}});
    body->drawSolidCircle({0,68},21,0,36,tint(dark));
    body->drawCircle({0,68},18,0,32,false,tint(rim));
    auto core = DrawNode::create();
    body->addChild(core);
    core->setPosition(0,68);
    gem(core,{},15,glow);
    gem(core,{},7,0xffffff);
    if (motion != Motion::Fall) {
        core->runAction(RepeatForever::create(Sequence::create(
            ScaleTo::create(.55f,.68f),ScaleTo::create(.55f,1),nullptr)));
    }

    // 折弯天线、破损的左眼和右侧光学镜头。
    head->drawSegment({-12,31},{-28,47},2,tint(rim));
    head->drawSegment({-28,47},{-19,54},2,tint(rim));
    head->drawDot({-19,54},5,tint(glow));
    shape(head,shell,{{-37,30},{-27,40},{29,40},{39,30},{39,-3},{28,-13},{-27,-13},{-37,-3}});
    head->drawSegment({-20,14},{24,14},14,tint(dark));
    for (float sign : {-1.f,1.f})
        head->drawSegment({-15,14+sign*5},{-5,14-sign*5},2,tint(0xff826f));
    if (rest) head->drawSegment({13,12},{27,12},2,tint(glow));
    else {
        head->drawDot({20,14},9,tint(glow));
        head->drawDot({22,15},4,tint(dark));
    }
    for (float x : {-6.f,0.f,6.f})
        head->drawSegment({x,-4},{x,-8},1,tint(dark));

    // 机械夹爪沿用战斗层的手臂旋转和格挡动作。
    arm->drawSegment({0,0},{25,-18},9,tint(dark));
    arm->drawDot({},10,tint(rim));
    arm->drawDot({},6,tint(dark));
    arm->drawDot({25,-18},12,tint(shell));
    for (float side : {-1.f,1.f}) {
        arm->drawSegment({27,-18},{40,-18+side*12},4,tint(rim));
        arm->drawSegment({40,-18+side*12},{50,-18+side*7},3,tint(rim));
    }
    arm->drawDot({38,-18},5,tint(glow));
    if (rest) {
        arm->setRotation(26);
        head->setRotation(12);
    }
}
inline void actor(Node* parent, Look look, Motion motion, bool facingLeft) {
    auto root = Node::create();
    root->setPosition(facingLeft ? 865.f : 230.f, 399);
    root->setScaleX(facingLeft ? -1.f : 1.f);
    root->setName(facingLeft ? "enemy" : "hero");
    parent->addChild(root, 1);
    auto body = DrawNode::create();
    root->addChild(body);
    const bool mage = look == Look::Herbalist;
    const bool crown = look == Look::Monarch || look == Look::Elite;
    const unsigned dark = 0x101424, gold = 0xf0c584;
    const unsigned cape = mage ? 0x265761 : facingLeft ? 0x7e3045 : 0x23436c;
    unsigned trim = mage ? 0x59e3ae : facingLeft ? 0xfe805a : 0x7ed7f6;
    const unsigned plate = mage ? 0x3f8482 : facingLeft ? 0x964756 : 0x40769a;
    unsigned light = mage ? 0xafffd7 : facingLeft ? 0xffdb98 : 0xd3efff;
    auto head = DrawNode::create();
    auto arm = DrawNode::create();
    body->addChild(head);
    body->addChild(arm);
    head->setPosition(3, 102);
    arm->setPosition(26,75);
    if (look == Look::FaultBot) {
        trim = 0x79fff1;
        light = 0xd6c2ff;
        drawFaultBot(body, head, arm, motion);
    } else {
        shape(body,cape,{{-14,104},{-58,75},{-85,11},{-17,26},{15,77}});
        shape(body,plate,{{-15,106},{-58,75},{-85,11},{-46,62}});
        if (motion==Motion::Rest) {
            for(float knee : {46.f,21.f}) {
                body->drawSegment({0,40},{knee,37},12,tint(dark));
                body->drawSegment({knee,37},{knee+7,4},10,tint(dark));
                body->drawSegment({knee+6,5},{knee+19,5},7,tint(dark));
                body->drawSegment({knee,31},{knee+4,15},9,tint(plate));
                body->drawSegment({knee-6,24},{knee+10,27},1.6f,tint(gold));
            }
        } else for(float foot : {-22.f,18.f}) {
            shape(body,dark,{{foot-9,48},{foot+12,48},{foot+18,1},{foot-16,1}});
            shape(body,plate,{{foot-12,25},{foot+10,31},{foot+11,11},{foot-12,9}});
            body->drawSegment({foot-11,24},{foot+10,29},1.5f,tint(gold));
        }
        shape(body,dark,{{-36,91},{2,110},{33,91},{44,26},{-44,22}});
        shape(body,plate,{{-36,93},{-6,99},{25,89},{12,54},{-24,54}});
        shape(body,cape,{{-23,54},{15,54},{39,17},{-44,29}});
        shape(body,gold,{{-26,55},{18,55},{20,50},{-28,49}});
        gem(body,{1,74},14,gold);
        gem(body,{1,74},9,trim);
        if (mage) {
            shape(head,plate,{{-37,-8},{-34,29},{-9,58},{25,34},{36,-5}});
            shape(head,trim,{{-34,29},{-9,58},{25,34},{-9,49}});
        } else {
            if (!facingLeft) {
                shape(head,trim,{{-7,36},{-23,56},{-61,55},{-44,41}});
                shape(head,cape,{{-61,55},{-44,41},{-73,25}});
            }
            shape(head,plate,{{-31,-2},{-30,32},{-3,48},{29,35},{34,-2}});
            shape(head,light,{{-30,32},{-3,48},{29,35},{-4,41}});
            if(facingLeft) {
                for(float side : {-1.f,1.f})
                    shape(head,crown?gold:trim,{{side*17,32},{side*45,57},{side*36,24},{side*21,14}});
                if(crown) gem(head,{0,43},19,look==Look::Monarch?gold:trim);
            }
        }
        shape(head,dark,{{-19,23},{9,30},{32,22},{28,-5},{6,-17},{-16,-4}});
        for(float eye : {1.f,21.f}) head->drawSegment({eye,12},{eye+4,11},2.7f,tint(light));
        shape(head,cape,{{-32,4},{7,-5},{31,0},{14,-20},{-21,-15}});
        head->drawSegment({-30,4},{7,-5},1.6f,tint(trim));
        arm->drawSegment({-3,5},{24,-10},10,tint(dark));
        if (motion==Motion::Rest) {
            arm->drawSegment({24,-10},{48,0},8,tint(plate));
            arm->drawDot({51,1},8,tint(gold));
            arm->runAction(RepeatForever::create(Sequence::create(
                RotateTo::create(1.1f,-8),RotateTo::create(1.2f,4),nullptr)));
            head->runAction(RepeatForever::create(Sequence::create(
                RotateTo::create(1.4f,12),RotateTo::create(1.7f,0),nullptr)));
        } else if (mage || look==Look::Monarch) {
            arm->drawSegment({18,-58},{33,36},3,tint(gold));
            arm->drawCircle({34,44},15,0,18,false,tint(gold));
            gem(arm,{34,44},12,trim);
        } else if (look==Look::Sentry || !facingLeft) {
            shape(arm,gold,{{-5,8},{23,21},{52,8},{45,-25},{23,-42},{0,-26}});
            shape(arm,cape,{{0,5},{23,16},{47,5},{40,-23},{23,-36},{5,-24}});
            gem(arm,{23,-8},18,trim);
            gem(arm,{23,-8},10,light);
        } else {
            arm->drawSolidCircle({25,-7},18,0,8,tint(plate));
            gem(arm,{25,-7},13,light);
            for(float offset : {-15.f,-3.f,9.f}) shape(arm,gold,{{37,offset},{61,offset+9},{38,offset-6}});
        }
    }
    if (motion == Motion::Fall) {
        body->runAction(Sequence::create(
            DelayTime::create(.12f),
            Spawn::create(RotateTo::create(.3f, -63), ScaleTo::create(.3f, .69f), nullptr),
            nullptr));
        return;
    }
    // 敌我使用不同的呼吸周期，避免双方动作完全同步。
    const float period = facingLeft ? .97f : .79f;
    head->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(MoveBy::create(period, {0, 4})),
                         EaseSineInOut::create(MoveBy::create(period, {0, -4})), nullptr)));
    body->runAction(RepeatForever::create(
        Sequence::create(ScaleTo::create(period, 1, 1.025f), ScaleTo::create(period, 1), nullptr)));
    if (motion == Motion::Strike || motion == Motion::Venom) {
        body->runAction(
            Sequence::create(MoveBy::create(.06f, {-9, 0}), MoveBy::create(.09f, {67, 5}),
                             EaseSineOut::create(MoveBy::create(.22f, {-58, -5})), nullptr));
        arm->runAction(Sequence::create(RotateTo::create(.06f, -29), RotateTo::create(.09f, 34),
                                        RotateTo::create(.22f, 0), nullptr));
        auto flare = DrawNode::create();
        root->addChild(flare, 3);
        flare->setPosition(61, 87);
        unsigned hue = motion == Motion::Venom ? 0x95fdb0 : trim;
        for (int index = 0; index < 6; ++index) {
            flare->drawDot({-12.f * index, 0}, 10.f - 1.4f * index, tint(hue, .85f));
        }
        flare->runAction(
            Sequence::create(MoveBy::create(.16f, {551, 0}), RemoveSelf::create(), nullptr));
    } else if (motion == Motion::Hurt) {
        body->runAction(Sequence::create(DelayTime::create(.14f), MoveBy::create(.06f, {-18, 3}),
                                         MoveBy::create(.14f, {18, -3}), nullptr));
    } else if (motion == Motion::Guard) {
        auto ring = DrawNode::create();
        ring->setPosition(0, 80);
        root->addChild(ring, 2);
        ring->drawSolidCircle(Vec2::ZERO, 86, 0, 32, tint(trim, .19f));
        ring->drawCircle(Vec2::ZERO, 86, 0, 32, false, tint(light));
        ring->setScale(.35f);
        ring->runAction(Sequence::create(ScaleTo::create(.16f, 1.12f), ScaleTo::create(.17f, 1),
                                         RemoveSelf::create(), nullptr));
        arm->runAction(Sequence::create(MoveBy::create(.11f, {14, 11}),
                                        MoveBy::create(.21f, {-14, -11}), nullptr));
    }
}

inline Node* cardFace(const spire::CardDefinition& card, bool affordable) {
    auto face = Node::create();
    face->setContentSize({170, 166});
    face->setAnchorPoint({.5f, .5f});
    auto ink = DrawNode::create();
    face->addChild(ink);
    const unsigned accent = card.poison ? 0x8ee1ac : card.damage ? 0xffa378 : 0x8dd6fc;
    const unsigned fill = card.poison ? 0x1e453e : card.damage ? 0x582e39 : 0x203d5a;
    shape(ink, affordable ? accent : 0x646779,
          {{0, 8}, {8, 0}, {162, 0}, {170, 8}, {170, 158}, {162, 166}, {8, 166}, {0, 158}});
    shape(ink, affordable ? fill : 0x272936,
          {{2, 9}, {9, 2}, {161, 2}, {168, 9}, {168, 157}, {161, 164}, {9, 164}, {2, 157}});
    ink->drawSolidCircle({22, 144}, 16, 0, 24, tint(0x101828));
    ink->drawCircle({85, 87}, 29, 0, 32, false, tint(accent, .6f));
    if (card.poison) {
        shape(ink, accent, {{85, 110}, {99, 86}, {94, 73}, {76, 73}, {71, 86}});
        ink->drawDot({80, 82}, 3, tint(fill));
    } else if (card.damage) {
        shape(ink, accent, {{65, 67}, {79, 94}, {105, 108}, {90, 81}});
        ink->drawSegment({69, 98}, {97, 70}, 2, tint(accent));
    } else {
        shape(ink, accent, {{68, 99}, {85, 106}, {102, 99}, {99, 80}, {85, 67}, {71, 80}});
        gem(ink, {85, 88}, 11, fill);
    }
    const auto label = [face](const std::string& str, Vec2 at, int size) {
        auto line = Label::createWithSystemFont(str, uiFontName(), static_cast<float>(size));
        line->setPosition(at);
        face->addChild(line, 1);
    };
    label(std::to_string(card.energyCost), {22, 144}, 21);
    label(card.name, {92, 140}, 22);
    std::string effect;
    if (card.damage) {
        effect = u8"伤害 " + std::to_string(card.damage);
    }
    if (card.block) {
        effect += u8" 格挡 " + std::to_string(card.block);
    }
    if (card.poison) {
        effect += u8" 中毒 " + std::to_string(card.poison);
    }
    label(effect, {85, 30}, effect.size() > 15 ? 17 : 21);
    return face;
}
}
