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

// 标签栏的上下边界取自结算图稿，按钮和标题共用垂直中线。
constexpr float kTabsBottom = 361, kTabsTop = 413;
constexpr float kTabY = (kTabsBottom + kTabsTop) / 2;

// 从后到前依次为风景、人物和飘光、结算内容、底部操作。保留原有的层间空位。
constexpr int kActorLayer = 1, kContentLayer = 2, kActionLayer = 4;
constexpr unsigned kDivider = 0x334560;  // 标签栏下沿和路线统计分隔线共用的蓝灰色
inline void action(Node* scene, Vec2 point, const std::string& title, const std::string& key,
                   bool bright, const std::function<void()>& callback) {
    auto ink = brush(scene, point, kActionLayer);
    // 按钮以中心为原点，内外两层同心，热区覆盖整个外框。亮色表示主操作。
    constexpr float kHalfWidth = 140, kHalfHeight = 27, kBorder = 3;
    const unsigned rim = bright ? 0xffda90 : 0x97abc4;
    const unsigned face = bright ? 0x945127 : 0x1e2d49;
    const unsigned text = bright ? 0xfff1c9 : 0xe1eaf7;
    selection::ribbon(ink, kHalfWidth, kHalfHeight, rim);
    selection::ribbon(ink, kHalfWidth - kBorder, kHalfHeight - kBorder, face);
    caption(ink, title, stage::font::control, {}, text);
    auto shine = brush(ink);
    constexpr float kGemInset = 34, kGemRadius = 8;  // 悬停时两端各亮起一颗宝石
    for (float side : {-1.f, 1.f}) {
        gem(shine, {side * (kHalfWidth - kGemInset), 0}, kGemRadius, 0xffdaa1);
    }
    auto hit = trail::hotspot(scene, point, {2 * kHalfWidth, 2 * kHalfHeight}, key, callback);
    selection::hover(scene, hit, ink, shine);
}

