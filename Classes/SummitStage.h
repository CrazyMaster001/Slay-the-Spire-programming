#pragma once
#include "SelectionStage.h"
#include "RunState.h"

namespace summit {
using namespace cocos2d;
using battle::gem;
using battle::shape;
using battle::tint;
using trail::brush;
using trail::caption;

inline void action(Node* scene, Vec2 point, const std::string& title, const std::string& key,
                   bool bright, const std::function<void()>& callback) {
    auto ink = brush(scene, point, 4);
    selection::ribbon(ink, 140, 27, bright ? 0xffda90 : 0x97abc4);
    selection::ribbon(ink, 137, 24, bright ? 0x945127 : 0x1e2d49);
    caption(ink, title, 22, {}, bright ? 0xfff1c9 : 0xe1eaf7);
    auto shine = brush(ink);
    for (float side : {-1.f, 1.f}) {
        gem(shine, {side * 106, 0}, 8, 0xffdaa1);
    }
    auto hit = trail::hotspot(scene, point, {280, 54}, key, callback);
    selection::hover(scene, hit, ink, shine);
}

inline void vista(Node* scene, const RunState& state, const std::string& date) {
    const auto& route = state.campaign;
    const bool won = route.complete;
    auto ink = brush(scene);
    const unsigned gold = won ? 0xffdda0 : 0xffb4a5;
    for (int step = 0; step < 130; ++step) {
        const float fade = step / 130.f;
        ink->drawSolidRect(
            {0, 664.f - step * 2}, {1100, 666.f - step * 2},
            won ? Color4F(.16f + .83f * fade, .12f + .48f * fade, .30f + .13f * fade, 1)
                : Color4F(.08f + .39f * fade, .1f + .16f * fade, .21f + .19f * fade, 1));
    }
    trail::halo(ink, {230, 539}, 125, gold, .048f);
    ink->drawSolidCircle({230, 539}, 78, 0, 74, tint(won ? 0xffdd9e : 0x968fac));
    for (int index = 0; index < 10; ++index) {
        const float center = 127.f * index;
        const float height = 479.f + index * 71 % 113;
        trail::peak(ink, {center, height}, 181, won ? 0x875169 : 0x514158, 0x3b3353,
                    won ? 0xffc996 : 0x9f93ae);
    }
    for (int index = 0; index < 42; ++index) {
        trail::pine(ink, {index * 27.f, 367}, 72.f + index * 29 % 88, 0x1a203b, 0x323253);
    }
    shape(ink, 0x13172b, {{0, 405}, {124, 459}, {311, 457}, {456, 406}});
    shape(ink, 0x4e344a, {{36, 418}, {124, 459}, {311, 457}, {228, 444}});
    ink->drawSolidCircle({223, 456}, 104, 0, 48, 1, .076f, tint(0x111525));
    if (won) {
        ink->drawSegment({103, 448}, {103, 622}, 2, tint(0x271e34));
        gem(ink, {103, 622}, 9, 0xffcf74);
        shape(ink, 0xa13243, {{103, 606}, {103, 555}, {61, 544}, {61, 591}});
        shape(ink, 0x70233c, {{62, 591}, {62, 544}, {13, 557}, {38, 575}});
        gem(ink, {83, 576}, 13, 0xfac470);
    }
    auto actor = Node::create();
    actor->setPosition(221, 452);
    scene->addChild(actor, 1);
    battle::actor(actor,battle::heroLook(state.role),
                  won ? battle::Motion::Idle : battle::Motion::Rest,false);
    actor->getChildByName("hero")->setPosition(Vec2::ZERO);
    actor->setScale(1.14f);
    for (int index = 0; index < 32; ++index) {
        const float along = 10.f + index * 127 % 1080;
        auto spark = brush(scene, {along, 426.f + index * 59 % 216}, 1);
        gem(spark, {}, 2.f + index % 4, won ? 0xffda87 : 0xa6aac9);
        trail::pulse(spark, .68f + (index % 10) * .12f, .16f);
    }
    auto plaque = brush(scene, {695, 546}, 2);
    selection::ribbon(plaque, 304, 94, 0xb79266);
    selection::ribbon(plaque, 302, 92, 0x131a30);
    for (float side : {-1.f, 1.f}) {
        plaque->drawSegment({side * 69, 66}, {side * 149, 66}, 1, tint(gold, .6f));
        gem(plaque, {side * 156, 66}, 6, gold);
    }
    caption(plaque, u8"灰 烬 之 塔", 19, {0, 66}, gold);
    caption(plaque, won ? u8"登顶成功" : u8"挑战失败", 48, {0, 17}, gold);
    caption(plaque,
            std::string(towerRoleName(state.role)) + u8"     第 " +
                std::to_string(std::min(Campaign::floors - 1, route.floor) + 1) +
                u8" 层     生命  " + std::to_string(state.hp) + " / " +
                std::to_string(state.loadout().maxHp),
            22, {0, -35}, 0xe6eaf4);
    caption(plaque, date.empty() ? u8"本局结算" : date + u8"  ·  北京时间", 16, {0, -69}, 0xadbcd3);
    ink->drawSolidRect({0, 0}, {1100, 413}, tint(0x10182b));
    ink->drawSolidRect({0, 361}, {1100, 413}, tint(0x19253b));
    ink->drawSegment({0, 413}, {1100, 413}, 1, tint(0xc39864));
    ink->drawSegment({0, 361}, {1100, 361}, 1, tint(0x334560));
}

inline void tab(Node* scene, int index, const std::string& title, bool active,
                const std::function<void()>& open) {
    const auto point = Vec2(290 + index * 260.f, 387);
    auto ink = brush(scene, point);
    if (active) {
        ink->drawSolidRect({-108, -25}, {108, 25}, tint(0x33405b));
        ink->drawSolidRect({-108, -26}, {108, -23}, tint(0xffcc83));
        gem(ink, {-88, 0}, 6, 0xffce8b);
        gem(ink, {88, 0}, 6, 0xffce8b);
    }
    caption(ink, title, 22, {}, active ? 0xffdfaa : 0xc4cfe0);
    trail::hotspot(scene, point, {218, 50}, "tab-" + std::to_string(index), open);
}

inline void routeLine(Node* scene, const Campaign& route) {
    auto ink = brush(scene);
    // 只统计已经完成的层。旧存档缺少的路线显示为未知，不能算成普通战斗。
    int completedByType[4] = {};
    bool hasMissingPath = false;
    for (int row = 0; row < route.floor; ++row) {
        if (route.path[row] < 0) {
            hasMissingPath = true;
        } else {
            ++completedByType[route.node(row, route.path[row])];
        }
    }
    caption(scene, u8"胜利  " + std::to_string(route.victories) + u8" 场", 25, {211, 311});
    caption(scene,
            std::string(hasMissingPath ? u8"已知普通  " : u8"普通  ") +
                std::to_string(completedByType[Campaign::Combat]) + u8"      /      精英  " +
                std::to_string(completedByType[Campaign::Elite]) + u8"      /      首领  " +
                std::to_string(completedByType[Campaign::Boss]),
            21, {702, 311}, 0xe1e6f0);
    ink->drawSegment({93, 275}, {1007, 275}, 1, tint(0x334560));
    for (int row = 0; row < Campaign::floors; ++row) {
        const float center = 174.f + 188 * row;
        const bool reached = row <= route.positionRow();
        const bool fallen = reached && row == route.positionRow() && !route.complete;
        const int lane = route.path[row];
        const bool known = reached && lane >= 0;
        const unsigned tone = fallen ? 0xff947b : reached ? 0xffd28f : 0x7488a4;
        if (row > 0) {
            ink->drawSegment({center - 146, 207}, {center - 42, 207}, 1.5f, tint(tone, .55f));
            gem(ink, {center - 94, 207}, 6, tone);
        }
        auto seal = brush(scene, {center, 207});
        seal->drawSolidCircle({}, 34, 0, 44, tint(tone));
        seal->drawSolidCircle({}, 32, 0, 44, tint(fallen ? 0x542238 : 0x1e2d45));
        const char* name = reached ? u8"未知" : u8"未到达";
        if (known) {
            const auto kind = route.node(row, lane);
            trail::emblem(seal, kind, tone);
            const char* names[] = {u8"战斗", u8"精英", u8"营火", u8"首领"};
            name = names[kind];
        } else {
            caption(seal, reached ? "?" : "-", 22, {}, tone);
        }
        caption(scene, std::to_string(row + 1) + u8" 层  " + name, 20, {center, 150}, tone);
        if (known) {
            caption(scene, u8"路线 " + std::to_string(lane + 1), 16, {center, 122}, 0xadbed6);
        }
    }
}

inline void deckCard(Node* scene, const spire::CardDefinition& card, int count, float center) {
    auto face = battle::cardFace(card, true);
    face->setPosition(center, 238);
    scene->addChild(face, 2);
    auto badge = brush(face, {150, 106}, 2);
    badge->drawDot({}, 17, tint(0x0a1427));
    caption(badge, u8"×" + std::to_string(count), 16, {});
}

inline void relicDisplay(Node* scene, const spire::RelicInfo& info, int index, int count) {
    const float spacing = count < 3 ? 446.f : 339.f;
    auto stand = brush(scene, {550 + (index - (count - 1) * .5f) * spacing, 272});
    unsigned hue = info.id == spire::RelicId::FeedbackCoil ? 0xc6adff :
                   info.id == spire::RelicId::PoisonBottle ? 0x64efac :
                 info.id == spire::RelicId::GuardianBadge ? 0x8ecaff: 0xffbd70;
    trail::halo(stand, {}, 75, hue, .047f);
    stand->drawCircle({}, 57, 0, 48, false, tint(hue, .6f));
    stand->drawSolidCircle({0, -49}, 91, 0, 48, 1, .14f, tint(0x182f48));
    stand->drawCircle({0, -49}, 91, 0, 48, false, 1, .14f, tint(hue, .7f));
    for (float side : {-1.f, 1.f}) {
        gem(stand, {side * 57, 0}, 8, hue);
    }
    auto art = brush(stand);
    if (info.id == spire::RelicId::FeedbackCoil) {
        selection::coil(art,{});
    } else if (info.id == spire::RelicId::FortitudeCharm) {
        gem(art, {}, 13, 0xef9843);
        gem(art, {}, 10, 0xffdc83);
        gem(art, {}, 7, 0xb34225);
        gem(art, {}, 4, 0xffdaa4);
    } else {
        selection::relic(art, {}, info.id == spire::RelicId::PoisonBottle);
    }
    art->setScale(2.8f);
    art->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(MoveBy::create(1, {0, 6})),
                         EaseSineInOut::create(MoveBy::create(1, {0, -6})), nullptr)));
    caption(stand, info.name, 24, {0, -84});
    auto description = caption(stand, info.description, 19, {0, -127}, 0xd8e8fa);
    description->setDimensions(spacing - 14, 56);
    description->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
}
}
