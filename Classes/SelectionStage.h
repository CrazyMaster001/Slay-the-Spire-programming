#pragma once
#include "AdventureStage.h"
#include "Relic.h"

namespace selection {
using namespace cocos2d;
using battle::tint;
using battle::shape;
using battle::gem;
using trail::brush;
using trail::caption;

// 沿用原图五位小数的半圆弧度，天空和拱门共享相同采样精度。
constexpr float kHalfTurn = 3.14159f;
constexpr float kFooterHeight = 78;
constexpr float kCancelY = kFooterHeight / 2;
inline void hall(Node* scene) {
    auto sky = brush(scene);
    constexpr float kStripe = 4;  // 从底部向上分带，用正弦的三次方收窄中间亮区
    constexpr int kBands = static_cast<int>(stage::kHeight / kStripe);
    constexpr float kGlowPower = 3;
    constexpr stage::Gradient skyRamp{.045f, .065f, .15f, .36f, .18f, .23f};  // 暗蓝底加暖色辉光
    for (int step = 0; step < kBands; ++step) {
        const float glow = std::pow(std::sin(kHalfTurn * step / kBands), kGlowPower);
        sky->drawSolidRect({0, kStripe * step}, {stage::kWidth, kStripe * step + kStripe},
                           skyRamp.sample(glow));
    }
    // 星点限于天空，跳过正中标题所在的矩形。
    constexpr stage::Pattern starX{7, int(stage::kWidth) - 7 - 8, 321}, starY{289, 405, 53};
    constexpr int kStars = 222, kBrightEvery = 11;
    constexpr float kTitleBottom = 594, kTitleHalfWidth = 242;
    for (int index = 1; index <= kStars; ++index) {
        const Vec2 point(starX.sample(index), starY.sample(index * index));
        if (point.y > kTitleBottom && std::abs(point.x - stage::kCenterX) < kTitleHalfWidth) {
            continue;
        }
        // 半径分五档、明暗分四档，避免同一种大小总是对应同一种亮度。
        constexpr int kSizes = 5, kLevels = 4;
        constexpr float kMinRadius = .62f, kRadiusStep = .29f, kBrightRadius = 5;
        constexpr float kMinAlpha = .5f, kAlphaStep = .14f;
        const float radius = kMinRadius + index % kSizes * kRadiusStep;
        const float opacity = kMinAlpha + index % kLevels * kAlphaStep;
        sky->drawDot(point, radius, tint(0xffe4ba, opacity));
        if (index % kBrightEvery == 0) {
            gem(sky, point, kBrightRadius, 0xffe7c4);
        }
    }
    // 太阳及光晕共用中心点，位于中间角色卡后方。
    const Vec2 sun(stage::kCenterX, 481);
    constexpr float kDisk = 44, kGlowRadius = 129, kGlowAlpha = .043f;
    constexpr int kSunSides = 64;
    trail::halo(sky, sun, kGlowRadius, 0xffae68, kGlowAlpha);
    sky->drawSolidCircle(sun, kDisk, 0, kSunSides, tint(0xffe0a6));
    // 从远到近依次是云、山和向两侧升高的树林。
    constexpr stage::Pattern cloudY{373, 85, 53}, peakY{305, 110, 63}, treeHeight{48, 165, 43};
    // 云带长而扁，只画到画布内最后一个锚点。山和树延伸至右边界外。
    constexpr float kCloudPitch = 74, kMountainPitch = 141, kTreePitch = 21;
    constexpr float kMountainSpan = 242, kForestSlope = .19f, kForestBase = 24;
    const Vec2 cloudEnd(163, 6), cloudPeak(42, 10);  // 三角云以最左端为原点
    for (int index = 0; index < stage::coverCount(kCloudPitch) - 1; ++index) {
        const float base = kCloudPitch * index;
        const float height = cloudY.sample(index);
        sky->drawTriangle({base, height}, Vec2(base, height) + cloudEnd, Vec2(base, height) + cloudPeak,
                          tint(0xffc799, .29f));
    }
    for (int index = 0; index < stage::coverCount(kMountainPitch); ++index) {
        trail::peak(sky, {index * kMountainPitch, peakY.sample(index)}, kMountainSpan, 0x5a475e, 0x383553,
                    0xbf8285);
    }
    constexpr float kGroundTop = 225;
    sky->drawSolidRect({0, 0}, {stage::kWidth, kGroundTop}, tint(0x16182d));
    // 从远到近的塔群。横坐标相对于画布中线，纵坐标相对于地面。
    struct Tower { float offset, elevation, height, halfWidth; };
    constexpr Tower towers[] = {
        {-1, 27, 222, 17}, {-34, 29, 145, 12}, {29, 30, 160, 13}, {-10, 30, 99, 14}
    };
    for (const auto& tower : towers) {
        trail::spireTower(sky, stage::kCenterX + tower.offset, kGroundTop + tower.elevation,
                          tower.height, tower.halfWidth);
    }
    // 托住塔群的五折山丘，顶点是画布上的手绘轮廓
    const std::initializer_list<Vec2> hill = {{418, 145}, {486, 279}, {554, 306}, {627, 272}, {692, 159}};
    shape(sky, 0x11172c, hill);
    for (int index = 0; index < stage::coverCount(kTreePitch); ++index) {
        const float along = kTreePitch * index;
        const float height = treeHeight.sample(index) + std::abs(stage::kCenterX - along) * kForestSlope;
        trail::pine(sky, {along, kForestBase}, height, 0x0b1327, 0x131d35);
    }
    sky->drawSolidRect({0, 0}, {stage::kWidth, kFooterHeight}, tint(0x0b1222));
    // 装饰线关于标题和取消按钮对称。标题基线比装饰高两格以对齐中文字面。
    constexpr int kTitleFont = 42;
    constexpr float kTitleY = stage::kHeight - 55, kRuleY = kTitleY - 2;
    constexpr float kRuleStart = 132, kRuleEnd = 253, kCancelStart = 63, kCancelEnd = 113;
    for (float side : {-1.f, 1.f}) {
        const auto x = [=](float distance) { return stage::kCenterX + side * distance; };
        sky->drawSegment({x(kRuleStart), kRuleY}, {x(kRuleEnd), kRuleY}, 1, tint(0xdcaf70));
        gem(sky, {x(kRuleStart - 11), kRuleY}, 10, 0xfad196);
        gem(sky, {x(kRuleEnd + 6), kRuleY}, 4, 0xdba970);
        sky->drawSegment({x(kCancelStart), kCancelY}, {x(kCancelEnd), kCancelY}, 1, tint(0x8c775d));
    }
    caption(scene, u8"选择角色", kTitleFont, {stage::kCenterX, kTitleY});
}

inline void frame(DrawNode* ink, float width, float bottom, unsigned shade) {
    // 直边止于拱肩，拱顶为半椭圆，短轴比半宽少 18，细分以保持边缘平滑。
    constexpr float shoulder = 416, kFlatten = 18, kCorner = 22;
    constexpr int kSlices = 60;
    shape(ink, shade,
          {{-width, bottom + kCorner},
           {-width + kCorner, bottom},
           {width - kCorner, bottom},
           {width, bottom + kCorner},
           {width, shoulder},
           {-width, shoulder}});
    for (int slice = 0; slice < kSlices; ++slice) {
        const auto arc = [=](int step) {
            const float angle = kHalfTurn * step / kSlices;
            return Vec2(width * std::cos(angle), shoulder + (width - kFlatten) * std::sin(angle));
        };
        ink->drawTriangle({0, shoulder}, arc(slice), arc(slice + 1), tint(shade));
    }
}

inline void coil(DrawNode* ink, Vec2 at) {
    auto mark = brush(ink, at);
    // 线圈以图标中心为原点。两圈铜线包围上下两片中心对称的闪电。
    constexpr float kRadius = 12, kInner = kRadius - 4, kOuter = kRadius - 1;
    constexpr int kBaseSides = 32, kWireSides = 28;
    mark->drawSolidCircle({}, kRadius, 0, kBaseSides, tint(0x17162f));
    for (float r : {kInner, kOuter})
        mark->drawCircle({}, r, 0, kWireSides, false, tint(0xffbe73));
    for (float sign : {1.f, -1.f}) {
        const std::initializer_list<Vec2> bolt = {
            {3 * sign, 10 * sign}, {-6 * sign, -sign}, {2 * sign, -sign}
        };
        shape(mark, 0x79fff1, bolt);
    }
}
inline void relic(DrawNode* ink, Vec2 at, bool mage) {
    auto mark = brush(ink, at);
    if (mage) {
        // 药瓶的瓶塞与瓶颈同宽，绿色药液相对玻璃外圈上移一格。
        constexpr float kNeckHalf = 4, kLipY = 10, kBottleRadius = 9;
        const Vec2 bottle(0, -3);
        mark->drawSolidRect({-kNeckHalf, 3}, {kNeckHalf, kLipY}, tint(0xade6c5));
        mark->drawDot(bottle, kBottleRadius, tint(0x97ffb3));
        mark->drawDot(bottle + Vec2(0, 1), kBottleRadius - 2, tint(0x215558));
        mark->drawTriangle({-6, -2}, {6, 0}, {0, -10}, tint(0x91ff78));
        mark->drawSegment({-kNeckHalf, kLipY}, {kNeckHalf, kLipY}, 2, tint(0xf1bf70));
    } else {
        // 盾形徽章的金边，以图标中心为原点
        const std::initializer_list<Vec2> badge = {{-10, 7}, {0, 11}, {10, 7}, {8, -5}, {0, -12}, {-8, -5}};
        shape(mark, 0xffd584, badge);
        // 内侧珐琅面相对外框向内收缩
        const std::initializer_list<Vec2> enamel = {{-7, 5}, {0, 8}, {7, 5}, {5, -3}, {0, -8}, {-5, -3}};
        shape(mark, 0x1b476e, enamel);
        gem(mark, {}, 5, 0xa6eaff);
    }
}

inline void ribbon(DrawNode* ink, float halfWidth, float halfHeight, unsigned fill) {
    constexpr float kTip = 14;  // 两端尖角在水平方向占用的宽度
    shape(ink, fill,
          {{-halfWidth, 0},
           {-halfWidth + kTip, -halfHeight},
           {halfWidth - kTip, -halfHeight},
           {halfWidth, 0},
           {halfWidth - kTip, halfHeight},
           {-halfWidth + kTip, halfHeight}});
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
        // 只中断上一次悬停缩放，保留立绘自身的循环动画。
        constexpr int kHoverTag = 870;
        constexpr float kHoverSeconds = .16f, kHoverScale = 1.045f;
        visual->stopActionByTag(kHoverTag);
        auto scale = EaseSineOut::create(ScaleTo::create(kHoverSeconds, inside ? kHoverScale : 1.f));
        scale->setTag(kHoverTag);
        visual->runAction(scale);
    };
    scene->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, area);
}

