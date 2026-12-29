#pragma once
#include "cocos2d.h"
#include "UIFont.h"
#include "StageLayout.h"
#include "TowerRoles.h"
#include <initializer_list>

namespace battle {
using namespace cocos2d;
enum class Motion { Idle, Strike, Venom, Guard, Hurt, Fall, Rest };
enum class Look { Knight, Herbalist, Warden, Sentry, Elite, Monarch, FaultBot };

// 单人、联机共用过载提示，避免可用状态和说明中的消耗不一致。
inline std::string overloadHint(int block) {
    const auto cost = std::to_string(spire::FaultBot::cost);
    return block >= spire::FaultBot::cost
        ? u8"过载就绪（-" + cost + u8" 格挡，+" + std::to_string(spire::FaultBot::bonus) + u8" 伤害）"
        : u8"满 " + cost + u8" 格挡触发过载";
}

inline Look heroLook(TowerRole role) {
    switch (role) {
    case TowerRole::Alchemist: return Look::Herbalist;
    case TowerRole::FaultBot: return Look::FaultBot;
    default: return Look::Knight;
    }
}

inline Color4F tint(unsigned rgb, float alpha = 1) {
    // 输入是 0xRRGGBB，每个颜色通道占一字节。右移取对应通道，再归一化。
    constexpr int kBits = 8;
    constexpr unsigned kMask = (1u << kBits) - 1;
    const auto channel = [=](int shift) { return ((rgb >> shift) & kMask) / float(kMask); };
    return Color4F(channel(2 * kBits), channel(kBits), channel(0), alpha);
}

inline void shape(DrawNode* ink, unsigned color, std::initializer_list<Vec2> vertices) {
    ink->drawSolidPoly(vertices.begin(), static_cast<unsigned>(vertices.size()), tint(color));
}

inline void gem(DrawNode* ink, Vec2 center, float radius, unsigned color) {
    const float halfWidth = radius * .62f;  // 原稿菱形偏瘦，radius 表示半高
    shape(ink, color,
          {center + Vec2(0, radius), center + Vec2(halfWidth, 0), center - Vec2(0, radius),
           center - Vec2(halfWidth, 0)});
}

// 单人图稿左右两处站位并不完全对称，光环、血条、判定和浮字都以脚下为基准。
constexpr float kHeroX = 230;
constexpr float kEnemyX = 865;
constexpr float kFootY = 399;
constexpr float kFeedbackY = 550;
constexpr float kCardWidth = 170;
constexpr float kCardHeight = 166;

// 拖动手感沿用原版。短距离抖动算轻触；卡片下移，让手指上方的目标可见。
constexpr float kTapSlop = 10;
constexpr float kDragOffsetY = -44;
constexpr float kPickupScale = 1.08f;
constexpr float kDragScale = .76f;
constexpr float kCancelHintY = 300;  // 仅区分取消提示和未命中提示，不改变命中判定

inline Rect dropTarget(float centerX, float bottom, float width, float height) {
    return Rect(centerX - width / 2, bottom, width, height);
}

// 直接使用命中矩形的两角，改变目标尺寸时无需同步修改高亮绘制。
inline void highlight(DrawNode* glow, const Rect& target, bool matched = false) {
    // 未命中时用金框，命中后改为青框，薄色填充让立绘仍可见。
    constexpr unsigned kWaiting = 0xffcc7c, kReady = 0x7bffcb, kFill = 0x6aface;
    constexpr float kFillOpacity = .14f;
    const Vec2 end(target.getMaxX(), target.getMaxY());
    glow->clear();
    if (matched) {
        glow->drawSolidRect(target.origin, end, tint(kFill, kFillOpacity));
    }
    glow->drawRect(target.origin, end, tint(matched ? kReady : kWaiting));
}

inline void returnCard(Node* face, Vec2 origin) {
    constexpr float kSnapSeconds = .15f;  // 位移和缩放同时结束，避免归位后仍在放大
    face->runAction(Spawn::create(EaseSineOut::create(MoveTo::create(kSnapSeconds, origin)),
                                  ScaleTo::create(kSnapSeconds, 1), nullptr));
}

// 浮字一边上升一边淡出，两个动作必须同时结束。单位为设计坐标和秒。
inline void floatFeedback(Label* label, int depth) {
    constexpr float kDuration = .65f, kRise = 45;
    label->setLocalZOrder(depth);
    label->runAction(Sequence::create(
        Spawn::create(MoveBy::create(kDuration, {0, kRise}), FadeOut::create(kDuration), nullptr),
        RemoveSelf::create(), nullptr));
}

inline void backdrop(Node* parent) {
    auto ink = DrawNode::create();
    parent->addChild(ink);
    // 背景从手牌区上缘延伸到血条后方。石柱下沿与台面齐平，顶端让出一格描边。
    constexpr float kBaseY = 302, kFloorY = kBaseY + 44, kTop = 616;
    constexpr float kPillarOffset = 167, kPillarHalf = 12, kJewelY = 486, kJewelRadius = 8;
    constexpr float kLineBottom = kFloorY + 17, kLineTop = kTop - 16;
    constexpr unsigned kWall = 0x192334, kPillar = 0x121c2b, kGroove = 0x374358;
    constexpr unsigned kFloor = 0x101725, kEdge = 0x786145, kBrass = 0xc5ab7e;
    // 五层半透明光晕叠加，中心对准角色胸口。圆弧分段数沿用原稿，控制轮廓平滑度。
    constexpr float kHaloY = kFootY + 64, kRadius = 145, kRadiusStep = 19;
    constexpr float kInnerRing = 107, kOuterRing = kInnerRing + 7;
    constexpr int kBands = 5, kDiskSegments = 60, kRingSegments = 64, kShadowSegments = 50;
    constexpr float kGlowAlpha = .045f, kRingAlpha = .4f;
    constexpr unsigned kCool = 0x70d6ed, kWarm = 0xe88162, kShadow = 0x090f19;
    constexpr float kShadowRadius = 90, kShadowSquash = .13f, kShadowAlpha = .8f;
    ink->drawSolidRect({0, kBaseY}, {stage::kWidth, kTop}, tint(kWall));
    for (float center : {kHeroX, kEnemyX}) {
        const Vec2 focus(center, kHaloY);
        const auto glow = tint(center < stage::kCenterX ? kCool : kWarm, kGlowAlpha);
        for (int ring = 0; ring < kBands; ++ring) {
            ink->drawSolidCircle(focus, kRadius - ring * kRadiusStep, 0, kDiskSegments, glow);
        }
        for (float radius : {kInnerRing, kOuterRing}) {
            ink->drawCircle(focus, radius, 0, kRingSegments, false, tint(kBrass, kRingAlpha));
        }
        for (float side : {-1.f, 1.f}) {
            const float x = center + side * kPillarOffset;
            ink->drawSolidRect({x - kPillarHalf, kFloorY}, {x + kPillarHalf, kTop - 1}, tint(kPillar));
            ink->drawSegment({x, kLineBottom}, {x, kLineTop}, 1, tint(kGroove));
            gem(ink, {x, kJewelY}, kJewelRadius, kBrass);
        }
        ink->drawSolidCircle({center, kFootY}, kShadowRadius, 0, kShadowSegments,
                             1, kShadowSquash, tint(kShadow, kShadowAlpha));
    }
    ink->drawSolidRect({0, kBaseY}, {stage::kWidth, kFloorY}, tint(kFloor));
    ink->drawSegment({0, kBaseY - 1}, {stage::kWidth, kBaseY - 1}, 1, tint(kEdge));
    // 战场两侧和台面留白，火星只散布在光环所在的背景带。
    constexpr stage::Pattern sparkX{16, int(stage::kWidth) - 16 - 24, 137}, sparkY{kFloorY + 8, 244, 79};
    constexpr int kEmbers = 55;
    constexpr int kLargeEvery = 4;  // 每四颗火星有一颗双倍半径
    const auto ember = tint(0xffd194, .38f);
    for (int index = 0; index < kEmbers; ++index) {
        const Vec2 pos(sparkX.sample(index), sparkY.sample(index));
        ink->drawDot(pos, index % kLargeEvery ? 1.f : 2.f, ember);
    }
}

// 立绘轮廓是手绘控制点，脚底为局部原点，头和手臂分别以颈、肩为原点。
// 镜像和整体缩放由父节点处理，局部顶点不参与屏幕适配。
inline void drawFaultBot(DrawNode* body, DrawNode* head, DrawNode* arm, Motion motion) {
    const unsigned dark = 0x16142e, shell = 0xa699e7, rim = 0xffbe73;
    const unsigned glow = motion == Motion::Fall ? 0x695c80 : 0x79fff1;
    const bool rest = motion == Motion::Rest;

    // 分节腿、铜色足垫和背部散热片。
    for (float side : {-1.f, 1.f}) {
        // 腿部以脚垫中心为横向锚点，关节在上、脚垫下沿落在地面。
        constexpr float kLegOffset = 18, kLegRadius = 8, kCuffRadius = 10, kPadRadius = 6;
        const float x = kLegOffset * side;
        const Vec2 hip(x, 44), ankle(x, 10), cuffTop(x, 25), cuffBottom(x, 15);
        body->drawSegment(hip, ankle, kLegRadius, tint(dark));
        body->drawSegment(cuffTop, cuffBottom, kCuffRadius, tint(shell));
        body->drawSegment({x - 8, kPadRadius}, {x + 13, kPadRadius}, kPadRadius, tint(rim));
        // 散热片，由内上角沿外缘绕回机身，左右镜像
        const std::initializer_list<Vec2> fin = {{side*24, 84}, {side*48, 95}, {side*42, 60}, {side*23, 51}};
        shape(body, 0x625291, fin);
        body->drawSegment({side*30,79},{side*42,86},2,tint(glow));
    }
    // 胸甲外壳，从左肩沿顶边、右肩到底座
    const std::initializer_list<Vec2> chassis = {{-33, 85}, {-19, 98}, {22, 98}, {34, 79}, {23, 33}, {-23, 33}};
    shape(body, dark, chassis);
    // 内层亮面沿外壳收进，给关节留暗边
    const std::initializer_list<Vec2> frontPlate = {{-30, 83}, {-16, 94}, {19, 94}, {30, 81}, {18, 42}, {-18, 42}};
    shape(body, shell, frontPlate);
    const Vec2 coreCenter(0, 68);  // 胸甲圆环与发光核心同心
    constexpr float kSocket = 21, kCoreRim = kSocket - 3, kGem = kCoreRim - 3;
    constexpr int kSocketSides = 36, kRimSides = 32;  // 外圈稍大，分段也更密
    body->drawSolidCircle(coreCenter, kSocket, 0, kSocketSides, tint(dark));
    body->drawCircle(coreCenter, kCoreRim, 0, kRimSides, false, tint(rim));
    auto core = DrawNode::create();
    body->addChild(core);
    core->setPosition(coreCenter);
    gem(core,{}, kGem, glow);
    gem(core,{}, kGem - 8, 0xffffff);
    if (motion != Motion::Fall) {
        constexpr float kPulseHalfSeconds = .55f, kDimScale = .68f;  // 核心明暗交替
        core->runAction(RepeatForever::create(Sequence::create(
            ScaleTo::create(kPulseHalfSeconds, kDimScale),
            ScaleTo::create(kPulseHalfSeconds, 1), nullptr)));
    }

    // 折弯天线、破损的左眼和右侧光学镜头。
    const Vec2 antennaBase(-12, 31), joint(-28, 47), tip(-19, 54);
    constexpr float kWire = 2, kBeacon = 5;
    head->drawSegment(antennaBase, joint, kWire, tint(rim));
    head->drawSegment(joint, tip, kWire, tint(rim));
    head->drawDot(tip, kBeacon, tint(glow));
    // 面罩外壳，上下各切去两个尖角
    const std::initializer_list<Vec2> visorShell = {{-37, 30}, {-27, 40}, {29, 40}, {39, 30}, {39, -3}, {28, -13}, {-27, -13}, {-37, -3}};
    shape(head, shell, visorShell);
    // 闭眼只改变右侧镜头。左镜损伤画成两段交叉线，嘴部为三条等距短槽。
    constexpr float kEyeY = 14, kLensX = 20, kCrackHalf = 5, kVentPitch = 6;
    const Vec2 lens(kLensX, kEyeY);
    head->drawSegment({-20, kEyeY}, {24, kEyeY}, 14, tint(dark));
    for (float sign : {-1.f, 1.f}) {
        const float rise = sign * kCrackHalf;
        head->drawSegment({-15, kEyeY + rise}, {-5, kEyeY - rise}, kWire, tint(0xff826f));
    }
    if (rest) {
        head->drawSegment(lens + Vec2(-7, -2), lens + Vec2(7, -2), kWire, tint(glow));
    } else {
        head->drawDot(lens, 9, tint(glow));
        head->drawDot(lens + Vec2(2, 1), 4, tint(dark));
    }
    for (float x : {-kVentPitch, 0.f, kVentPitch})
        head->drawSegment({x, -4}, {x, -8}, 1, tint(dark));

    // 机械夹爪沿用战斗层的手臂旋转和格挡动作。
    const Vec2 wrist(25, -18);  // 原点为肩轴，指节坐标均相对腕轴
    arm->drawSegment(Vec2::ZERO, wrist, 9, tint(dark));
    arm->drawDot({}, 10, tint(rim));
    arm->drawDot({}, 6, tint(dark));
    arm->drawDot(wrist, 12, tint(shell));
    for (float side : {-1.f, 1.f}) {
        const Vec2 knuckle = wrist + Vec2(15, side * 12);
        arm->drawSegment(wrist + Vec2(2, 0), knuckle, 4, tint(rim));
        arm->drawSegment(knuckle, wrist + Vec2(25, side * 7), 3, tint(rim));
    }
    arm->drawDot(wrist + Vec2(13, 0), 5, tint(glow));
    if (rest) {
        constexpr float kRestArmDegrees = 26, kRestHeadDegrees = 12;
        arm->setRotation(kRestArmDegrees);
        head->setRotation(kRestHeadDegrees);
    }
}
inline void actor(Node* parent, Look look, Motion motion, bool facingLeft) {
    auto root = Node::create();
    root->setPosition(facingLeft ? kEnemyX : kHeroX, kFootY);
    root->setScaleX(facingLeft ? -1.f : 1.f);
    root->setName(facingLeft ? "enemy" : "hero");
    // 角色位于背景之上。角色内部以身体为底层，护盾与光弹按原稿依次叠加。
    constexpr int kActorDepth = 1, kShieldDepth = 2, kFlareDepth = 3;
    parent->addChild(root, kActorDepth);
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
    // 关节坐标由原稿的颈口和持盾侧肩部决定，局部旋转围绕各自关节。
    const Vec2 neck(3, 102), shoulder(26, 75);
    head->setPosition(neck);
    arm->setPosition(shoulder);
    if (look == Look::FaultBot) {
        trim = 0x79fff1;
        light = 0xd6c2ff;
        drawFaultBot(body, head, arm, motion);
    } else {
        // 披风依次连接肩部、外侧折角、下摆和背部
        const std::initializer_list<Vec2> capeOutline = {{-14, 104}, {-58, 75}, {-85, 11}, {-17, 26}, {15, 77}};
        shape(body, cape, capeOutline);
        // 披风亮面与外轮廓共用两个外侧折角
        const std::initializer_list<Vec2> capeFold = {{-15, 106}, {-58, 75}, {-85, 11}, {-46, 62}};
        shape(body, plate, capeFold);
        if (motion == Motion::Rest) {
            // 坐姿两膝前后错开。小腿、靴底、护膝与饰边都以膝关节为原点，保持原画的弯曲角度。
            const Vec2 hip(0, 40);
            constexpr float kKneeY = 37, kRearKneeX = 21, kFrontKneeX = kRearKneeX + 25;
            constexpr float kThigh = 12, kShin = 10, kSole = 7, kGuard = 9, kTrim = 1.6f;
            for (float x : {kFrontKneeX, kRearKneeX}) {
                const Vec2 knee(x, kKneeY);
                auto p = [knee](float dx, float dy) { return knee + Vec2(dx, dy); };
                body->drawSegment(hip, knee, kThigh, tint(dark));
                body->drawSegment(knee, p(7, -33), kShin, tint(dark));
                body->drawSegment(p(6, -32), p(19, -32), kSole, tint(dark));
                body->drawSegment(p(0, -6), p(4, -22), kGuard, tint(plate));
                body->drawSegment(p(-6, -13), p(10, -10), kTrim, tint(gold));
            }
        } else {
            // 站姿重心略偏左，两脚间距固定。靴子和护胫的顶点均相对每只脚的中线给出。
            constexpr float kStanceX = -2, kHalfStride = 20, kTrim = 1.5f;
            for (float foot : {kStanceX - kHalfStride, kStanceX + kHalfStride}) {
                const std::initializer_list<Vec2> boot = {
                    {foot - 9, 48}, {foot + 12, 48}, {foot + 18, 1}, {foot - 16, 1}
                };
                shape(body, dark, boot);
                const std::initializer_list<Vec2> shinPlate = {
                    {foot - 12, 25}, {foot + 10, 31}, {foot + 11, 11}, {foot - 12, 9}
                };
                shape(body, plate, shinPlate);
                body->drawSegment({foot - 11, 24}, {foot + 10, 29}, kTrim, tint(gold));
            }
        }
        // 躯干剪影，依次连接肩、领口和两侧衣摆
        const std::initializer_list<Vec2> torso = {{-36, 91}, {2, 110}, {33, 91}, {44, 26}, {-44, 22}};
        shape(body, dark, torso);
        // 胸甲亮面下沿贴腰带
        const std::initializer_list<Vec2> chest = {{-36, 93}, {-6, 99}, {25, 89}, {12, 54}, {-24, 54}};
        shape(body, plate, chest);
        // 下摆由腰线向两侧展开
        const std::initializer_list<Vec2> skirt = {{-23, 54}, {15, 54}, {39, 17}, {-44, 29}};
        shape(body, cape, skirt);
        // 斜腰带压在衣摆上缘
        const std::initializer_list<Vec2> belt = {{-26, 55}, {18, 55}, {20, 50}, {-28, 49}};
        shape(body, gold, belt);
        const Vec2 brooch(1, 74);  // 胸针的金边和宝石同心
        gem(body, brooch, 14, gold);
        gem(body, brooch, 9, trim);
        if (mage) {
            // 兜帽从颈侧延伸到帽尖再回到右侧
            const std::initializer_list<Vec2> hood = {{-37, -8}, {-34, 29}, {-9, 58}, {25, 34}, {36, -5}};
            shape(head, plate, hood);
            // 帽檐上沿与兜帽相接
            const std::initializer_list<Vec2> hoodEdge = {{-34, 29}, {-9, 58}, {25, 34}, {-9, 49}};
            shape(head, trim, hoodEdge);
        } else {
            if (!facingLeft) {
                // 盔顶羽饰从额头向后伸出
                const std::initializer_list<Vec2> plume = {{-7, 36}, {-23, 56}, {-61, 55}, {-44, 41}};
                shape(head, trim, plume);
                // 羽饰末端向下折
                const std::initializer_list<Vec2> plumeTip = {{-61, 55}, {-44, 41}, {-73, 25}};
                shape(head, cape, plumeTip);
            }
            // 头盔外沿，以颈部关节为原点
            const std::initializer_list<Vec2> helmet = {{-31, -2}, {-30, 32}, {-3, 48}, {29, 35}, {34, -2}};
            shape(head, plate, helmet);
            // 头盔受光面沿头顶折回
            const std::initializer_list<Vec2> helmetRim = {{-30, 32}, {-3, 48}, {29, 35}, {-4, 41}};
            shape(head, light, helmetRim);
            if (facingLeft) {
                for (float side : {-1.f, 1.f}) {
                    // 左右角使用同一组镜像轮廓
                    const std::initializer_list<Vec2> horn = {{side*17, 32}, {side*45, 57}, {side*36, 24}, {side*21, 14}};
                    shape(head, crown ? gold : trim, horn);
                }
                if (crown) {
                    constexpr float kCrownY = 43, kCrownRadius = 19;
                    gem(head, {0, kCrownY}, kCrownRadius, look == Look::Monarch ? gold : trim);
                }
            }
        }
        // 面部暗区露出双眼
        const std::initializer_list<Vec2> faceShadow = {{-19, 23}, {9, 30}, {32, 22}, {28, -5}, {6, -17}, {-16, -4}};
        shape(head, dark, faceShadow);
        // 眼缝向右下倾斜，两眼从面罩左侧起等高排列。
        constexpr float kEyeX = 1, kEyeGap = 20, kEyeY = 12, kEyeRadius = 2.7f;
        const Vec2 eyeSlant(4, -1);
        for (float x : {kEyeX, kEyeX + kEyeGap}) {
            const Vec2 start(x, kEyeY);
            head->drawSegment(start, start + eyeSlant, kEyeRadius, tint(light));
        }
        // 围巾从左颊经过下巴覆盖颈部
        const std::initializer_list<Vec2> scarf = {{-32, 4}, {7, -5}, {31, 0}, {14, -20}, {-21, -15}};
        shape(head, cape, scarf);
        constexpr float kScarfTrim = 1.6f;
        head->drawSegment({-30, 4}, {7, -5}, kScarfTrim, tint(trim));
        const Vec2 elbow(24, -10);
        arm->drawSegment({-3, 5}, elbow, 10, tint(dark));
        if (motion == Motion::Rest) {
            // 坐姿的手臂和点头各有自己的往返节奏，时间为秒，角度为度。
            constexpr float kLift = 1.1f, kLower = 1.2f, kNod = 1.4f, kLookUp = 1.7f;
            constexpr float kLiftAngle = -8, kLowerAngle = 4, kNodAngle = 12;
            arm->drawSegment(elbow, {48, 0}, 8, tint(plate));
            arm->drawDot({51, 1}, 8, tint(gold));
            arm->runAction(RepeatForever::create(Sequence::create(
                RotateTo::create(kLift, kLiftAngle), RotateTo::create(kLower, kLowerAngle), nullptr)));
            head->runAction(RepeatForever::create(Sequence::create(
                RotateTo::create(kNod, kNodAngle), RotateTo::create(kLookUp, 0), nullptr)));
        } else if (mage || look == Look::Monarch) {
            // 毒术师与首领共用法杖，顶端的宝石和金环同心。
            const Vec2 staffHead(34, 44), handle(18, -58), socket(33, 36);
            constexpr float kRodRadius = 3, kRingRadius = 15, kJewelRadius = 12;
            constexpr int kRingSegments = 18;
            arm->drawSegment(handle, socket, kRodRadius, tint(gold));
            arm->drawCircle(staffHead, kRingRadius, 0, kRingSegments, false, tint(gold));
            gem(arm, staffHead, kJewelRadius, trim);
        } else if (look == Look::Sentry || !facingLeft) {
            // 盾牌按外沿从左上角绕到盾尖
            const std::initializer_list<Vec2> shield = {{-5, 8}, {23, 21}, {52, 8}, {45, -25}, {23, -42}, {0, -26}};
            shape(arm, gold, shield);
            // 盾面内嵌色块沿外框内收
            const std::initializer_list<Vec2> inlay = {{0, 5}, {23, 16}, {47, 5}, {40, -23}, {23, -36}, {5, -24}};
            shape(arm, cape, inlay);
            const Vec2 shieldCenter(23, -8);  // 盾面中央的双层宝石
            constexpr float kShieldRim = 18, kShieldCore = 10;
            gem(arm, shieldCenter, kShieldRim, trim);
            gem(arm, shieldCenter, kShieldCore, light);
        } else {
            // 爪套为八边形，三枚尖爪沿外侧等距排列。
            const Vec2 clawBase(25, -7);
            constexpr int kClawSides = 8, kClawRadius = 18, kClawGem = 13;
            arm->drawSolidCircle(clawBase, kClawRadius, 0, kClawSides, tint(plate));
            gem(arm, clawBase, kClawGem, light);
            constexpr float kMiddle = -3, kPitch = 12;
            for (float offset : {kMiddle - kPitch, kMiddle, kMiddle + kPitch}) {
                const std::initializer_list<Vec2> claw = {{37, offset}, {61, offset + 9}, {38, offset - 6}};
                shape(arm, gold, claw);
            }
        }
    }
    if (motion == Motion::Fall) {
        // 倒地先停顿，再同步倾斜和缩小，保留原稿中仍能看到头部的姿势。
        constexpr float kPause = .12f, kFallSeconds = .3f, kTiltDegrees = -63, kFinalScale = .69f;
        body->runAction(Sequence::create(
            DelayTime::create(kPause),
            Spawn::create(RotateTo::create(kFallSeconds, kTiltDegrees),
                          ScaleTo::create(kFallSeconds, kFinalScale), nullptr),
            nullptr));
        return;
    }
    // 敌我使用不同的呼吸周期，避免双方动作完全同步。
    constexpr float kBreathLift = 4, kBreathStretch = 1.025f;
    const float period = facingLeft ? .97f : .79f;  // 单程时长（秒）
    head->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(MoveBy::create(period, {0, kBreathLift})),
                         EaseSineInOut::create(MoveBy::create(period, {0, -kBreathLift})), nullptr)));
    body->runAction(RepeatForever::create(
        Sequence::create(ScaleTo::create(period, 1, kBreathStretch), ScaleTo::create(period, 1), nullptr)));
    if (motion == Motion::Strike || motion == Motion::Venom) {
        // 蓄力短、出手快、收招慢。身体和手臂共用三个关键帧时长（秒）。
        constexpr float kWindup = .06f, kThrust = .09f, kRecover = .22f;
        constexpr float kBackAngle = -29, kSwingAngle = 34;
        const Vec2 windup(-9, 0), thrust(67, 5);
        const Vec2 recoil = -(windup + thrust);  // 三段位移之和必须为零
        body->runAction(Sequence::create(
            MoveBy::create(kWindup, windup), MoveBy::create(kThrust, thrust),
            EaseSineOut::create(MoveBy::create(kRecover, recoil)), nullptr));
        arm->runAction(Sequence::create(
            RotateTo::create(kWindup, kBackAngle), RotateTo::create(kThrust, kSwingAngle),
            RotateTo::create(kRecover, 0), nullptr));
        auto flare = DrawNode::create();
        root->addChild(flare, kFlareDepth);
        // 光弹从武器尖端发出。原稿终点在对侧中心前 23，联机也沿用同一段局部动画。
        constexpr float kTipX = 61, kTipY = 87, kImpactInset = 23;
        constexpr float kTravel = kEnemyX - kHeroX - kTipX - kImpactInset;
        constexpr float kFlightSeconds = .16f;
        flare->setPosition(kTipX, kTipY);
        unsigned hue = motion == Motion::Venom ? 0x95fdb0 : trim;
        constexpr int kTrailDots = 6;
        constexpr float kDotPitch = 12, kHeadRadius = 10, kRadiusDecay = 1.4f, kTrailAlpha = .85f;
        for (int index = 0; index < kTrailDots; ++index) {
            flare->drawDot({-kDotPitch * index, 0}, kHeadRadius - kRadiusDecay * index, tint(hue, kTrailAlpha));
        }
        flare->runAction(Sequence::create(
            MoveBy::create(kFlightSeconds, {kTravel, 0}), RemoveSelf::create(), nullptr));
    } else if (motion == Motion::Hurt) {
        // 受击略晚于出手，先向后弹开再沿原路回位。
        constexpr float kImpactDelay = .14f, kKnockback = .06f, kReturn = .14f;
        const Vec2 kick(-18, 3);
        body->runAction(Sequence::create(DelayTime::create(kImpactDelay),
            MoveBy::create(kKnockback, kick), MoveBy::create(kReturn, -kick), nullptr));
    } else if (motion == Motion::Guard) {
        // 护盾以胸口为中心，先扩到略大于最终尺寸再回弹。
        constexpr float kShieldY = 80, kRadius = 86, kShieldAlpha = .19f;
        constexpr int kSegments = 32;
        constexpr float kExpand = .16f, kSettle = .17f, kStartScale = .35f, kPeakScale = 1.12f;
        auto ring = DrawNode::create();
        ring->setPosition(0, kShieldY);
        root->addChild(ring, kShieldDepth);
        ring->drawSolidCircle(Vec2::ZERO, kRadius, 0, kSegments, tint(trim, kShieldAlpha));
        ring->drawCircle(Vec2::ZERO, kRadius, 0, kSegments, false, tint(light));
        ring->setScale(kStartScale);
        ring->runAction(Sequence::create(ScaleTo::create(kExpand, kPeakScale), ScaleTo::create(kSettle, 1),
                                         RemoveSelf::create(), nullptr));
        const Vec2 lift(14, 11);
        constexpr float kRaise = .11f, kLower = .21f;
        arm->runAction(Sequence::create(MoveBy::create(kRaise, lift),
                                        MoveBy::create(kLower, -lift), nullptr));
    }
}