inline void vista(Node* scene, const RunState& state, const std::string& date) {
    const auto& route = state.campaign;
    const bool won = route.complete;
    auto ink = brush(scene);
    const unsigned gold = won ? 0xffdda0 : 0xffb4a5;
    // 结算天空向标签栏内多画一小段，保证交界处被遮住。胜利为暖霞，失败为冷夜。
    // 两套渐变分别记录天顶 RGB 和向下的 RGB 增量，按条带上沿取样。
    constexpr float kOverlap = 7;
    constexpr int kSkyBands = (stage::kSkyTop - (kTabsTop - kOverlap)) / stage::kBandHeight;
    constexpr stage::Gradient sunset{.16f, .12f, .30f, .83f, .48f, .13f};
    constexpr stage::Gradient night{.08f, .10f, .21f, .39f, .16f, .19f};
    const auto& sky = won ? sunset : night;
    for (int step = 0; step < kSkyBands; ++step) {
        const float fade = static_cast<float>(step) / kSkyBands;
        const float top = stage::kSkyTop - step * stage::kBandHeight;
        ink->drawSolidRect(
            {0, top - stage::kBandHeight}, {stage::kWidth, top},
            sky.sample(fade));
    }
    // 日月共用圆心和轮廓。分段数控制圆弧平滑度，光晕半径和每层透明度沿用原图。
    const Vec2 sun(230, 539);
    constexpr float kHaloRadius = 125, kHaloAlpha = .048f, kSunRadius = 78;
    constexpr int kSunSegments = 74;
    const unsigned disk = won ? 0xffdd9e : 0x968fac;
    trail::halo(ink, sun, kHaloRadius, gold, kHaloAlpha);
    ink->drawSolidCircle(sun, kSunRadius, 0, kSunSegments, tint(disk));

    // 远山与近林各自等距铺满画布。山峰纵坐标和树高按原稿的固定序列起伏。
    constexpr stage::Pattern peakY{479, 113, 71}, treeHeight{72, 88, 29};
    constexpr float kPeakPitch = 127, kPeakSize = 181, kTreePitch = 27;
    constexpr float kTreeY = kTabsBottom + 6;  // 树根藏在标签栏后面
    const unsigned slope = won ? 0x875169 : 0x514158, ridge = won ? 0xffc996 : 0x9f93ae;
    for (int index = 0; index < stage::coverCount(kPeakPitch); ++index) {
        const float center = kPeakPitch * index;
        const float height = peakY.sample(index);
        trail::peak(ink, {center, height}, kPeakSize, slope, 0x3b3353, ridge);
    }
    for (int index = 0; index < stage::coverCount(kTreePitch); ++index) {
        trail::pine(ink, {index * kTreePitch, kTreeY}, treeHeight.sample(index), 0x1a203b, 0x323253);
    }
    // 平台轮廓按画布坐标描点，亮面和背面共享左右肩点，避免移动山脊时出现裂缝。
    const Vec2 leftRim(124, 459), rightRim(311, 457);
    shape(ink, 0x13172b, {{0, 405}, leftRim, rightRim, {456, 406}});
    shape(ink, 0x4e344a, {{36, 418}, leftRim, rightRim, {228, 444}});

    // 角色脚下的椭圆由圆沿纵向压扁。阴影中心相对人物锚点略向右上偏移。
    const Vec2 heroFoot(221, 452), shadowOffset(2, 4);
    constexpr float kHeroScale = 1.14f, kShadowRadius = 104, kShadowAspect = .076f;
    constexpr int kShadowSegments = 48;
    ink->drawSolidCircle(heroFoot + shadowOffset, kShadowRadius, 0, kShadowSegments,
                         1, kShadowAspect, tint(0x111525));
    if (won) {
        // 以旗杆顶为局部原点，向左、向下为负，旗尾与旗面搭接一个单位。
        const Vec2 tip(103, 622);
        auto p = [tip](float x, float y) { return tip + Vec2(x, y); };
        constexpr float kPoleLength = 174, kPoleRadius = 2, kFinialRadius = 9, kCrestRadius = 13;
        ink->drawSegment(p(0, -kPoleLength), tip, kPoleRadius, tint(0x271e34));
        gem(ink, tip, kFinialRadius, 0xffcf74);
        // 靠杆的旗面，从右上角沿边界绕一周。
        const std::initializer_list<Vec2> banner = {p(0, -16), p(0, -67), p(-42, -78), p(-42, -31)};
        shape(ink, 0xa13243, banner);
        // 背光旗尾，最后一个点是燕尾缺口。
        const std::initializer_list<Vec2> tail = {p(-41, -31), p(-41, -78), p(-90, -65), p(-65, -47)};
        shape(ink, 0x70233c, tail);
        gem(ink, p(-20, -46), kCrestRadius, 0xfac470);
    }
    auto actor = Node::create();
    actor->setPosition(heroFoot);
    scene->addChild(actor, kActorLayer);
    battle::actor(actor, battle::heroLook(state.role),
                  won ? battle::Motion::Idle : battle::Motion::Rest, false);
    actor->getChildByName("hero")->setPosition(Vec2::ZERO);
    actor->setScale(kHeroScale);

    // 飘光上下避开标签栏和画布顶边。数量决定密度，半径和闪烁间隔分档循环以错开节奏。
    constexpr int kSparkCount = 32, kSideMargin = 10, kSparkSpan = stage::kWidth - 2 * kSideMargin;
    constexpr stage::Pattern sparkX{kSideMargin, kSparkSpan, 127}, sparkY{kTabsTop + 13, 216, 59};
    constexpr int kSizes = 4, kSpeeds = 10;
    constexpr float kMinRadius = 2, kMinSeconds = .68f, kSecondsStep = .12f, kPulseAmount = .16f;
    const unsigned sparkle = won ? 0xffda87 : 0xa6aac9;
    for (int index = 0; index < kSparkCount; ++index) {
        auto spark = brush(scene, {sparkX.sample(index), sparkY.sample(index)}, kActorLayer);
        gem(spark, {}, kMinRadius + index % kSizes, sparkle);
        trail::pulse(spark, kMinSeconds + (index % kSpeeds) * kSecondsStep, kPulseAmount);
    }

    // 右侧铭牌以中心定位，沿外框向内收边。文字从上到下为塔名、结果、状态和时间。
    const Vec2 plaqueCenter(695, 546);
    constexpr float kHalfWidth = 304, kHalfHeight = 94, kFrame = 2;
    constexpr float kNameY = kHalfHeight - 28, kResultY = kNameY - 49;
    constexpr float kStatsY = kResultY - 52, kDateY = kStatsY - 34;
    constexpr int kResultFont = 48;  // 页面主标题，保留原版大字
    auto plaque = brush(scene, plaqueCenter, kContentLayer);
    selection::ribbon(plaque, kHalfWidth, kHalfHeight, 0xb79266);
    selection::ribbon(plaque, kHalfWidth - kFrame, kHalfHeight - kFrame, 0x131a30);
    // 塔名左右留白后各画一条横线，末端和菱形之间留一个单位。
    constexpr float kStart = 69, kEnd = kStart + 80, kGemRadius = 6, kLineAlpha = .6f;
    for (float side : {-1.f, 1.f}) {
        plaque->drawSegment({side * kStart, kNameY}, {side * kEnd, kNameY}, 1, tint(gold, kLineAlpha));
        gem(plaque, {side * (kEnd + kGemRadius + 1), kNameY}, kGemRadius, gold);
    }
    caption(plaque, u8"灰 烬 之 塔", stage::font::detail, {0, kNameY}, gold);
    caption(plaque, won ? u8"登顶成功" : u8"挑战失败", kResultFont, {0, kResultY}, gold);
    caption(plaque,
            std::string(towerRoleName(state.role)) + u8"     第 " +
                std::to_string(route.displayFloor()) +
                u8" 层     生命  " + std::to_string(state.hp) + " / " +
                std::to_string(state.loadout().maxHp),
            stage::font::control, {0, kStatsY}, 0xe6eaf4);
    caption(plaque, date.empty() ? u8"本局结算" : date + u8"  ·  北京时间", stage::font::note, {0, kDateY}, 0xadbcd3);
    ink->drawSolidRect({0, 0}, {stage::kWidth, kTabsTop}, tint(0x10182b));
    ink->drawSolidRect({0, kTabsBottom}, {stage::kWidth, kTabsTop}, tint(0x19253b));
    ink->drawSegment({0, kTabsTop}, {stage::kWidth, kTabsTop}, 1, tint(0xc39864));
    ink->drawSegment({0, kTabsBottom}, {stage::kWidth, kTabsBottom}, 1, tint(kDivider));
}

