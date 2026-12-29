#pragma once
#include "BattleStage.h"
#include "Campaign.h"
#include <cmath>

// trail 命名空间：集中存放冒险地图和休息场景的绘制函数。
namespace trail {
using namespace cocos2d;
// 复用战斗模块中绘制多边形、设置颜色和绘制宝石的辅助函数。
using battle::shape;
using battle::tint;
using battle::gem;

// 创建绘图节点，并将它添加到父节点；position 为局部坐标，depth 为绘制层级。
inline DrawNode* brush(Node* parent, Vec2 position = Vec2::ZERO, int depth = 0) {
    // 创建一个可用于直接绘制图形的节点。
    auto ink = DrawNode::create();
    ink->setPosition(position);
    // 将绘图节点按指定层级加入场景。
    parent->addChild(ink, depth);
    return ink;
}

// DrawNode 颜色按 0xRRGGBB 记录；alpha 在 tint 中单独传入。
// 浅米色沿用暗色场景的默认正文色，标题和警示单独着色。
constexpr unsigned kCaptionColor = 0xffedc1;
constexpr int kHaloSegments = 48;  // 圆弧采样密度，适用于柔光和细描边
// 创建文字标签，设置字体、大小、颜色和位置，并添加到父节点。
inline Label* caption(Node* parent, const std::string& value, float size, Vec2 position,
                      unsigned color = kCaptionColor) {
    // 使用项目指定的系统字体创建标签。
    auto label = Label::createWithSystemFont(value, uiFontName(), size);
    // 将十六进制颜色转换为 Cocos2d-x 的 RGB 颜色。
    label->setColor(Color3B(Color4B(tint(color))));
    label->setPosition(position);
    parent->addChild(label, stage::kCaptionLayer);
    return label;
}

// 绘制由多个半透明圆叠加形成的光晕；squash 控制纵向压缩比例。
inline void halo(DrawNode* ink, Vec2 center, float radius, unsigned color, float alpha,
                 float squash = 1) {
    // 从小到大绘制 12 个圆，重叠区域亮度更高。
    constexpr int kHaloBands = 12;
    for (int band = 1; band <= kHaloBands; ++band) {
        ink->drawSolidCircle(center, radius * band / kHaloBands, 0, kHaloSegments, 1, squash, tint(color, alpha));
    }
}

// 让节点不断地放大再恢复原大小，形成循环的呼吸动画。
inline void pulse(Node* node, float speed, float scale) {
    // RepeatForever 重复执行 Sequence 中的两个缓动缩放动作。
    node->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(ScaleTo::create(speed, scale)),
                         EaseSineInOut::create(ScaleTo::create(speed, 1)), nullptr)));
}

// 绘制松树：使用相对坐标计算树干和各层树冠的位置。
inline void pine(DrawNode* ink, Vec2 base, float height, unsigned shade, unsigned edge) {
    // Lambda：将比例坐标换算为实际位置，base 为树的底部。
    const auto point = [=](float along, float up) {
        return base + Vec2(along * height, up * height);
    };
    // 以下比例均以整株高度为 1。最上层冠尖落在 0.08 + 4×0.15 + 0.32 = 1。
    constexpr int kTiers = 5;
    constexpr float kTrunkHalf = .035f, kTrunkTop = .92f;
    constexpr float kLowest = .08f, kTierStep = .15f, kTierHeight = .32f;
    constexpr float kBaseHalf = .26f, kTaper = .036f, kSlope = .045f;
    ink->drawTriangle(point(-kTrunkHalf, 0), point(kTrunkHalf, 0), point(0, kTrunkTop), tint(shade));
    for (int tier = 0; tier < kTiers; ++tier) {
        const float wide = kBaseHalf - tier * kTaper;
        const float level = kLowest + tier * kTierStep;
        const Vec2 tip = point(0, level + kTierHeight);
        const Vec2 left = point(-wide, level), right = point(wide, level + kSlope);
        const Vec2 highlight = point(-.04f, level + .1f);  // 左侧受光面的内端点
        ink->drawTriangle(left, right, tip, tint(shade));
        ink->drawTriangle(left, highlight, tip, tint(edge));
    }
}

// 绘制山峰，分别使用不同颜色绘出左右山体、积雪及阴影。
inline void peak(DrawNode* ink, Vec2 tip, float span, unsigned left, unsigned right,
                 unsigned snow) {
    // 通过山峰顶点和跨度，将相对坐标转换到场景坐标。
    const auto at = [=](float along, float down) {
        return tip + Vec2(along * span, -down * span);
    };
    // 左右山脚相隔两个 span，分界线向左偏，形成不对称的背光面。
    constexpr float kBaseDepth = .85f;
    const Vec2 west = at(-1, kBaseDepth), east = at(1, kBaseDepth), ridge = at(-.09f, kBaseDepth);
    ink->drawTriangle(west, tip, east, tint(right));
    ink->drawTriangle(west, tip, ridge, tint(left));
    // 雪线从左到右的四个折点。相邻雪面共用端点，右侧两片降低不透明度。
    const Vec2 snowLine[] = {at(-.45f, .39f), at(-.11f, .26f), at(-.01f, .13f), at(.23f, .2f)};
    const Vec2 patchStart = at(.16f, .33f), patchEnd = at(.24f, .29f);
    ink->drawTriangle(snowLine[0], tip, snowLine[1], tint(snow));
    ink->drawTriangle(snowLine[1], tip, snowLine[2], tint(snow));
    ink->drawTriangle(snowLine[2], tip, snowLine[3], tint(snow, .54f));
    ink->drawTriangle(patchStart, tip, patchEnd, tint(snow, .42f));
    // 西坡三角形阴影仍按半跨度定位，随山体一起缩放。
    ink->drawTriangle(at(-.3f, .55f), at(-.08f, .29f), at(-.12f, .38f), tint(right, .55f));
}

