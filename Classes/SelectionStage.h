#pragma once
#include "AdventureStage.h"

namespace selection {
using namespace cocos2d;
using battle::tint;
using battle::shape;
using battle::gem;
using trail::brush;
using trail::caption;

inline void hall(Node* scene) {
    auto sky = brush(scene);
    for (int step = 0; step < 175; ++step) {
        const float glow = std::pow(std::sin(3.14159f * step / 175), 3.f);
        sky->drawSolidRect({0, 4.f * step}, {1100, 4.f * step + 4},
                           {.045f + .36f * glow, .065f + .18f * glow, .15f + .23f * glow, 1});
    }
    for (int index = 1; index < 223; ++index) {
        const Vec2 point(7.f + index * 321 % 1085, 289.f + index * index * 53 % 405);
        if (point.y > 594 && std::abs(point.x - 550) < 242) {
            continue;
        }
        sky->drawDot(point, .62f + index % 5 * .29f, tint(0xffe4ba, .5f + index % 4 * .14f));
        if (index % 11 == 0) {
            gem(sky, point, 5, 0xffe7c4);
        }
    }
    trail::halo(sky, {550, 481}, 129, 0xffae68, .043f);
    sky->drawSolidCircle({550, 481}, 44, 0, 64, tint(0xffe0a6));
    for (int index = 0; index < 15; ++index) {
        const float base = 74.f * index;
        const float height = 373.f + index * 53 % 85;
        sky->drawTriangle({base, height}, {base + 163, height + 6}, {base + 42, height + 10},
                          tint(0xffc799, .29f));
    }
    for (int index = 0; index < 9; ++index) {
        trail::peak(sky, {index * 141.f, 305.f + index * 63 % 110}, 242, 0x5a475e, 0x383553,
                    0xbf8285);
    }
    sky->drawSolidRect({0, 0}, {1100, 225}, tint(0x16182d));
    trail::spireTower(sky, 549, 252, 222, 17);
    trail::spireTower(sky, 516, 254, 145, 12);
    trail::spireTower(sky, 579, 255, 160, 13);
    trail::spireTower(sky, 540, 255, 99, 14);
    shape(sky, 0x11172c, {{418, 145}, {486, 279}, {554, 306}, {627, 272}, {692, 159}});
    for (int index = 0; index < 54; ++index) {
        const float along = 21.f * index;
        const float height = 48.f + index * 43 % 165 + std::abs(550 - along) * .19f;
        trail::pine(sky, {along, 24}, height, 0x0b1327, 0x131d35);
    }
    sky->drawSolidRect({0, 0}, {1100, 78}, tint(0x0b1222));
    for (float side : {-1.f, 1.f}) {
        sky->drawSegment({550 + side * 132, 643}, {550 + side * 253, 643}, 1, tint(0xdcaf70));
        gem(sky, {550 + side * 121, 643}, 10, 0xfad196);
        gem(sky, {550 + side * 259, 643}, 4, 0xdba970);
        sky->drawSegment({550 + side * 63, 39}, {550 + side * 113, 39}, 1, tint(0x8c775d));
    }
    caption(scene, u8"选择角色", 42, {550, 645});
}

inline void frame(DrawNode* ink, float width, float bottom, unsigned shade) {
    const float shoulder = 416;
    shape(ink, shade,
          {{-width, bottom + 22},
           {-width + 22, bottom},
           {width - 22, bottom},
           {width, bottom + 22},
           {width, shoulder},
           {-width, shoulder}});
    for (int slice = 0; slice < 60; ++slice) {
        const auto arc = [=](int step) {
            const float angle = 3.14159f * step / 60;
            return Vec2(width * std::cos(angle), shoulder + (width - 18) * std::sin(angle));
        };
        ink->drawTriangle({0, shoulder}, arc(slice), arc(slice + 1), tint(shade));
    }
}

inline void coil(DrawNode* ink, Vec2 at) {
    auto mark = brush(ink, at);
    mark->drawSolidCircle({},12,0,32,tint(0x17162f));
    for (float r : {8.f,11.f})
        mark->drawCircle({},r,0,28,false,tint(0xffbe73));
    shape(mark,0x79fff1,{{3,10},{-6,-1},{2,-1}});
    shape(mark,0x79fff1,{{-3,-10},{6,1},{-2,1}});
}
inline void relic(DrawNode* ink, Vec2 at, bool mage) {
    auto mark = brush(ink, at);
    if (mage) {
        mark->drawSolidRect({-4, 3}, {4, 10}, tint(0xade6c5));
        mark->drawDot({0, -3}, 9, tint(0x97ffb3));
        mark->drawDot({0, -2}, 7, tint(0x215558));
        mark->drawTriangle({-6, -2}, {6, 0}, {0, -10}, tint(0x91ff78));
        mark->drawSegment({-4, 10}, {4, 10}, 2, tint(0xf1bf70));
    } else {
        shape(mark, 0xffd584, {{-10, 7}, {0, 11}, {10, 7}, {8, -5}, {0, -12}, {-8, -5}});
        shape(mark, 0x1b476e, {{-7, 5}, {0, 8}, {7, 5}, {5, -3}, {0, -8}, {-5, -3}});
        gem(mark, {}, 5, 0xa6eaff);
    }
}

inline void ribbon(DrawNode* ink, float halfWidth, float halfHeight, unsigned fill) {
    shape(ink, fill,
          {{-halfWidth, 0},
           {-halfWidth + 14, -halfHeight},
           {halfWidth - 14, -halfHeight},
           {halfWidth, 0},
           {halfWidth - 14, halfHeight},
           {-halfWidth + 14, halfHeight}});
}

inline void hover(Node* scene, MenuItem* area, Node* visual, Node* glow) {
    auto listener = EventListenerMouse::create();
    glow->setVisible(false);
    listener->onMouseMove = [=](EventMouse* event) {
        const Vec2 local = area->convertToNodeSpace(event->getLocation());
        // 先转成按钮局部坐标，避免窗口缩放后悬停区域与画面错位。
        const bool inside = Rect(Vec2::ZERO, area->getContentSize()).containsPoint(local);
        if (inside == glow->isVisible()) {
            return;
        }
        glow->setVisible(inside);
        visual->stopActionByTag(870);
        auto scale = EaseSineOut::create(ScaleTo::create(.16f, inside ? 1.045f : 1.f));
        scale->setTag(870);
        visual->runAction(scale);
    };
    scene->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, area);
}