inline void tab(Node* scene, int index, int count, const std::string& title, bool active,
                const std::function<void()>& open) {
    // 标签高度扣除上下边线，点击区两侧各多一个单位，选中条从下边缘向内延伸。
    constexpr float kEdge = 1, kHighlightHeight = 3, kGemInset = 20, kGemRadius = 6;
    constexpr float kPitch = 260, kHalfWidth = 108;
    constexpr float kHalfHeight = (kTabsTop - kTabsBottom) / 2 - kEdge;
    const auto point = Vec2(stage::rowX(index, count, kPitch), kTabY);
    auto ink = brush(scene, point);
    if (active) {
        ink->drawSolidRect({-kHalfWidth, -kHalfHeight}, {kHalfWidth, kHalfHeight}, tint(0x33405b));
        constexpr float kBottom = -kHalfHeight - kEdge;
        ink->drawSolidRect({-kHalfWidth, kBottom}, {kHalfWidth, kBottom + kHighlightHeight}, tint(0xffcc83));
        for (float side : {-1.f, 1.f}) {
            gem(ink, {side * (kHalfWidth - kGemInset), 0}, kGemRadius, 0xffce8b);
        }
    }
    caption(ink, title, stage::font::control, {}, active ? 0xffdfaa : 0xc4cfe0);
    trail::hotspot(scene, point, {2 * (kHalfWidth + kEdge), 2 * kHalfHeight}, "tab-" + std::to_string(index), open);
}