// 绘制场景背景；camping 为 true 时使用营地的夜色配色，否则使用地图的黄昏配色。
inline void sky(Node* scene, bool camping) {
    auto ink = brush(scene);
    // 夜景和黄昏共用同一套地形。依次指定天顶、地平线、天体、云、
     // 远山亮面、暗面和积雪的 RGB 值，保留两套原稿的冷暖关系。
    struct SkyColors { unsigned zenith, horizon, disk, cloud, slope, shadow, snow; };
    constexpr SkyColors night{0x102043, 0x608899, 0xffefd4, 0xc6e4ff, 0x476588, 0x32466b, 0xa7bcd5};
    constexpr SkyColors sunset{0x212149, 0xf5946c, 0xffdb9e, 0xffccaa, 0x92617b, 0x694966, 0xffbc9c};
    const auto& colors = camping ? night : sunset;
    const auto dusk = tint(colors.zenith);
    const unsigned horizon = colors.horizon;
    const auto low = tint(horizon);
    constexpr float kHorizonY = 306;  // 远山底部的地平线
    constexpr int kBands = static_cast<int>((stage::kSkyTop - kHorizonY) / stage::kBandHeight);
    constexpr float kTwilightExponent = 1.65f;  // 让深色天空占更大面积
    for (int index = 0; index < kBands; ++index) {
        // 通过幂函数调整渐变速度，使过渡更加自然。
        const float fade = std::pow(static_cast<float>(index) / kBands, kTwilightExponent);
        // 对 RGB 三个颜色分量分别进行线性插值。
        Color4F paint(dusk.r + (low.r - dusk.r) * fade, dusk.g + (low.g - dusk.g) * fade,
                      dusk.b + (low.b - dusk.b) * fade, 1);
        const float top = stage::kSkyTop - index * stage::kBandHeight;
        ink->drawSolidRect({0, top - stage::kBandHeight}, {stage::kWidth, top}, paint);
    }
    // 原稿从第 1 颗开始。高度用平方序号取样，打散斜向星列。
    constexpr int kStars = 143, kTwinkleEvery = 13;
    constexpr stage::Pattern starX{9, int(stage::kWidth) - 9 - 10, 283}, starY{385, 273, 47};
    // 横向给最亮的星点留边。四档半径和五档亮度交错，每二十颗才重复。
    constexpr int kSizes = 4, kBrightnessLevels = 5;
    constexpr float kMinRadius = .65f, kRadiusStep = .33f, kMinAlpha = .36f, kAlphaStep = .1f;
    constexpr float kTwinkleRadius = 4.5f;
    const Vec2 titleCorner(475, 576);  // 标题保护区的右下角
    for (int index = 1; index <= kStars; ++index) {
        const Vec2 point(starX.sample(index), starY.sample(index * index));
        // 避开画面左上方的一部分区域，防止星星遮挡标题。
        if (point.x < titleCorner.x && point.y > titleCorner.y) {
            continue;
        }
        const float radius = kMinRadius + (index % kSizes) * kRadiusStep;
        const float opacity = kMinAlpha + (index % kBrightnessLevels) * kAlphaStep;
        ink->drawDot(point, radius, tint(0xffedcb, opacity));
        // 每隔 13 个星星绘制一个较明显的闪光图形。
        if (index % kTwinkleEvery == 0) {
            gem(ink, point, kTwinkleRadius, 0xffe0ab);
        }
    }
    // 根据场景确定月亮或太阳的位置，再绘制外部光晕和圆形主体。
    const Vec2 moon = camping ? Vec2(725, 552) : Vec2(925, 525);
    const float diskRadius = camping ? 54.f : 81.f;
    constexpr float kHaloSpread = 58, kMoonAlpha = .038f;  // 两个天体的晕光均向外延伸相同距离
    constexpr int kDiskSegments = 84;
    halo(ink, moon, diskRadius + kHaloSpread, 0xffbe80, kMoonAlpha);
    ink->drawSolidCircle(moon, diskRadius, 0, kDiskSegments, tint(colors.disk));
    // 绘制半透明的细长云层。
    constexpr int kCloudCount = 19;
    constexpr stage::Pattern cloudWidth{32, 165, 47}, cloudX{12, 900, 197}, cloudY{405, 137, 57};
    constexpr float kCloudSlant = 6, kCloudPeak = 11, kPeakFraction = .63f, kCloudAlpha = .17f;
    for (int index = 0; index < kCloudCount; ++index) {
        const float width = cloudWidth.sample(index);
        const float start = cloudX.sample(index);
        const float level = cloudY.sample(index);
        ink->drawTriangle({start, level}, {start + width, level + kCloudSlant},
                          {start + width * kPeakFraction, level + kCloudPeak},
                          tint(colors.cloud, kCloudAlpha));
    }
    // 绘制地平线下方的底色。
    ink->drawSolidRect({0, 0}, {stage::kWidth, kHorizonY}, tint(horizon));
    // 前后两排山峰错开，远山更高、间隔更宽。
    constexpr stage::Pattern farPeakY{370, 121, 93}, nearPeakY{277, 115, 79};
    constexpr float kFarPitch = 168, kNearPitch = 127;
    // 峰顶需要覆盖到右边界以外，最后一座山的左坡才能遮住边缘。
    constexpr float kFarSpan = 276, kNearSpan = 230;
    for (int index = 0; index < stage::coverCount(kFarPitch); ++index) {
        peak(ink, {index * kFarPitch, farPeakY.sample(index)}, kFarSpan,
             colors.slope, colors.shadow, colors.snow);
    }
    constexpr unsigned kNearSlope = 0x384669, kNearShade = 0x293756, kNearSnow = 0x72748b;
    for (int index = 0; index < stage::coverCount(kNearPitch); ++index) {
        peak(ink, {index * kNearPitch, nearPeakY.sample(index)}, kNearSpan,
             kNearSlope, kNearShade, kNearSnow);
    }
    // 绘制前景森林底色。
    constexpr float kForestTop = 226;
    ink->drawSolidRect({0, 0}, {stage::kWidth, kForestTop}, tint(0x243650));
    // 林线由缓坡和短起伏叠加。振幅用设计单位，角频率为每设计单位的弧度数。
    constexpr float kBaseY = 218, kHill = 49, kRipple = 23;
    constexpr float kHillFrequency = .01f, kRippleFrequency = .018f;
    constexpr stage::Pattern backTreeHeight{44, 73, 77}, frontTreeHeight{75, 123, 49};
    // 远林末尾保留一棵额外的树，横向填色条略宽于树距以遮住接缝。
    constexpr float kBackPitch = 13.5f, kFrontPitch = 26, kFrontY = 45;
    constexpr float kSeam = .5f, kUnderbrush = 15;
    constexpr unsigned kBackPine = 0x192d46, kBackEdge = 0x203a51;
    constexpr unsigned kFrontPine = 0x0e192d, kFrontEdge = 0x13233b;
    for (int index = 0; index < stage::coverCount(kBackPitch) + 1; ++index) {
        const float along = index * kBackPitch;
        const float level = kBaseY + kHill * std::cos(along * kHillFrequency) +
                            kRipple * std::sin(along * kRippleFrequency);
        ink->drawSolidRect({along, 0}, {along + kBackPitch + kSeam, level + kUnderbrush}, tint(kBackPine));
        pine(ink, {along, level}, backTreeHeight.sample(index), kBackPine, kBackEdge);
    }
    // 绘制最前方的深色树木，增强景深效果。
    for (int index = 0; index < stage::coverCount(kFrontPitch) - 1; ++index) {
        pine(ink, {kFrontPitch * index, kFrontY}, frontTreeHeight.sample(index), kFrontPine, kFrontEdge);
    }
}
// 绘制尖塔建筑，包括塔身、屋顶、明暗两面和发光的窗户。
inline void spireTower(DrawNode* ink, float center, float base, float height, float wide) {
    // 计算塔身顶部（屋顶起始处）的高度。
    // wide 是塔身半宽，屋顶占总高的 31%，屋檐比墙体宽四分之一。
    constexpr float kWallFraction = .69f, kEaveRatio = 1.25f;
    const float eave = wide * kEaveRatio;
    constexpr float kWindowPitch = 24, kWindowInset = 16, kWindowHalf = 2, kWindowHeight = 9;
    const float roof = base + height * kWallFraction;
    // 绘制塔身以及侧面的阴影或亮面。
    ink->drawSolidRect({center - wide, base}, {center + wide, roof}, tint(0x171934));
    ink->drawSolidRect({center - wide, base}, {center - .3f * wide, roof}, tint(0x51324b));
    // 绘制尖形屋顶。
    ink->drawTriangle({center - eave, roof}, {center + eave, roof},
                      {center, base + height}, tint(0x17172e));
    ink->drawTriangle({center - eave, roof}, {center - .4f * wide, roof},
                      {center, base + height}, tint(0x943f50));
    ink->drawSegment({center - wide, roof}, {center + wide, roof}, 1.6f, tint(0xffb368));
    // 每隔一定高度绘制一个发光窗口。
    for (float level = roof - kWindowInset; level > base; level -= kWindowPitch) {
        ink->drawSolidRect({center - kWindowHalf, level}, {center + kWindowHalf, level + kWindowHeight}, tint(0xffb158));
    }
}