inline Node* cardFace(const spire::CardDefinition& card, bool affordable) {
    auto face = Node::create();
    face->setContentSize({kCardWidth, kCardHeight});
    face->setAnchorPoint({.5f, .5f});
    auto ink = DrawNode::create();
    face->addChild(ink);
    const unsigned accent = card.poison ? 0x8ee1ac : card.damage ? 0xffa378 : 0x8dd6fc;
    const unsigned fill = card.poison ? 0x1e453e : card.damage ? 0x582e39 : 0x203d5a;
    // 外框和内层均为切角矩形，内层向里收两格，切角少一格。
    const auto plate = [ink](float inset, float cut, unsigned color) {
        const float right = kCardWidth - inset, top = kCardHeight - inset;
        shape(ink, color, {{inset, inset + cut}, {inset + cut, inset}, {right - cut, inset},
                           {right, inset + cut}, {right, top - cut}, {right - cut, top},
                           {inset + cut, top}, {inset, top - cut}});
    };
    constexpr float kCut = 8, kBorder = 2;
    plate(0, kCut, affordable ? accent : 0x646779);
    plate(kBorder, kCut - kBorder / 2, affordable ? fill : 0x272936);
    constexpr float kCenter = kCardWidth / 2;
    // 左上角费用章向内留 6，效果图章在卡片中心上移 4，给下方文字留白。
    constexpr float kCostRadius = 16, kInset = kCostRadius + 6, kIconRadius = 29;
    constexpr int kCoinSides = 24, kIconSides = 32;
    const Vec2 costCenter(kInset, kCardHeight - kInset);
    const Vec2 icon(kCenter, kCardHeight / 2 + 4);
    ink->drawSolidCircle(costCenter, kCostRadius, 0, kCoinSides, tint(0x101828));
    ink->drawCircle(icon, kIconRadius, 0, kIconSides, false, tint(accent, .6f));
    // 下列水滴、剑和盾的手绘轮廓均相对于图章中心。
    const auto point = [icon](float x, float y) { return icon + Vec2(x, y); };
    if (card.poison) {
        shape(ink, accent, {point(0, 23), point(14, -1), point(9, -14), point(-9, -14), point(-14, -1)});
        ink->drawDot(point(-5, -5), 3, tint(fill));
    } else if (card.damage) {
        shape(ink, accent, {point(-20, -20), point(-6, 7), point(20, 21), point(5, -6)});
        ink->drawSegment(point(-16, 11), point(12, -17), 2, tint(accent));
    } else {
        shape(ink, accent, {point(-17, 12), point(0, 19), point(17, 12),
                            point(14, -7), point(0, -20), point(-14, -7)});
        gem(ink, point(0, 1), 11, fill);
    }
    const auto label = [face](const std::string& str, Vec2 at, int size) {
        auto line = Label::createWithSystemFont(str, uiFontName(), static_cast<float>(size));
        line->setPosition(at);
        constexpr int kCardTextDepth = 1;  // 文字覆盖卡面图案
        face->addChild(line, kCardTextDepth);
    };
    label(std::to_string(card.energyCost), costCenter, stage::font::emphasis);
    // 标题略偏右避免费用章，效果文字靠底部居中。
    const Vec2 titlePoint(kCenter + 7, kCardHeight - 26);
    constexpr float kEffectY = 30;
    label(card.name, titlePoint, stage::font::control);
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
    // 保留原来的 UTF-8 字节阈值，较长的多效果文案缩小字号，避免碰到边框。
    constexpr size_t kShortTextBytes = 15;
    constexpr int kCompactFont = stage::font::compact, kNormalFont = stage::font::emphasis;
    label(effect, {kCenter, kEffectY}, effect.size() > kShortTextBytes ? kCompactFont : kNormalFont);
    return face;
}
}