inline void routeLine(Node* scene, const Campaign& route) {
    auto ink = brush(scene);
    // 只统计已经完成的层。旧存档缺少的路线显示为未知，不能算成普通战斗。
    int completedByType[Campaign::Boss + 1] = {};
    bool hasMissingPath = false;
    for (int row = 0; row < route.floor; ++row) {
        if (route.path[row] < 0) {
            hasMissingPath = true;
        } else {
            ++completedByType[route.node(row, route.path[row])];
        }
    }
    // 统计栏左右两列的中心按原版中文字符串宽度排定。其下依次是分隔线、徽章和两行注释。
    constexpr float kWinsX = 211, kBreakdownX = 702, kInset = 93;
    constexpr float kStatsY = kTabsBottom - 50, kDividerY = kStatsY - 36;
    constexpr float kRouteY = kDividerY - 68, kLabelY = kRouteY - 57, kLaneY = kLabelY - 28;
    constexpr int kWinsFont = 25;
    caption(scene, u8"胜利  " + std::to_string(route.victories) + u8" 场", kWinsFont, {kWinsX, kStatsY});
    caption(scene,
            std::string(hasMissingPath ? u8"已知普通  " : u8"普通  ") +
                std::to_string(completedByType[Campaign::Combat]) + u8"      /      精英  " +
                std::to_string(completedByType[Campaign::Elite]) + u8"      /      首领  " +
                std::to_string(completedByType[Campaign::Boss]),
            stage::font::emphasis, {kBreakdownX, kStatsY}, 0xe1e6f0);
    ink->drawSegment({kInset, kDividerY}, {stage::kWidth - kInset, kDividerY}, 1, tint(kDivider));
    for (int row = 0; row < Campaign::floors; ++row) {
        // 徽章沿中线等距排列，连线两端避开徽章，宝石放在连线中点。
        constexpr float kPitch = 188, kRadius = 34, kClearance = kRadius + 8;
        constexpr float kLinkRadius = 1.5f, kLinkAlpha = .55f, kGemRadius = 6;
        constexpr int kSegments = 44, kRim = 2;  // 徽章内外圈共用分段数
        const float center = stage::rowX(row, Campaign::floors, kPitch);
        const bool reached = row <= route.positionRow();
        const bool fallen = reached && row == route.positionRow() && !route.complete;
        const int lane = route.path[row];
        const bool known = reached && lane >= 0;
        const unsigned tone = fallen ? 0xff947b : reached ? 0xffd28f : 0x7488a4;
        if (row > 0) {
            ink->drawSegment({center - kPitch + kClearance, kRouteY}, {center - kClearance, kRouteY},
                             kLinkRadius, tint(tone, kLinkAlpha));
            gem(ink, {center - kPitch / 2, kRouteY}, kGemRadius, tone);
        }
        auto seal = brush(scene, {center, kRouteY});
        seal->drawSolidCircle({}, kRadius, 0, kSegments, tint(tone));
        seal->drawSolidCircle({}, kRadius - kRim, 0, kSegments, tint(fallen ? 0x542238 : 0x1e2d45));
        const char* name = reached ? u8"未知" : u8"未到达";
        if (known) {
            const auto kind = route.node(row, lane);
            trail::emblem(seal, kind, tone);
            const char* names[] = {u8"战斗", u8"精英", u8"营火", u8"首领"};
            name = names[kind];
        } else {
            caption(seal, reached ? "?" : "-", stage::font::control, {}, tone);
        }
        caption(scene, std::to_string(row + 1) + u8" 层  " + name, stage::font::body, {center, kLabelY}, tone);
        if (known) {
            caption(scene, u8"路线 " + std::to_string(lane + 1), stage::font::note, {center, kLaneY}, 0xadbed6);
        }
    }
}