// 根据地图层号 row 和路线列号 lane 获取该节点在场景中的实际绘制坐标。
inline Vec2 landmark(int row, int lane) {
    // 五层、每层三列的固定屏幕坐标；最后一层只有中间列有效。
    // 每行是从左向右推进的一层，同一层的三条路径从下到上排列。
    // 手绘错位使山路不呈规则网格。末层两端是占位点，连线和点击均调用此表。
    const Vec2 points[][Campaign::kLaneCount] = {{{124, 153}, {98, 325}, {146, 490}},
                              {{308, 179}, {330, 346}, {302, 525}},
                              {{521, 159}, {503, 314}, {545, 478}},
                              {{724, 184}, {742, 353}, {710, 522}},
                              {{0, 0}, {952, 363}, {0, 0}}};
    static_assert(sizeof(points) / sizeof(points[0]) == Campaign::floors,
                  "每层都需要一组地图坐标");
    return points[row][lane];
}

// 在两个地图节点之间绘制弯曲的虚线路径；crossed 表示已走过，next 表示可前进。
inline void road(DrawNode* ink, Vec2 first, Vec2 last, bool crossed, bool next) {
    // 已走过的路线为青色，可前进路线为金色，其他路线为浅色。
    constexpr unsigned kPassed = 0x70ffe4, kNext = 0xffda7e, kLocked = 0xffedc0;
    constexpr float kActiveRadius = 3.6f, kIdleRadius = 2.45f, kShadowWidth = 1.7f;
    constexpr float kLockedAlpha = .73f;  // 未开放的路线降低不透明度
    const auto color = tint(crossed ? kPassed
                            : next  ? kNext
                                    : kLocked,
                            next || crossed ? 1.f : kLockedAlpha);
    const float radius = next || crossed ? kActiveRadius : kIdleRadius;
    // 根据两个节点的距离计算需要绘制多少个路径点。
    constexpr float kDotPitch = 13, kSag = 16;  // 虚线点距和中点的下垂量
    constexpr float kPi = 3.141593f;  // 沿用原来的弧度精度
    const int steps = static_cast<int>(first.distance(last) / kDotPitch);
    for (int step = 1; step < steps; ++step) {
        const float progress = static_cast<float>(step) / steps;
        // 线性插值得到两点之间的当前位置。
        Vec2 dot = first.lerp(last, progress);
        // 正弦函数让路径在中间略微下弯。
        dot.y -= kSag * std::sin(progress * kPi);
        // 先绘制较大的深色底点，再绘制彩色中心点。
        ink->drawDot(dot, radius + kShadowWidth, tint(0x130e25, .62f));
        ink->drawDot(dot, radius, color);
    }
}

// 按照节点类型绘制相应标志：休息营火、首领王冠、普通或精英敌人图标。
inline void emblem(DrawNode* ink, Campaign::Node kind, unsigned color) {
    // 徽记原点为圆章中心，顶点为控制轮廓的局部坐标。木柴、双角、眼睛左右镜像。
    // 休息节点：绘制火焰和交叉木柴的标志。
    if (kind == Campaign::Rest) {
        ink->drawTriangle({-16, -6}, {0, -14}, {5, 20}, tint(0xff8b44));
        ink->drawTriangle({-5, -11}, {14, -7}, {10, 9}, tint(0xffb146));
        gem(ink, {0, -4}, 11, 0xffea90);
        constexpr float kLogHalf = 15, kUpperY = -12, kLowerY = -16;
        for (float side : {-1.f, 1.f})
            ink->drawSegment({side * kLogHalf, kUpperY}, {-side * kLogHalf, kLowerY}, 2, tint(color));
        // 首领节点：绘制王冠和宝石装饰。
    } else if (kind == Campaign::Boss) {
        // 皇冠外沿与顶部凹口
        const std::initializer_list<Vec2> crown = {{-15, -9}, {-21, 12}, {0, 2}, {21, 12}, {15, -9}};
        shape(ink, color, crown);
        gem(ink, {0, 6}, 13, color);
        gem(ink, {0, 0}, 6, 0x8a3048);
        ink->drawSegment({-14, -14}, {14, -14}, 1.6f, tint(color));
        // 普通战斗或精英战斗：绘制敌人脸部和尖角。
    } else {
        for (float side : {-1.f, 1.f}) {
            ink->drawTriangle({side * 6, 8}, {side * 21, 17}, {side * 13, 1}, tint(color));
            if (kind == Campaign::Elite) {
                gem(ink, {side * 14, 12}, 9, 0xff7157);
            }
        }
        // 战斗面具，顶点从左上沿顺时针排列
        const std::initializer_list<Vec2> mask = {{-13, 9}, {0, 15}, {13, 9}, {12, -6}, {0, -16}, {-12, -6}};
        shape(ink, color, mask);
        for (float side : {-1.f, 1.f}) {
            ink->drawSegment({side * 8, 2}, {side * 4, 0}, 2.4f, tint(0x22192a));
        }
        // 精英节点额外添加红色宝石标记。
        if (kind == Campaign::Elite) {
            gem(ink, {0, 13}, 8, 0xff7951);
        }
    }
}