inline void portal(Node* scene, TowerRole role, const std::function<void()>& choose) {
    const bool mage = role == TowerRole::Alchemist;
    const bool bot = role == TowerRole::FaultBot;
    // 在 1100 × 700 的场景内按相同比例缩放三张卡框和点击区域。
    const float scale = .9f;
    const float bottom = 27.f;
    const float center = bot ? 550.f : mage ? 906.f : 194.f;
    const unsigned edge = bot ? 0xc6adff : mage ? 0x83edbd : 0x87d8ff;
    const unsigned middle = bot ? 0x503c78 : mage ? 0x133c37 : 0x1f3960;
    auto base = brush(scene,{center,bottom});
    base->setScale(scale);
    frame(base, 190, 74, 0x0b1021);
    frame(base, 186, 78, 0xd6a864);
    frame(base, 184, 80, 0x14192b);
    frame(base, 177, 87, middle);
    frame(base,175,89,bot ? 0x211c40 : mage ? 0x0c262b : 0x112542);
    const Vec2 focus(0, 421);
    trail::halo(base, focus, 154, edge, .032f);
    auto ring = brush(base, focus);
    for (float radius : {119.f, 134.f}) {
        ring->drawCircle({}, radius, 0, 88, false, tint(edge, .6f));
    }
    for (int index = 0; index < 36; ++index) {
        const float angle = index * .174533f;
        const Vec2 unit(std::cos(angle), std::sin(angle));
        ring->drawSegment(unit * 127, unit * 133, 1, tint(edge, .48f));
        if (index % 6 == 0) {
            gem(ring, unit * 126, 7, edge);
        }
    }
    ring->runAction(
        RepeatForever::create(RotateBy::create(mage ? 42.f : 53.f, mage ? 360.f : -360.f)));
    for (int index = 0; index < 22; ++index) {
        const Vec2 point((index % 2 ? 1.f : -1.f) * (68 + index * 41 % 90),
                         330.f + index * 43 % 140);
        auto star = brush(base, point);
        gem(star, {}, index % 3 == 0 ? 4.5f : 2.5f, edge);
        trail::pulse(star, .54f + index * .045f, .24f);
    }
    auto floor = brush(base, {0, 313});
    floor->drawSolidCircle({}, 130, 0, 56, 1, .16f, tint(0x0a1122));
    for (float radius : {113.f, 126.f}) {
        floor->drawCircle({}, radius, 0, 64, false, 1, .16f, tint(edge, .6f));
    }
    trail::halo(floor, {}, 98, edge, .042f, .15f);
    auto portrait = Node::create();
    portrait->setPosition(0,316);
    base->addChild(portrait,1);
    battle::actor(portrait,battle::heroLook(role),battle::Motion::Idle,false);
    auto actor = portrait->getChildByName("hero");
    actor->setPosition(0, 0);
    actor->setScale(mage ? -1.44f : 1.44f, 1.44f);
    auto gleam = brush(base, focus);
    gleam->drawCircle({}, 142, 0, 90, false, tint(0xffdfa4));
    trail::halo(gleam, {}, 156, edge, .025f);
    for (float side : {-1.f, 1.f}) {
        gem(base, {side * 180, 330}, 17, 0xe5be7d);
        gem(base, {side * 180, 330}, 10, middle);
        base->drawSegment({side * 114, 264}, {side * 154, 264}, 1, tint(edge, .6f));
    }
    gem(base, {0, 579}, 16, 0xffda96);
    gem(base, {0, 579}, 10, middle);
    gem(base, {0, 579}, 5, edge);
    caption(base,towerRoleName(role),bot ? 26 : 33,{-44,265},0xfff0ce);
    auto heart = brush(base, {38, 265});
    heart->drawDot({-5, 4}, 6, tint(0xff827b));
    heart->drawDot({5, 4}, 6, tint(0xff827b));
    heart->drawTriangle({-11, 4}, {11, 4}, {0, -11}, tint(0xff827b));
    caption(base, std::to_string(towerLoadout(role).maxHp), 24, {74, 265}, 0xffb8aa);
    const char* skill = bot ? u8"过载 · 攻击时消耗 5 格挡，伤害 +8" :
        mage ? u8"攻击消耗 3 层毒，额外造成 6 点伤害" : u8"回合开始时，最多保留 8 点格挡";
    const char* item = bot ? u8"回流线圈 · 格挡牌额外 +2 格挡" :
        mage ? u8"淬毒瓶 · 毒牌额外施加 2 层毒" : u8"守护徽章 · 开战获得 8 点格挡";
    caption(base,skill,19,{0,220},0xe4edf6);
    auto perk = caption(base,item,18,{13,183},0xffd89b);
    const Vec2 icon(-perk->getContentSize().width*.5f-7,183);
    if (bot) coil(base,icon);
    else relic(base,icon,mage);
    auto action = brush(base, {0, 126});
    ribbon(action, 123, 24, edge);
    ribbon(action,120,21,bot ? 0x624197 : mage ? 0x20654d : 0x265585);
    for (float side : {-1.f, 1.f})gem(action, {side * 93, 0}, 6, edge);
    caption(action, u8"启  程", 23, {}, 0xffffff);
    auto area = trail::hotspot(scene, {center,bottom+scale*326}, {376*scale,500*scale},
        bot ? "fault-bot" : mage ? "alchemist" : "guardian", choose);
    hover(scene, area, portrait, gleam);
}
}