inline void deckCard(Node* scene, const spire::CardDefinition& card, int count, float center) {
    auto face = battle::cardFace(card, true);
    // 牌心相对标签栏下移，数量徽标使用卡面左下角为原点，从右上角向内量。
    constexpr float kCardY = kTabsBottom - 123, kRightInset = 20, kTopInset = 60, kBadgeRadius = 17;
    face->setPosition(center, kCardY);
    scene->addChild(face, kContentLayer);
    const Vec2 badgeCenter(battle::kCardWidth - kRightInset, battle::kCardHeight - kTopInset);
    auto badge = brush(face, badgeCenter, kContentLayer);
    badge->drawDot({}, kBadgeRadius, tint(0x0a1427));
    caption(badge, u8"×" + std::to_string(count), stage::font::note, {});
}

inline void relicDisplay(Node* scene, const spire::RelicInfo& info, int index, int count) {
    // 一两件遗物采用宽栏，三件起收紧，文字区域两侧各留 7。
    constexpr float kWidePitch = 446, kCompactPitch = 339, kPadding = 7;
    constexpr int kWideColumns = 2;
    constexpr float kStandY = kTabsBottom - 89;
    const float spacing = count <= kWideColumns ? kWidePitch : kCompactPitch;
    auto stand = brush(scene, {stage::rowX(index, count, spacing), kStandY});
    unsigned hue = info.id == spire::RelicId::FeedbackCoil ? 0xc6adff :
                   info.id == spire::RelicId::PoisonBottle ? 0x64efac :
                 info.id == spire::RelicId::GuardianBadge ? 0x8ecaff : 0xffbd70;
    // 展台以遗物为中心。外环左右各一颗宝石，底座用同一椭圆轮廓填色和描边。
    constexpr int kSegments = 48;
    constexpr float kHalo = 75, kHaloAlpha = .047f, kRing = 57, kRingAlpha = .6f, kGem = 8;
    constexpr float kBaseY = -49, kBaseRadius = 91, kBaseAspect = .14f, kBaseAlpha = .7f;
    trail::halo(stand, {}, kHalo, hue, kHaloAlpha);
    stand->drawCircle({}, kRing, 0, kSegments, false, tint(hue, kRingAlpha));
    stand->drawSolidCircle({0, kBaseY}, kBaseRadius, 0, kSegments, 1, kBaseAspect, tint(0x182f48));
    stand->drawCircle({0, kBaseY}, kBaseRadius, 0, kSegments, false, 1, kBaseAspect, tint(hue, kBaseAlpha));
    for (float side : {-1.f, 1.f}) {
        gem(stand, {side * kRing, 0}, kGem, hue);
    }
    auto art = brush(stand);
    if (info.id == spire::RelicId::FeedbackCoil) {
        selection::coil(art, {});
    } else if (info.id == spire::RelicId::FortitudeCharm) {
        // 护符依次画铜边、金边、暗红芯和高光，每层向内收相同的宽度。
        constexpr float kOuterRadius = 13, kInset = 3;
        constexpr unsigned colors[] = {0xef9843, 0xffdc83, 0xb34225, 0xffdaa4};
        float radius = kOuterRadius;
        for (auto color : colors) {
            gem(art, {}, radius, color);
            radius -= kInset;
        }
    } else {
        selection::relic(art, {}, info.id == spire::RelicId::PoisonBottle);
    }
    // 用小图标放大到展台尺寸，在圆环内上下漂浮。
    constexpr float kDisplayScale = 2.8f, kLift = 6, kHalfCycle = 1;
    art->setScale(kDisplayScale);
    art->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(MoveBy::create(kHalfCycle, {0, kLift})),
                         EaseSineInOut::create(MoveBy::create(kHalfCycle, {0, -kLift})), nullptr)));
    // 名称排在底座下方，说明框按两行中文及行间留白预留高度。
    constexpr float kNameY = kBaseY - 35, kDescriptionY = kNameY - 43;
    constexpr float kDescriptionHeight = 2 * 28;
    caption(stand, info.name, stage::font::heading, {0, kNameY});
    auto description = caption(stand, info.description, stage::font::detail, {0, kDescriptionY}, 0xd8e8fa);
    description->setDimensions(spacing - 2 * kPadding, kDescriptionHeight);
    description->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
}
}