// 创建一个可点击的菜单项，将其位置和可点击区域设置为指定值。
inline MenuItem* hotspot(Node* parent, Vec2 point, Size area, const std::string& name,
                         const std::function<void()>& action) {
    // 注册点击回调；点击菜单项时执行传入的 action 函数。
    auto item = MenuItem::create([action](Ref*) { action(); });
    // 设置菜单项的可点击范围。
    item->setContentSize(area);
    item->setName(name);
    // 创建 Cocos 菜单，将菜单项放入指定位置。
    auto menu = Menu::create(item, nullptr);
    menu->setPosition(point);
    constexpr int kHotspotDepth = 5;  // 点击区优先于标题和装饰接收触摸
    parent->addChild(menu, kHotspotDepth);
    return item;
}

// 浮岛宽 118，标签在图标下方，因此点击区中心比路标中心低 8。
inline void routeButton(Node* scene, int row, int lane, const std::string& name,
                        const std::function<void()>& choose) {
    const Size area(118, 106);
    hotspot(scene, landmark(row, lane) + Vec2(0, -8), area, name, choose);
}

// 根据冒险状态绘制一个地图节点，包括地形、图标、选中光效和文字。
inline void marker(Node* scene, const Campaign& route, int row, int lane,
                   const std::string& title) {
    // 获取地图节点实际坐标和节点类型。
    const auto point = landmark(row, lane);
    const auto kind = route.node(row, lane);
    // 是否为玩家当前所在的节点：已经访问且位于最近进入的一层。
    const bool isCurrent = route.visited(row, lane) && route.positionRow() == row;
    // 是否已经访问过该节点。
    const bool visited = route.visited(row, lane);
    // 该节点当前是否可以进入。
    const bool canEnter = route.available(row, lane);
    // 根据节点状态设置边框颜色：可进入、已访问、Boss 或普通节点。
    const unsigned borderColor = canEnter                 ? 0xffda79
                                 : visited                ? 0x65e4cf
                                 : kind == Campaign::Boss ? 0xff9474
                                                          : 0xa7b1c5;
    auto ink = brush(scene, point);
    // Boss 节点使用尖塔建筑作为装饰。
    if (kind == Campaign::Boss) {
        // 首领尖塔下方的山崖，坐标原点为首领路标
        const std::initializer_list<Vec2> cliff = {{-90, -23}, {-56, 65}, {40, 75}, {107, 8}, {148, -228}, {-13, -208}};
        shape(ink, 0x18192d, cliff);
        // 山崖左面沿上缘受光
        const std::initializer_list<Vec2> cliffLight = {{-90, -23}, {-56, 65}, {-25, 47}, {-47, -130}};
        shape(ink, 0x332540, cliffLight);
        // 塔群的位置以路标为原点，按远塔、主塔、近塔的覆盖顺序记录。
        struct Tower { float x, baseY, height, halfWidth; };
        constexpr Tower towers[] = {
            {-63, 24, 141, 14}, {48, 24, 169, 18}, {-12, 35, 223, 23},
            {-33, 13, 115, 16}, {17, 17, 105, 15}
        };
        for (const auto& tower : towers)
            spireTower(ink, tower.x, tower.baseY, tower.height, tower.halfWidth);
        // 主塔上向左展开的三角旗
        const std::initializer_list<Vec2> pennant = {{-12, 223}, {-12, 205}, {-66, 214}};
        shape(ink, 0xb44342, pennant);
        pine(ink, {69, -11}, 99, 0x101b31, 0x283048);
        // 其他节点使用浮岛地形和松树作为装饰。
    } else {
        // 普通路标下的浮岛，左右边缘与路标中心大致等距
        const std::initializer_list<Vec2> island = {{-59, -18}, {-33, 4}, {23, 3}, {58, -13}, {36, -51}, {-14, -69}};
        shape(ink, 0x181e32, island);
        // 左侧岩面
        const std::initializer_list<Vec2> leftFacet = {{-59, -18}, {-20, -36}, {-14, -69}};
        shape(ink, 0x3c3550, leftFacet);
        // 右侧岩面
        const std::initializer_list<Vec2> rightFacet = {{28, -29}, {58, -13}, {36, -51}, {20, -60}};
        shape(ink, 0x413d53, rightFacet);
        // 两棵松树对称扎根，树高分别随层、列递增，保持每座浮岛的差异。
        constexpr float kPineOffset = 39, kRootY = -16, kFloorGrowth = 4, kLaneGrowth = 6;
        pine(ink, {-kPineOffset, kRootY}, 49.f + row * kFloorGrowth, 0x102b38, 0x396263);
        pine(ink, {kPineOffset, kRootY}, 42.f + lane * kLaneGrowth, 0x13263a, 0x31505b);
    }
    // 外圈半径包含阴影，选中状态加厚金边，光环与外圈分离。
    constexpr float kOuter = 32, kRim = kOuter - 2, kGlowRing = kOuter + 4;
    constexpr int kSides = 44;
    constexpr float kPulseSeconds = .87f, kPulseScale = 1.12f;
    // 可进入的节点和当前位置增加发光、呼吸缩放效果。
    if (canEnter || isCurrent) {
        auto glow = brush(scene, point);
        constexpr float kGlowRadius = kOuter + 20, kGlowAlpha = .062f;
        halo(glow, {}, kGlowRadius, borderColor, kGlowAlpha);
        glow->drawCircle({}, kGlowRing, 0, kHaloSegments, false, tint(borderColor));
        pulse(glow, kPulseSeconds, kPulseScale);
        ink = brush(scene, point);
        if (kind != Campaign::Boss) {
            constexpr float kMarkerY = kGlowRing + 13, kMarkerRadius = 8;
            gem(ink, {0, kMarkerY}, kMarkerRadius, borderColor);
        }
    }
    // 绘制节点外圈、边框和内部底色。
    ink->drawSolidCircle({}, kOuter, 0, kSides, tint(0x091220));
    ink->drawSolidCircle({}, kRim, 0, kSides, tint(borderColor));
    constexpr float kThinBorder = 2, kThickBorder = 2 * kThinBorder;
    ink->drawSolidCircle({}, kRim - (canEnter ? kThickBorder : kThinBorder), 0, kSides,
                         tint(canEnter                 ? 0x57311c
                              : kind == Campaign::Boss ? 0x521d38
                                                       : 0x1d253c));
    // 已走过的节点绘制对勾，否则绘制相应的节点类型图标。
    if (visited) {
        ink->drawSegment({-13, 0}, {-3, -10}, 3, tint(borderColor));
        ink->drawSegment({-3, -10}, {14, 10}, 3, tint(borderColor));
    } else {
        emblem(ink, kind, canEnter ? 0xffedb2 : borderColor);
    }
    // 当前位置使用更宽的文字底框。
    constexpr float kCurrentHalf = 58, kNormalHalf = 42, kCut = 8;
    constexpr float kMiddle = -42, kTop = kMiddle + 15, kBottom = kMiddle - 14;
    const float width = isCurrent ? kCurrentHalf : kNormalHalf;
    const float flat = width - kCut;
    shape(ink, canEnter ? 0xffd17a : 0x101a2c,
          {{-width, kMiddle}, {-flat, kTop}, {flat, kTop}, {width, kMiddle},
           {flat, kBottom}, {-flat, kBottom}});
    // 原稿文字中心略高于切角尖端。
    caption(scene, isCurrent ? u8"当前位置" : title, stage::font::body, point + Vec2(0, kMiddle + 1),
            canEnter ? 0x281925 : borderColor);
}
// 绘制场景顶部标题、副标题及装饰图案。
inline void heading(Node* scene, const std::string& title, const std::string& subtitle) {
    // 创建左上角标题装饰的绘图节点。
    const Vec2 ornament(54, 614);
    constexpr float kTitleX = 94, kSubtitleGap = 20;
    auto ink = brush(scene, ornament);
    ink->drawCircle({}, 23, 0, 48, false, tint(0xe7b870));
    gem(ink, {}, 32, 0xffd890);
    gem(ink, {}, 24, 0x241f40);
    gem(ink, {}, 10, 0xffe3b3);
    // 绘制主标题，将锚点设为左侧中心，便于排列文字。
    constexpr int kHeadingFont = 32;  // 两种字高采用不同基线补偿
    auto name = caption(scene, title, kHeadingFont, {kTitleX, ornament.y + 2});
    name->setAnchorPoint({0, .5f});
    // 副标题放在主标题右侧，位置根据主标题宽度计算。
    auto detail =
        caption(scene, subtitle, stage::font::body, {kTitleX + name->getContentSize().width + kSubtitleGap, ornament.y - 1}, 0xffcb8c);
    detail->setAnchorPoint({0, .5f});
    // 绘制顶部横向装饰线。
    const float lineY = stage::kSkyTop - 1 - ornament.y;
    ink->drawSegment({-ornament.x, lineY}, {stage::kWidth - ornament.x, lineY}, 1, tint(0xe8b674, .56f));
}