inline void portal(Node* scene, TowerRole role, const std::function<void()>& choose) {
    const bool mage = role == TowerRole::Alchemist;
    const bool bot = role == TowerRole::FaultBot;
    // 在 1100 × 700 的场景内按相同比例缩放三张卡框和点击区域。
    constexpr float scale = .9f;
    const float bottom = 27.f;
    constexpr float kHalfWidth = 190, kBaseY = 74;
    constexpr float kPitch = 2 * kHalfWidth * scale + 14;  // 缩放后框间留 14
    const float center = stage::rowX(bot ? 1 : mage ? 2 : 0, 3, kPitch);
    // 每套角色色板依次给出光环、框内镶边、底板和启程按钮。
    struct Palette { unsigned edge, middle, surface, action; };
    constexpr Palette robot{0xc6adff, 0x503c78, 0x211c40, 0x624197};
    constexpr Palette alchemist{0x83edbd, 0x133c37, 0x0c262b, 0x20654d};
    constexpr Palette guardian{0x87d8ff, 0x1f3960, 0x112542, 0x265585};
    const auto& palette = bot ? robot : mage ? alchemist : guardian;
    const unsigned edge = palette.edge, middle = palette.middle;
    auto base = brush(scene,{center,bottom});
    base->setScale(scale);
    // 每一圈边框的左右与底部按同样距离内缩。
    const auto border = [=](float inset, unsigned color) {
        frame(base, kHalfWidth - inset, kBaseY + inset, color);
    };
    // 从外到内为暗边、金线、间隔、角色色细线，再铺底色。
    constexpr float kShadow = 4, kGold = 2, kGap = 7, kTrim = 2;
    constexpr float kLineInset = kShadow + kGold + kGap;
    border(0, 0x0b1021);
    border(kShadow, 0xd6a864);
    border(kShadow + kGold, 0x14192b);
    border(kLineInset, middle);
    border(kLineInset + kTrim, palette.surface);
    // 圆环、悬停高光与光晕共用焦点。所有半径都在角色卡局部坐标内。
    const Vec2 focus(0, 421);
    constexpr float kInner = 119, kOuter = kInner + 15, kGlow = kOuter + 20;
    constexpr int kRingSegments = 88;
    constexpr float kGlowAlpha = .032f, kStrokeAlpha = .6f;
    trail::halo(base, focus, kGlow, edge, kGlowAlpha);
    auto ring = brush(base, focus);
    for (float radius : {kInner, kOuter}) {
        ring->drawCircle({}, radius, 0, kRingSegments, false, tint(edge, kStrokeAlpha));
    }
    // 环上六颗宝石等分一周，每段六格。角步长保留原稿六位小数。
    constexpr int kGems = 6, kTicksPerGem = 6, kTicks = kGems * kTicksPerGem;
    constexpr float kTickInset = 1, kTickLength = 6, kTickAlpha = .48f, kSocketRadius = 7;
    constexpr float kTickEnd = kOuter - kTickInset, kTickStart = kTickEnd - kTickLength;
    const float step = stage::angleStep(kTicks, 1e6);
    for (int index = 0; index < kTicks; ++index) {
        const float angle = index * step;
        const Vec2 unit(std::cos(angle), std::sin(angle));
        ring->drawSegment(unit * kTickStart, unit * kTickEnd, 1, tint(edge, kTickAlpha));
        if (index % kTicksPerGem == 0) {
            gem(ring, unit * (kTickStart - 1), kSocketRadius, edge);
        }
    }
    // 毒术师的光环反向转动，单圈用时比其他角色短。
    constexpr float kMageSeconds = 42, kOtherSeconds = 53, kTurnDegrees = 360;
    const float turnSeconds = mage ? kMageSeconds : kOtherSeconds;
    ring->runAction(RepeatForever::create(RotateBy::create(turnSeconds, mage ? kTurnDegrees : -kTurnDegrees)));
    constexpr stage::Pattern starOffset{68, 90, 41}, starHeight{330, 140, 43};
    // 每三颗星有一颗大星，序号越大闪动越慢，避免同步明灭。
    constexpr int kStars = 22, kBrightEvery = 3;
    constexpr float kLargeStar = 4.5f, kSmallStar = 2.5f;
    constexpr float kFastestPulse = .54f, kStagger = .045f, kDimScale = .24f;
    for (int index = 0; index < kStars; ++index) {
        const Vec2 point((index % 2 ? 1.f : -1.f) * starOffset.sample(index),
                         starHeight.sample(index));
        auto star = brush(base, point);
        gem(star, {}, index % kBrightEvery == 0 ? kLargeStar : kSmallStar, edge);
        trail::pulse(star, kFastestPulse + index * kStagger, kDimScale);
    }
    // 脚下椭圆共用中心与压扁比例，双线略小于底盘，光晕只覆盖中央。
    constexpr float kFloorY = 313, kFloorRadius = 130, kForeshortening = .16f;
    constexpr int kBaseSides = 56, kOutlineSides = 64;
    auto floor = brush(base, {0, kFloorY});
    floor->drawSolidCircle({}, kFloorRadius, 0, kBaseSides, 1, kForeshortening, tint(0x0a1122));
    for (float radius : {kFloorRadius - 17, kFloorRadius - 4}) {
        floor->drawCircle({}, radius, 0, kOutlineSides, false, 1, kForeshortening, tint(edge, kStrokeAlpha));
    }
    constexpr float kFloorGlowInset = 32, kFloorGlowAlpha = .042f, kFloorGlowAspect = .15f;
    trail::halo(floor, {}, kFloorRadius - kFloorGlowInset, edge, kFloorGlowAlpha, kFloorGlowAspect);
    auto portrait = Node::create();
    portrait->setPosition(0, kFloorY + 3);
    constexpr int kPortraitDepth = 1;  // 人物覆盖底盘与背后的光环
    base->addChild(portrait, kPortraitDepth);
    battle::actor(portrait, battle::heroLook(role), battle::Motion::Idle, false);
    auto actor = portrait->getChildByName("hero");
    actor->setPosition(0, 0);
    constexpr float kPortraitScale = 1.44f;  // 放大到光环内，右侧毒术师朝向中央
    actor->setScale(mage ? -kPortraitScale : kPortraitScale, kPortraitScale);
    auto gleam = brush(base, focus);
    constexpr float kHoverRadius = kOuter + 8;
    constexpr int kHoverSegments = 90;
    constexpr float kHoverGlow = kGlow + 2, kHoverAlpha = .025f;
    gleam->drawCircle({}, kHoverRadius, 0, kHoverSegments, false, tint(0xffdfa4));
    trail::halo(gleam, {}, kHoverGlow, edge, kHoverAlpha);
    // 两侧镶石和短线对称。名称、爱心和生命数字共用同一行。
    constexpr float kNameY = 265, kJewelX = kHalfWidth - 10, kJewelY = kFloorY + 17;
    for (float side : {-1.f, 1.f}) {
        const Vec2 jewel(side * kJewelX, kJewelY);
        gem(base, jewel, 17, 0xe5be7d);
        gem(base, jewel, 10, middle);
        constexpr float kLineStart = 114, kLineEnd = kLineStart + 40, kLineY = kNameY - 1;
        base->drawSegment({side * kLineStart, kLineY}, {side * kLineEnd, kLineY}, 1, tint(edge, kStrokeAlpha));
    }
    const Vec2 crest(0, 579);  // 拱顶三层菱形镶嵌
    gem(base, crest, 16, 0xffda96);
    gem(base, crest, 10, middle);
    gem(base, crest, 5, edge);
    constexpr int kNameFont = 33;  // 故障机器人名字较长，改用小一档的标题
    constexpr float kNameX = -44, kHeartX = 38, kHpX = kHeartX + 36;
    caption(base, towerRoleName(role), bot ? stage::font::section : kNameFont, {kNameX, kNameY}, 0xfff0ce);
    auto heart = brush(base, {kHeartX, kNameY});
    constexpr float kLobe = 6, kOffset = 5, kHalf = kLobe + kOffset;
    const auto red = tint(0xff827b);
    for (float side : {-1.f, 1.f}) heart->drawDot({side * kOffset, 4}, kLobe, red);
    heart->drawTriangle({-kHalf, 4}, {kHalf, 4}, {0, -kHalf}, red);
    caption(base, std::to_string(towerLoadout(role).maxHp), stage::font::heading, {kHpX, kNameY}, 0xffb8aa);
    // 选角页使用短句，数值与战斗和遗物结算共用，保留原来的行宽和措辞。
    const std::string skill = bot
        ? u8"过载 · 攻击时消耗 " + std::to_string(spire::FaultBot::cost) +
          u8" 格挡，伤害 +" + std::to_string(spire::FaultBot::bonus)
        : mage ? u8"攻击消耗 " + std::to_string(spire::Silent::kPoisonCost) +
                 u8" 层毒，额外造成 " + std::to_string(spire::Silent::kBonusDamage) + u8" 点伤害"
               : u8"回合开始时，最多保留 " + std::to_string(spire::Ironclad::kRetainedBlock) + u8" 点格挡";
    const std::string item = bot
        ? u8"回流线圈 · 格挡牌额外 +" + std::to_string(spire::FeedbackCoil::kExtraBlock) + u8" 格挡"
        : mage ? u8"淬毒瓶 · 毒牌额外施加 " + std::to_string(spire::PoisonBottle::kExtraPoison) + u8" 层毒"
               : u8"守护徽章 · 开战获得 " + std::to_string(spire::GuardianBadge::kStartingBlock) + u8" 点格挡";
    // 图标为正文左边预留空间，按实测文字宽度推算其横坐标。
    constexpr float kSkillY = kNameY - 45, kItemY = kSkillY - 37;
    constexpr float kTextShift = 13, kIconGap = 7;
    caption(base, skill, stage::font::detail, {0, kSkillY}, 0xe4edf6);
    auto perk = caption(base, item, stage::font::hint, {kTextShift, kItemY}, 0xffd89b);
    const Vec2 icon(-perk->getContentSize().width / 2 - kIconGap, kItemY);
    if (bot) coil(base,icon);
    else relic(base,icon,mage);
    // 启程按钮沿左右和上下等量缩进形成描边，装饰物预留两端尖角。
    constexpr float kButtonY = kItemY - 57, kButtonHalf = 123, kButtonHalfHeight = 24;
    constexpr float kBorder = 3, kOrnamentX = kButtonHalf - 30;
    auto action = brush(base, {0, kButtonY});
    ribbon(action, kButtonHalf, kButtonHalfHeight, edge);
    ribbon(action, kButtonHalf - kBorder, kButtonHalfHeight - kBorder, palette.action);
    for (float side : {-1.f, 1.f}) gem(action, {side * kOrnamentX, 0}, 6, edge);
    caption(action, u8"启  程", stage::font::button, {}, 0xffffff);
    // 点击区避开最外侧两格描边，顶部止于拱顶装饰下方。
    constexpr float kHitInset = 2, kHitHeight = 500;
    constexpr float kHitWidth = 2 * (kHalfWidth - kHitInset);
    constexpr float kHitCenter = kBaseY + kHitInset + kHitHeight / 2;
    auto area = trail::hotspot(scene, {center, bottom + scale * kHitCenter},
        {kHitWidth * scale, kHitHeight * scale},
        bot ? "fault-bot" : mage ? "alchemist" : "guardian", choose);
    hover(scene, area, portrait, gleam);
}
}