// 绘制冒险地图的背景、节点之间的路线和底部状态栏。
inline void valley(Node* scene, const Campaign& route, int maximum, size_t cards) {
    // 绘制地图背景和当前层数标题。
    sky(scene, false);
    heading(scene, u8"灰烬之塔", u8"第 " + std::to_string(route.floor + 1) + u8" / " +
            std::to_string(Campaign::floors) + u8" 层");
    auto ink = brush(scene);
    // 遍历相邻层之间的所有可能连线。
    for (int row = 0; row < Campaign::floors - 1; ++row) {
        for (int from = 0; from < Campaign::kLaneCount; ++from) {
            for (int to = 0; to < Campaign::kLaneCount; ++to) {
                // 如果两个节点不符合路线连接规则，则不绘制连线。
                if (!route.connected(row, from, to)) {
                    continue;
                }
                // 判断起始节点是否已经访问。
                const bool fromVisited = route.visited(row, from);
                // 根据两端节点的访问和可进入状态绘制对应连线。
                road(ink, landmark(row, from), landmark(row + 1, to),
                     fromVisited && route.visited(row + 1, to),
                     fromVisited && route.available(row + 1, to));
            }
        }
    }
    // 绘制底部状态栏背景和边界。
    constexpr float kStatusHeight = 63;
    // 底栏内三列从左向右显示生命、牌组统计和前进提示。奇数高度向下取整。
    constexpr float kCenterY = static_cast<int>(kStatusHeight / 2);
    constexpr float kHeartX = 38, kHpX = 123, kStatsX = 351, kHintX = stage::kWidth - 173;
    ink->drawSolidRect({0, 0}, {stage::kWidth, kStatusHeight}, tint(0x0c1424));
    ink->drawSegment({0, kStatusHeight}, {stage::kWidth, kStatusHeight}, 1, tint(0xbe9860));
    gem(ink, {kHeartX, kCenterY}, 13, 0xf17e77);
    // 显示当前生命值及最大生命值。
    caption(scene, u8"生命  " + std::to_string(route.hp) + " / " + std::to_string(maximum), stage::font::emphasis,
            {kHpX, kCenterY});
    // 显示牌组数量、获胜次数和前进提示。
    caption(scene,
            u8"牌组  " + std::to_string(cards) + u8" 张     胜利  " +
                std::to_string(route.victories) + u8" 场",
            stage::font::body, {kStatsX, kCenterY}, 0xc5d3e7);
    caption(scene, u8"点击金色路标前进   →", stage::font::emphasis, {kHintX, kCenterY}, 0xffd382);
}

// 使用多边形、线条和光晕绘制营地的帐篷。
inline void tent(DrawNode* ink) {
    // 以屋脊前端为原点，所有偏移都是手绘稿中相对屋脊的距离。
     // 保留原来的绘制顺序，移动帐篷时只需改变 ridge。
    const Vec2 ridge(811, 413);
    const auto p = [ridge](float x, float y) { return ridge + Vec2(x, y); };
    // 使用相互覆盖的多边形绘制帐篷的屋面、入口和明暗区域。
    // 帐篷侧面，篷顶到右侧落地处
    const std::initializer_list<Vec2> canvas = {p(-89, -160), p(0, 0), p(134, -25), p(211, -166)};
    shape(ink, 0x7d3841, canvas);
    // 屋脊亮面，压在侧面上方
    const std::initializer_list<Vec2> sunlitRoof = {p(0, 0), p(134, -25), p(160, -84), p(50, -89)};
    shape(ink, 0xb55443, sunlitRoof);
    // 正面的三角篷布
    const std::initializer_list<Vec2> entrance = {p(-111, -162), p(0, 0), p(98, -179)};
    shape(ink, 0xe88148, entrance);
    // 入口暗边
    const std::initializer_list<Vec2> opening = {p(-85, -165), p(-1, -16), p(70, -174)};
    shape(ink, 0x3b2032, opening);
    // 门内受光面
    const std::initializer_list<Vec2> interior = {p(-74, -165), p(-4, -42), p(42, -171)};
    shape(ink, 0x99463a, interior);
    // 门内三角形灯光
    const std::initializer_list<Vec2> firelight = {p(-74, -165), p(-34, -97), p(-12, -169)};
    shape(ink, 0xffb65a, firelight);
    // 向右卷起的门帘
    const std::initializer_list<Vec2> flap = {p(-1, -16), p(70, -174), p(41, -171), p(-3, -100)};
    shape(ink, 0x5b2b3e, flap);
    // 侧檐五面小旗，保持每面旗的形状，仅改变起点。
    constexpr int kPennants = 5;
    constexpr float kFlagPitch = 19;
    for (int index = 0; index < kPennants; ++index) {
        const Vec2 start = p(20 + index * kFlagPitch, -37);
        ink->drawTriangle(start, start + Vec2(17, -3), start + Vec2(22, -21), tint(0xffbe6f));
    }
    // 两根撑杆、拉绳、木桩和灯绳。端点、笔触半径和颜色均来自帐篷局部线稿。
    struct Stroke { Vec2 from, to; float radius; unsigned color; };
    const Stroke lines[] = {
        {p(-6, 11), p(110, -193), 3, 0x3d2731},
        {p(5, 13), p(-121, -185), 3, 0x733b32},
        {p(-1, 1), p(-156, -185), 1, 0xf7a759},
        {p(-151, -174), p(-159, -194), 3, 0x47242e},
        {p(-76, -140), p(-76, -96), 1, 0x241b29}
    };
    for (const auto& line : lines)
        ink->drawSegment(line.from, line.to, line.radius, tint(line.color));
    // 灯罩和灯芯跟随同一个光源中心，内框下沿略厚。
    const Vec2 lamp = p(-76, -146), halfSize(10, 14);
    ink->drawSolidRect(lamp - halfSize, lamp + halfSize, tint(0x402335));
    ink->drawSolidRect(lamp - Vec2(7, 9), lamp + Vec2(7, 10), tint(0xffdf86));
    constexpr float kLampGlow = 46, kLampAlpha = .06f;
    halo(ink, lamp, kLampGlow, 0xffae3e, kLampAlpha);
}
// 营地从后到前为暖光、火堆与按钮、前景火星。相同层级按加入顺序叠放。
constexpr int kLightDepth = 1, kFireDepth = 2, kRestDepth = 2, kSparkDepth = 3;

// 绘制一层火焰，并让火焰反复缩放、摆动，模拟燃烧效果。
inline void flame(Node* scene, Vec2 foot, float height, float bend, unsigned shade, float period) {
    // 创建火焰绘图节点，并确定其底部位置。
    auto fire = brush(scene, foot, kFireDepth);
    // 将相对坐标换算成火焰的局部坐标；bend 表示随高度变化的横向偏移。
    const auto at = [=](float along, float up) {
        return Vec2(along * height + bend * up, up * height);
    };
    // 使用多边形绘制火焰的主体。
    // 两段火苗共用腰部锚点。横纵坐标均为火焰高度的比例，顶端纵坐标为 1。
    const Vec2 waist = at(.18f, .48f);
    const std::initializer_list<Vec2> base = {
        at(-.25f, .24f), at(0, 0), at(.26f, .15f), waist, at(-.08f, .66f)
    };
    const std::initializer_list<Vec2> tip = {at(-.08f, .3f), waist, at(-.04f, 1), at(-.09f, .61f)};
    shape(fire, shade, base);
    shape(fire, shade, tip);
    // 火苗先压扁再拉长。两次回弹都略快于起始动作，系数为相对单段时长。
    constexpr float kStretchTime = .74f, kSettleTime = .8f;
    const Vec2 squashed(1.12f, .72f), stretched(.92f, 1.05f);  // 横纵缩放相反，模拟火舌起落
    constexpr float kSettledHeight = .9f;
    fire->runAction(RepeatForever::create(Sequence::create(
        ScaleTo::create(period, squashed.x, squashed.y), ScaleTo::create(period * kStretchTime, stretched.x, stretched.y),
        ScaleTo::create(period * kSettleTime, 1, kSettledHeight), ScaleTo::create(period, 1, 1), nullptr)));
    // 左右摆动稍慢且不对称，使倾斜和伸缩错开。
    constexpr float kRightTime = 1.3f, kLeftTime = 1.7f;
    constexpr float kRightDegrees = 6, kLeftDegrees = -7;
    fire->runAction(RepeatForever::create(Sequence::create(
        RotateTo::create(period * kRightTime, kRightDegrees),
        RotateTo::create(period * kLeftTime, kLeftDegrees), nullptr)));
}

// 绘制完整营火，包括地面光照、石头、木材、火焰和飞散的火星。
inline void campfire(Node* scene) {
    // 创建营火照明层，绘制光晕并添加脉动效果。
    const Vec2 center(stage::kCenterX, 223);  // 火堆底座中心，火光、火焰和火星共用
    constexpr float kLightLift = 36, kLightPulse = .31f, kLightPeak = 1.075f;
    constexpr float kAirRadius = 234, kGroundRadius = 199, kGroundSquash = .27f;
    auto light = brush(scene, center + Vec2(0, kLightLift), kLightDepth);
    light->setName("firelight");
    constexpr float kAirAlpha = .05f, kGroundAlpha = .065f, kGroundDrop = 52;
    halo(light, {}, kAirRadius, 0xff6722, kAirAlpha);
    halo(light, {0, -kGroundDrop}, kGroundRadius, 0xff902d, kGroundAlpha, kGroundSquash);
    pulse(light, kLightPulse, kLightPeak);
    // 创建绘制营火底部木材和石头的节点。
    auto ink = brush(scene, center, kFireDepth);
    // 用三角函数沿椭圆排列十二块石头。
    constexpr int kStones = 12;
    // 由整圈等分，保持旧图稿四位小数的角度精度，避免石头边缘移动。
    const float step = stage::angleStep(kStones, 1e4);
    for (int index = 0; index < kStones; ++index) {
        const float angle = index * step;
        // 火堆俯视椭圆的半轴取自原稿，七边形石块叠一层偏上的受光面。
        constexpr float kAxisX = 104, kAxisY = 25, kCenterDrop = 14;
        constexpr float kStoneRadius = 20, kHighlightLift = 6;
        constexpr int kFaces = 7;
        constexpr float kStoneAspect = .72f, kHighlightAspect = .55f;
        const Vec2 spot(kAxisX * std::cos(angle), kAxisY * std::sin(angle) - kCenterDrop);
        ink->drawSolidCircle(spot, kStoneRadius, 0, kFaces, 1, kStoneAspect, tint(0x352135));
        ink->drawSolidCircle(spot + Vec2(0, kHighlightLift), kStoneRadius - 1, 0, kFaces,
                             1, kHighlightAspect, tint(0x965044));
    }
    // 绘制交叉的木柴及其截面。
    for (float side : {1.f, -1.f}) {
        constexpr float kLogRadius = 13, kCutRadius = kLogRadius - 2, kCoreRadius = 6;
        const Vec2 start(-side * 57, 12), end(side * 65, -16);
        ink->drawSegment(start, end, kLogRadius, tint(0x522534));
        ink->drawDot(end, kCutRadius, tint(0xd26c39));
        ink->drawDot(end, kCoreRadius, tint(0x873337));
    }
    // 由外到内叠加手绘火焰，左右交替倾斜。每层的周期（秒）略有差异，避免同步摆动。
    struct FlameLayer { Vec2 offset; float height, bend; unsigned color; float period; };
    const FlameLayer flames[] = {
        {{-32, -4}, 102, -15, 0xf65022, .22f}, {{6, -8}, 147, 15, 0xff6825, .19f},
        {{39, -3}, 86, 8, 0xff8b27, .27f}, {{-2, -8}, 115, -11, 0xffb12c, .17f},
        {{19, -6}, 80, 6, 0xffda55, .225f}, {{-10, -8}, 64, 8, 0xfff4a3, .24f}
    };
    for (const auto& layer : flames) {
        flame(scene, center + layer.offset, layer.height, layer.bend, layer.color, layer.period);
    }
    // 出生点在火焰根部上方，横向随风偏移，纵向始终向上。
    constexpr stage::Pattern startX{-37, 78, 17}, startY{31, 46, 7};
    constexpr stage::Pattern drift{-51, 127, 23}, rise{103, 115, 13};
    constexpr int kSparks = 34;
    constexpr float kMinFlight = 1.3f, kFlightStep = .037f, kLaunchDelay = .065f;
    // 火星的起点、风偏和上升量相对底座取样。飞行结束缩成亮点，再快速复原。
    constexpr int kSparkSizes = 4;
    constexpr float kMinSparkRadius = 2, kDyingScale = .05f, kResetSeconds = .01f;
    for (int index = 0; index < kSparks; ++index) {
        const Vec2 start(center.x + startX.sample(index), center.y + startY.sample(index));
        auto spark = brush(scene, start, kSparkDepth);
        gem(spark, {}, kMinSparkRadius + index % kSparkSizes, index % 2 ? 0xffad38 : 0xffeea1);
        // 为每个火星设置不同的飞行时间。
        const float duration = kMinFlight + index * kFlightStep;
        spark->runAction(RepeatForever::create(Sequence::create(
            DelayTime::create(index * kLaunchDelay),
            // Spawn 同时执行移动和缩小，模拟火星上升后消失。
            Spawn::create(
                MoveBy::create(duration, {drift.sample(index), rise.sample(index)}),
                ScaleTo::create(duration, kDyingScale), nullptr),
            // 将火星放回初始位置、恢复大小，再继续循环。
            Place::create(start), ScaleTo::create(kResetSeconds, 1), nullptr)));
    }
}

// 营地按钮的绘制、文字和命中区域共用同一个锚点。点击区略窄于两侧尖角。
constexpr float kRestY = 79;  // 按钮中心距画布底边，给下方提示留白
inline Vec2 restCenter() { return {stage::kCenterX, kRestY}; }
constexpr float kRestHalfWidth = 156, kRestHalfHeight = 32;

// 绘制休息场景，包括背景、角色休息动画、营火和生命值恢复提示。
inline void campsite(Node* scene, TowerRole role, int current, int maximum, int heal) {
    // 使用营地的背景配色，绘制休息场景标题。
    sky(scene, true);
    heading(scene, u8"松林营火", u8"休整一晚，明日再出发");
    auto ink = brush(scene);
    // 在两侧绘制不同高度的背景松树。
    // 两边的树由外往内逐渐变矮，每次交替绘制一侧，间距沿用原稿。
    constexpr int kBackTrees = 10, kFrontTrees = 14;
    constexpr float kOuterX = stage::kCenterX - 6, kBackStep = 26, kFrontStep = 12;
    constexpr float kBackY = 195, kFrontY = 70;  // 后排树根藏在地面下，前排压住两侧地面
    constexpr float kBackHeight = 444, kBackDrop = 29, kFrontHeight = 230, kFrontDrop = 13;
    for (int index = 0; index < kBackTrees; ++index) {
        const float side = index % 2 ? 1.f : -1.f;
        pine(ink, {stage::kCenterX + side * (kOuterX - index * kBackStep), kBackY}, kBackHeight - index * kBackDrop, 0x0d1c30, 0x193246);
    }
    // 绘制营地地面与暖色的营火照明。
    // 营地地面，从左下角经两侧林地和火堆下方返回右下角
    const std::initializer_list<Vec2> ground = {{0, 0}, {0, 280}, {stage::kCenterX, 238}, {stage::kWidth, 270}, {stage::kWidth, 0}};
    shape(ink, 0x171729, ground);
    // 暖光横向铺开，中心相对画布中线略向左偏，扁平比例模拟地面透视。
    const Vec2 lightCenter(stage::kCenterX - 2, 221);
    constexpr float kLightRadius = 510, kLightAlpha = .091f, kLightAspect = .23f;
    halo(ink, lightCenter, kLightRadius, 0x9c4839, kLightAlpha, kLightAspect);
    // 地面短线避开底部按钮，保留原稿的散布范围。
    constexpr stage::Pattern grassX{5, int(stage::kWidth) - 5 - 8, 247}, grassY{117, 119, 41};
    constexpr int kGrassCount = 100, kGrassSizes = 13;  // 地面草叶的数量和长短档位
    for (int index = 0; index < kGrassCount; ++index) {
        const Vec2 base(grassX.sample(index), grassY.sample(index));
        constexpr float kMinBlade = 3, kRise = 2, kBladeRadius = 1.3f, kBladeAlpha = .22f;
        const Vec2 tip = base + Vec2(kMinBlade + index % kGrassSizes, kRise);
        ink->drawSegment(base, tip, kBladeRadius, tint(0xee8050, kBladeAlpha));
    }
    // 绘制帐篷。
    tent(ink);
    // 绘制营地中的两段木材。
    for (int index = 0; index < 2; ++index) {
        const Vec2 end(345.f + index * 9, 217.f + index * 25);
        ink->drawSegment({133, end.y + 4}, end, 19, tint(0x392030));
        ink->drawSegment({136, end.y + 12}, end + Vec2(0, 12), 3, tint(0x8b4541));
        ink->drawDot(end, 18, tint(0xbc6243));
        ink->drawDot(end, 12, tint(0x703436));
    }
    // 绘制前景的树木。
    for (int index = 0; index < kFrontTrees; ++index) {
        const float shift = index * kFrontStep;
        const float x = index % 2 ? stage::kWidth - 10 - shift : kFrontStep + shift;
        pine(ink, {x, kFrontY}, kFrontHeight - index * kFrontDrop, 0x0b1220, 0x112031);
    }
    // 根据选择的角色，创建其休息姿态的绘图节点。
    battle::actor(scene, battle::heroLook(role), battle::Motion::Rest, false);
    // 按名称取得角色节点，调整位置、大小并播放循环休息动画。
    auto hero = scene->getChildByName("hero");
    const Vec2 seat(309, 210);  // 左侧木材上的落座点
    hero->setPosition(seat);
    // 营火旁的坐姿比战斗略大，缓慢前倾再坐直。
    constexpr float kRestScale = 1.16f, kSwaySeconds = 1.8f;
    constexpr float kLeanDegrees = 6, kUprightDegrees = 1;
    hero->setScale(kRestScale);
    hero->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(RotateTo::create(kSwaySeconds, kLeanDegrees)),
                         EaseSineInOut::create(RotateTo::create(kSwaySeconds, kUprightDegrees)), nullptr)));
    // 绘制动态营火。
    campfire(scene);
    // 创建底部休息提示框的绘制节点。
    auto bar = brush(scene, restCenter(), kRestDepth);
    // 外框尖角超出点击区 5，内层上下各缩进 3。
    const auto frame = [bar](float tip, float shoulder, float h, unsigned color) {
        shape(bar, color, {{-tip, 0}, {-shoulder, h}, {shoulder, h},
                           {tip, 0}, {shoulder, -h}, {-shoulder, -h}});
    };
    frame(kRestHalfWidth + 5, kRestHalfWidth - 17, kRestHalfHeight, 0xffd280);
    frame(kRestHalfWidth, kRestHalfWidth - 19, kRestHalfHeight - 3, 0x743926);
    constexpr float kGemX = kRestHalfWidth - 26;  // 两颗装饰石对称避开按钮尖端
    for (float side : {-1.f, 1.f}) gem(bar, {side * kGemX, 0}, 8, 0xffcf78);
    // 显示当前生命值和最大生命值。
    constexpr float kHealthLabelOffset = 72;  // 血量文本在按钮中心上方，随按钮移动
    caption(scene, u8"生命  " + std::to_string(current) + " / " + std::to_string(maximum), stage::font::control,
            restCenter() + Vec2(0, kHealthLabelOffset))
        ->setName("health");
    // 先绘制血条背景，再按照当前生命值比例填充绿色血条。
    constexpr float kHealthWidth = 256, kHealthY = 45;
    constexpr float kLeft = -kHealthWidth / 2, kTop = kHealthY + stage::kBarHeight;
    bar->drawSolidRect({kLeft, kHealthY}, {-kLeft, kTop}, tint(0x472e3e));
    // 计算血条已填充范围的右端坐标；血条总宽度为 256。
    const float fill = kLeft + kHealthWidth * current / maximum;
    bar->drawSolidRect({kLeft, kHealthY}, {fill, kTop}, tint(0x54ccac));
    // 若可以回血，用黄色区域标出即将恢复的生命值。
    if (heal > 0) {
        const float gained = kHealthWidth * heal / maximum;
        bar->drawSolidRect({fill, kHealthY}, {fill + gained, kTop}, tint(0xffcc77));
        // 创建回血动画所用的独立绿色区域，初始横向缩放为 0。
        auto recovery = brush(scene, restCenter() + Vec2(fill, kHealthY), kRestDepth);
        recovery->setName("recovery");
        recovery->drawSolidRect({0, 0}, {gained, stage::kBarHeight}, tint(0x54ccac));
        recovery->setScaleX(0);
    }
    // 根据是否能够回血，显示恢复生命提示或满血提示。
    auto prompt = caption(
        scene,
        heal > 0 ? u8"休息  ·  恢复 " + std::to_string(heal) + u8" 生命" : u8"满血  ·  继续前进",
        stage::font::button, restCenter());
    prompt->setName("restCaption");
}
}
