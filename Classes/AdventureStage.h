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

// 创建文字标签，设置字体、大小、颜色和位置，并添加到父节点。
inline Label* caption(Node* parent, const std::string& value, float size, Vec2 position,
                      unsigned color = 0xffedc1) {
    // 使用项目指定的系统字体创建标签。
    auto label = Label::createWithSystemFont(value, uiFontName(), size);
    // 将十六进制颜色转换为 Cocos2d-x 的 RGB 颜色。
    label->setColor(Color3B(Color4B(tint(color))));
    label->setPosition(position);
    parent->addChild(label, 3);
    return label;
}

// 绘制由多个半透明圆叠加形成的光晕；squash 控制纵向压缩比例。
inline void halo(DrawNode* ink, Vec2 center, float radius, unsigned color, float alpha,
                 float squash = 1) {
    // 从小到大绘制 12 个圆，重叠区域亮度更高。
    for (int band = 1; band <= 12; ++band) {
        ink->drawSolidCircle(center, radius * band / 12, 0, 48, 1, squash, tint(color, alpha));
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
    // 绘制树干。
    ink->drawTriangle(point(-.035f, 0), point(.035f, 0), point(0, .92f), tint(shade));
    // 绘制五层树冠，越往上宽度越小。
    for (int tier = 0; tier < 5; ++tier) {
        const float wide = .26f - tier * .036f;
        const float level = .08f + tier * .15f;
        // 计算当前层树冠的顶点。
        const Vec2 tip = point(0, level + .32f);
        ink->drawTriangle(point(-wide, level), point(wide, level + .045f), tip, tint(shade));
        // 绘制树冠侧面的亮色区域。
        ink->drawTriangle(point(-wide, level), point(-.04f, level + .1f), tip, tint(edge));
    }
}

// 绘制山峰，分别使用不同颜色绘出左右山体、积雪及阴影。
inline void peak(DrawNode* ink, Vec2 tip, float span, unsigned left, unsigned right,
                 unsigned snow) {
    // 通过山峰顶点和跨度，将相对坐标转换到场景坐标。
    const auto at = [=](float along, float down) {
        return tip + Vec2(along * span, -down * span);
    };
    // 绘制山体的整体轮廓及左右颜色差异。
    ink->drawTriangle(at(-1, .85f), tip, at(1, .85f), tint(right));
    ink->drawTriangle(at(-1, .85f), tip, at(-.09f, .85f), tint(left));
    // 绘制山顶积雪及不同透明度的雪面。
    ink->drawTriangle(at(-.45f, .39f), tip, at(-.11f, .26f), tint(snow));
    ink->drawTriangle(at(-.11f, .26f), tip, at(-.01f, .13f), tint(snow));
    ink->drawTriangle(at(-.01f, .13f), tip, at(.23f, .2f), tint(snow, .54f));
    ink->drawTriangle(at(.16f, .33f), tip, at(.24f, .29f), tint(snow, .42f));
    // 在山体上绘制一块半透明阴影。
    ink->drawTriangle(at(-.3f, .55f), at(-.08f, .29f), at(-.12f, .38f), tint(right, .55f));
}

// 绘制场景背景；camping 为 true 时使用营地的夜色配色，否则使用地图的黄昏配色。
inline void sky(Node* scene, bool camping) {
    auto ink = brush(scene);
    // 根据场景类型选择天空顶部的颜色。
    const auto dusk = tint(camping ? 0x102043 : 0x212149);
    const unsigned horizon = camping ? 0x608899 : 0xf5946c;
    const auto low = tint(horizon);
    // 用 180 条横向色带实现从高空到地平线的渐变。
    for (int index = 0; index < 180; ++index) {
        // 通过幂函数调整渐变速度，使过渡更加自然。
        const float fade = std::pow(index / 180.f, 1.65f);
        // 对 RGB 三个颜色分量分别进行线性插值。
        Color4F paint(dusk.r + (low.r - dusk.r) * fade, dusk.g + (low.g - dusk.g) * fade,
                      dusk.b + (low.b - dusk.b) * fade, 1);
        ink->drawSolidRect({0, 664.f - index * 2}, {1100, 666.f - index * 2}, paint);
    }
    // 通过固定的取模公式生成星星的分布位置。
    for (int index = 1; index < 144; ++index) {
        const Vec2 point(9.f + index * 283 % 1081, 385.f + index * index * 47 % 273);
        // 避开画面左上方的一部分区域，防止星星遮挡标题。
        if (point.x < 475 && point.y > 576) {
            continue;
        }
        ink->drawDot(point, .65f + (index % 4) * .33f, tint(0xffedcb, .36f + (index % 5) * .1f));
        // 每隔 13 个星星绘制一个较明显的闪光图形。
        if (index % 13 == 0) {
            gem(ink, point, 4.5f, 0xffe0ab);
        }
    }
    // 根据场景确定月亮或太阳的位置，再绘制外部光晕和圆形主体。
    const Vec2 moon = camping ? Vec2(725, 552) : Vec2(925, 525);
    halo(ink, moon, camping ? 112.f : 139.f, 0xffbe80, .038f);
    ink->drawSolidCircle(moon, camping ? 54.f : 81.f, 0, 84, tint(camping ? 0xffefd4 : 0xffdb9e));
    // 绘制半透明的细长云层。
    for (int index = 0; index < 19; ++index) {
        const float width = 32.f + index * 47 % 165;
        const float start = 12.f + index * 197 % 900;
        const float level = 405.f + index * 57 % 137;
        ink->drawTriangle({start, level}, {start + width, level + 6},
                          {start + width * .63f, level + 11},
                          tint(camping ? 0xc6e4ff : 0xffccaa, .17f));
    }
    // 绘制地平线下方的底色。
    ink->drawSolidRect({0, 0}, {1100, 306}, tint(horizon));
    // 绘制远处的第一层山峰。
    for (int index = 0; index < 8; ++index) {
        peak(ink, {index * 168.f, 370.f + index * 93 % 121}, 276, camping ? 0x476588 : 0x92617b,
             camping ? 0x32466b : 0x694966, camping ? 0xa7bcd5 : 0xffbc9c);
    }
    // 绘制颜色更深、位置更靠前的第二层山峰。
    for (int index = 0; index < 10; ++index) {
        peak(ink, {index * 127.f, 277.f + index * 79 % 115}, 230, 0x384669, 0x293756, 0x72748b);
    }
    // 绘制前景森林底色。
    ink->drawSolidRect({0, 0}, {1100, 226}, tint(0x243650));
    // 绘制远处的第一层山峰。
    // 利用正弦和余弦函数生成起伏地形，再沿地形绘制松树。
    for (int index = 0; index < 84; ++index) {
        const float along = index * 13.5f;
        const float level = 218 + 49 * std::cos(along * .01f) + 23 * std::sin(along * .018f);
        ink->drawSolidRect({along, 0}, {along + 14, level + 15}, tint(0x192d46));
        pine(ink, {along, level}, 44.f + index * 77 % 73, 0x192d46, 0x203a51);
    }
    // 绘制最前方的深色树木，增强景深效果。
    for (int index = 0; index < 43; ++index) {
        pine(ink, {26.f * index, 45}, 75.f + index * 49 % 123, 0x0e192d, 0x13233b);
    }
}
// 绘制尖塔建筑，包括塔身、屋顶、明暗两面和发光的窗户。
inline void spireTower(DrawNode* ink, float center, float base, float height, float wide) {
    // 计算塔身顶部（屋顶起始处）的高度。
    const float roof = base + height * .69f;
    // 绘制塔身以及侧面的阴影或亮面。
    ink->drawSolidRect({center - wide, base}, {center + wide, roof}, tint(0x171934));
    ink->drawSolidRect({center - wide, base}, {center - .3f * wide, roof}, tint(0x51324b));
    // 绘制尖形屋顶。
    ink->drawTriangle({center - wide * 1.25f, roof}, {center + wide * 1.25f, roof},
                      {center, base + height}, tint(0x17172e));
    ink->drawTriangle({center - wide * 1.25f, roof}, {center - .4f * wide, roof},
                      {center, base + height}, tint(0x943f50));
    ink->drawSegment({center - wide, roof}, {center + wide, roof}, 1.6f, tint(0xffb368));
    // 每隔一定高度绘制一个发光窗口。
    for (float level = roof - 16; level > base; level -= 24) {
        ink->drawSolidRect({center - 2, level}, {center + 2, level + 9}, tint(0xffb158));
    }
}

// 根据地图层号 row 和路线列号 lane 获取该节点在场景中的实际绘制坐标。
inline Vec2 landmark(int row, int lane) {
    // 五层、每层三列的固定屏幕坐标；最后一层只有中间列有效。
    const Vec2 points[][3] = {{{124, 153}, {98, 325}, {146, 490}},
                              {{308, 179}, {330, 346}, {302, 525}},
                              {{521, 159}, {503, 314}, {545, 478}},
                              {{724, 184}, {742, 353}, {710, 522}},
                              {{0, 0}, {952, 363}, {0, 0}}};
    return points[row][lane];
}

// 在两个地图节点之间绘制弯曲的虚线路径；crossed 表示已走过，next 表示可前进。
inline void road(DrawNode* ink, Vec2 first, Vec2 last, bool crossed, bool next) {
    // 已走过的路线为青色，可前进路线为金色，其他路线为浅色。
    const auto color = tint(crossed ? 0x70ffe4
                            : next  ? 0xffda7e
                                    : 0xffedc0,
                            next || crossed ? 1.f : .73f);
    const float radius = next || crossed ? 3.6f : 2.45f;
    // 根据两个节点的距离计算需要绘制多少个路径点。
    const int steps = static_cast<int>(first.distance(last) / 13.f);
    for (int step = 1; step < steps; ++step) {
        const float progress = static_cast<float>(step) / steps;
        // 线性插值得到两点之间的当前位置。
        Vec2 dot = first.lerp(last, progress);
        // 正弦函数让路径在中间略微下弯。
        dot.y -= 16 * std::sin(progress * 3.141593f);
        // 先绘制较大的深色底点，再绘制彩色中心点。
        ink->drawDot(dot, radius + 1.7f, tint(0x130e25, .62f));
        ink->drawDot(dot, radius, color);
    }
}

// 按照节点类型绘制相应标志：休息营火、首领王冠、普通或精英敌人图标。
inline void emblem(DrawNode* ink, Campaign::Node kind, unsigned color) {
    // 休息节点：绘制火焰和交叉木柴的标志。
    if (kind == Campaign::Rest) {
        ink->drawTriangle({-16, -6}, {0, -14}, {5, 20}, tint(0xff8b44));
        ink->drawTriangle({-5, -11}, {14, -7}, {10, 9}, tint(0xffb146));
        gem(ink, {0, -4}, 11, 0xffea90);
        ink->drawSegment({-15, -12}, {15, -16}, 2, tint(color));
        ink->drawSegment({15, -12}, {-15, -16}, 2, tint(color));
        // 首领节点：绘制王冠和宝石装饰。
    } else if (kind == Campaign::Boss) {
        shape(ink, color, {{-15, -9}, {-21, 12}, {0, 2}, {21, 12}, {15, -9}});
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
        shape(ink, color, {{-13, 9}, {0, 15}, {13, 9}, {12, -6}, {0, -16}, {-12, -6}});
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
    parent->addChild(menu, 5);
    return item;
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
        shape(ink, 0x18192d, {{-90, -23}, {-56, 65}, {40, 75}, {107, 8}, {148, -228}, {-13, -208}});
        shape(ink, 0x332540, {{-90, -23}, {-56, 65}, {-25, 47}, {-47, -130}});
        spireTower(ink, -63, 24, 141, 14);
        spireTower(ink, 48, 24, 169, 18);
        spireTower(ink, -12, 35, 223, 23);
        spireTower(ink, -33, 13, 115, 16);
        spireTower(ink, 17, 17, 105, 15);
        shape(ink, 0xb44342, {{-12, 223}, {-12, 205}, {-66, 214}});
        pine(ink, {69, -11}, 99, 0x101b31, 0x283048);
        // 其他节点使用浮岛地形和松树作为装饰。
    } else {
        shape(ink, 0x181e32, {{-59, -18}, {-33, 4}, {23, 3}, {58, -13}, {36, -51}, {-14, -69}});
        shape(ink, 0x3c3550, {{-59, -18}, {-20, -36}, {-14, -69}});
        shape(ink, 0x413d53, {{28, -29}, {58, -13}, {36, -51}, {20, -60}});
        pine(ink, {-39, -16}, 49.f + row * 4, 0x102b38, 0x396263);
        pine(ink, {39, -16}, 42.f + lane * 6, 0x13263a, 0x31505b);
    }
    // 可进入的节点和当前位置增加发光、呼吸缩放效果。
    if (canEnter || isCurrent) {
        auto glow = brush(scene, point);
        halo(glow, {}, 52, borderColor, .062f);
        glow->drawCircle({}, 36, 0, 48, false, tint(borderColor));
        pulse(glow, .87f, 1.12f);
        ink = brush(scene, point);
        if (kind != Campaign::Boss) {
            gem(ink, {0, 49}, 8, borderColor);
        }
    }
    // 绘制节点外圈、边框和内部底色。
    ink->drawSolidCircle({}, 32, 0, 44, tint(0x091220));
    ink->drawSolidCircle({}, 30, 0, 44, tint(borderColor));
    ink->drawSolidCircle({}, canEnter ? 26.f : 28.f, 0, 44,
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
    const float width = isCurrent ? 58.f : 42.f;
    shape(ink, canEnter ? 0xffd17a : 0x101a2c,
          {{-width, -42},
           {-width + 8, -27},
           {width - 8, -27},
           {width, -42},
           {width - 8, -56},
           {-width + 8, -56}});
    // 当前位置显示专用文字，否则显示传入的节点标题。
    caption(scene, isCurrent ? u8"当前位置" : title, 20, point + Vec2(0, -41),
            canEnter ? 0x281925 : borderColor);
}
// 绘制场景顶部标题、副标题及装饰图案。
inline void heading(Node* scene, const std::string& title, const std::string& subtitle) {
    // 创建左上角标题装饰的绘图节点。
    auto ink = brush(scene, {54, 614});
    ink->drawCircle({}, 23, 0, 48, false, tint(0xe7b870));
    gem(ink, {}, 32, 0xffd890);
    gem(ink, {}, 24, 0x241f40);
    gem(ink, {}, 10, 0xffe3b3);
    // 绘制主标题，将锚点设为左侧中心，便于排列文字。
    auto name = caption(scene, title, 32, {94, 616});
    name->setAnchorPoint({0, .5f});
    // 副标题放在主标题右侧，位置根据主标题宽度计算。
    auto detail =
        caption(scene, subtitle, 20, {94 + name->getContentSize().width + 20, 613}, 0xffcb8c);
    detail->setAnchorPoint({0, .5f});
    // 绘制顶部横向装饰线。
    ink->drawSegment({-54, 51}, {1046, 51}, 1, tint(0xe8b674, .56f));
}

// 绘制冒险地图的背景、节点之间的路线和底部状态栏。
inline void valley(Node* scene, const Campaign& route, int maximum, size_t cards) {
    // 绘制地图背景和当前层数标题。
    sky(scene, false);
    heading(scene, u8"灰烬之塔", u8"第 " + std::to_string(route.floor + 1) + u8" / 5 层");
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
    ink->drawSolidRect({0, 0}, {1100, 63}, tint(0x0c1424));
    ink->drawSegment({0, 63}, {1100, 63}, 1, tint(0xbe9860));
    gem(ink, {38, 31}, 13, 0xf17e77);
    // 显示当前生命值及最大生命值。
    caption(scene, u8"生命  " + std::to_string(route.hp) + " / " + std::to_string(maximum), 21,
            {123, 31});
    // 显示牌组数量、获胜次数和前进提示。
    caption(scene,
            u8"牌组  " + std::to_string(cards) + u8" 张     胜利  " +
                std::to_string(route.victories) + u8" 场",
            20, {351, 31}, 0xc5d3e7);
    caption(scene, u8"点击金色路标前进   →", 21, {927, 31}, 0xffd382);
}

// 使用多边形、线条和光晕绘制营地的帐篷。
inline void tent(DrawNode* ink) {
    // 使用相互覆盖的多边形绘制帐篷的屋面、入口和明暗区域。
    shape(ink, 0x7d3841, {{722, 253}, {811, 413}, {945, 388}, {1022, 247}});
    shape(ink, 0xb55443, {{811, 413}, {945, 388}, {971, 329}, {861, 324}});
    shape(ink, 0xe88148, {{700, 251}, {811, 413}, {909, 234}});
    shape(ink, 0x3b2032, {{726, 248}, {810, 397}, {881, 239}});
    shape(ink, 0x99463a, {{737, 248}, {807, 371}, {853, 242}});
    shape(ink, 0xffb65a, {{737, 248}, {777, 316}, {799, 244}});
    shape(ink, 0x5b2b3e, {{810, 397}, {881, 239}, {852, 242}, {808, 313}});
    // 绘制帐篷上的重复装饰图案。
    for (int index = 0; index < 5; ++index) {
        const float along = index * 19.f;
        ink->drawTriangle({831 + along, 376}, {848 + along, 373}, {853 + along, 355},
                          tint(0xffbe6f));
    }
    // 绘制帐篷支撑杆、绳索等细节。
    ink->drawSegment({805, 424}, {921, 220}, 3, tint(0x3d2731));
    ink->drawSegment({816, 426}, {690, 228}, 3, tint(0x733b32));
    ink->drawSegment({810, 414}, {655, 228}, 1, tint(0xf7a759));
    ink->drawSegment({660, 239}, {652, 219}, 3, tint(0x47242e));
    ink->drawSegment({735, 273}, {735, 317}, 1, tint(0x241b29));
    // 绘制帐篷的暖色灯光及光晕。
    ink->drawSolidRect({725, 253}, {745, 281}, tint(0x402335));
    ink->drawSolidRect({728, 258}, {742, 277}, tint(0xffdf86));
    halo(ink, {735, 267}, 46, 0xffae3e, .06f);
}
// 绘制一层火焰，并让火焰反复缩放、摆动，模拟燃烧效果。
inline void flame(Node* scene, Vec2 foot, float height, float bend, unsigned shade, float period) {
    // 创建火焰绘图节点，并确定其底部位置。
    auto fire = brush(scene, foot, 2);
    // 将相对坐标换算成火焰的局部坐标；bend 表示随高度变化的横向偏移。
    const auto at = [=](float along, float up) {
        return Vec2(along * height + bend * up, up * height);
    };
    // 使用多边形绘制火焰的主体。
    shape(fire, shade,
          {at(-.25f, .24f), at(0, 0), at(.26f, .15f), at(.18f, .48f), at(-.08f, .66f)});
    shape(fire, shade, {at(-.08f, .3f), at(.18f, .48f), at(-.04f, 1), at(-.09f, .61f)});
    // 循环执行动画，改变火焰的形状或旋转角度。
    fire->runAction(RepeatForever::create(Sequence::create(
        ScaleTo::create(period, 1.12f, .72f), ScaleTo::create(period * .74f, .92f, 1.05f),
        ScaleTo::create(period * .8f, 1, .9f), ScaleTo::create(period, 1, 1), nullptr)));
    // 循环执行动画，改变火焰的形状或旋转角度。
    fire->runAction(RepeatForever::create(Sequence::create(
        RotateTo::create(period * 1.3f, 6), RotateTo::create(period * 1.7f, -7), nullptr)));
}

// 绘制完整营火，包括地面光照、石头、木材、火焰和飞散的火星。
inline void campfire(Node* scene) {
    // 创建营火照明层，绘制光晕并添加脉动效果。
    auto light = brush(scene, {550, 259}, 1);
    light->setName("firelight");
    halo(light, {}, 234, 0xff6722, .05f);
    halo(light, {0, -52}, 199, 0xff902d, .065f, .27f);
    pulse(light, .31f, 1.075f);
    // 创建绘制营火底部木材和石头的节点。
    auto ink = brush(scene, {550, 223}, 2);
    // 用三角函数沿椭圆排列十二块石头。
    for (int index = 0; index < 12; ++index) {
        const float angle = index * .5236f;
        const Vec2 spot(104 * std::cos(angle), 25 * std::sin(angle) - 14);
        ink->drawSolidCircle(spot, 20, 0, 7, 1, .72f, tint(0x352135));
        ink->drawSolidCircle(spot + Vec2(0, 6), 19, 0, 7, 1, .55f, tint(0x965044));
    }
    // 绘制交叉的木柴及其截面。
    for (float side : {1.f, -1.f}) {
        const Vec2 end(side * 65, -16);
        ink->drawSegment({-side * 57, 12}, end, 13, tint(0x522534));
        ink->drawDot(end, 11, tint(0xd26c39));
        ink->drawDot(end, 6, tint(0x873337));
    }
    // 绘制多个大小、颜色和摆动周期不同的火焰，叠加成完整营火。
    flame(scene, {518, 219}, 102, -15, 0xf65022, .22f);
    flame(scene, {556, 215}, 147, 15, 0xff6825, .19f);
    flame(scene, {589, 220}, 86, 8, 0xff8b27, .27f);
    flame(scene, {548, 215}, 115, -11, 0xffb12c, .17f);
    flame(scene, {569, 217}, 80, 6, 0xffda55, .225f);
    flame(scene, {540, 215}, 64, 8, 0xfff4a3, .24f);
    // 创建 34 个火星，每个火星具有独立的起始位置和动画周期。
    for (int index = 0; index < 34; ++index) {
        const Vec2 start(513.f + index * 17 % 78, 254.f + index * 7 % 46);
        auto spark = brush(scene, start, 3);
        gem(spark, {}, 2.f + index % 4, index % 2 ? 0xffad38 : 0xffeea1);
        // 为每个火星设置不同的飞行时间。
        const float duration = 1.3f + index * .037f;
        spark->runAction(RepeatForever::create(Sequence::create(
            DelayTime::create(index * .065f),
            // Spawn 同时执行移动和缩小，模拟火星上升后消失。
            Spawn::create(
                MoveBy::create(duration, {-51.f + index * 23 % 127, 103.f + index * 13 % 115}),
                ScaleTo::create(duration, .05f), nullptr),
            // 将火星放回初始位置、恢复大小，再继续循环。
            Place::create(start), ScaleTo::create(.01f, 1), nullptr)));
    }
}

// 绘制休息场景，包括背景、角色休息动画、营火和生命值恢复提示。
inline void campsite(Node* scene, TowerRole role, int current, int maximum, int heal) {
    // 使用营地的背景配色，绘制休息场景标题。
    sky(scene, true);
    heading(scene, u8"松林营火", u8"休整一晚，明日再出发");
    auto ink = brush(scene);
    // 在两侧绘制不同高度的背景松树。
    for (int index = 0; index < 10; ++index) {
        const float side = index % 2 ? 1.f : -1.f;
        pine(ink, {550 + side * (544 - index * 26), 195}, 444.f - index * 29, 0x0d1c30, 0x193246);
    }
    // 绘制营地地面与暖色的营火照明。
    shape(ink, 0x171729, {{0, 0}, {0, 280}, {550, 238}, {1100, 270}, {1100, 0}});
    halo(ink, {548, 221}, 510, 0x9c4839, .091f, .23f);
    // 在两侧绘制不同高度的背景松树。
    // 通过固定的取模公式绘制地面细节。
    for (int index = 0; index < 100; ++index) {
        const Vec2 base(index * 247 % 1087 + 5.f, 117.f + index * 41 % 119);
        ink->drawSegment(base, base + Vec2(3.f + index % 13, 2), 1.3f, tint(0xee8050, .22f));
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
    for (int index = 0; index < 14; ++index) {
        pine(ink, {index % 2 ? 1090.f - index * 12 : 12.f + index * 12, 70}, 230.f - index * 13,
             0x0b1220, 0x112031);
    }
    // 根据选择的角色，创建其休息姿态的绘图节点。
    battle::actor(scene,battle::heroLook(role),battle::Motion::Rest,false);
    // 按名称取得角色节点，调整位置、大小并播放循环休息动画。
    auto hero = scene->getChildByName("hero");
    hero->setPosition(309, 210);
    hero->setScale(1.16f);
    hero->runAction(RepeatForever::create(
        Sequence::create(EaseSineInOut::create(RotateTo::create(1.8f, 6)),
                         EaseSineInOut::create(RotateTo::create(1.8f, 1)), nullptr)));
    // 绘制动态营火。
    campfire(scene);
    // 创建底部休息提示框的绘制节点。
    auto bar = brush(scene, {550, 79}, 2);
    shape(bar, 0xffd280, {{-161, 0}, {-139, 32}, {139, 32}, {161, 0}, {139, -32}, {-139, -32}});
    shape(bar, 0x743926, {{-156, 0}, {-137, 29}, {137, 29}, {156, 0}, {137, -29}, {-137, -29}});
    gem(bar, {-130, 0}, 8, 0xffcf78);
    gem(bar, {130, 0}, 8, 0xffcf78);
    // 显示当前生命值和最大生命值。
    caption(scene, u8"生命  " + std::to_string(current) + " / " + std::to_string(maximum), 22,
            {550, 151})
        ->setName("health");
    // 先绘制血条背景，再按照当前生命值比例填充绿色血条。
    bar->drawSolidRect({-128, 45}, {128, 53}, tint(0x472e3e));
    // 计算血条已填充范围的右端坐标；血条总宽度为 256。
    const float fill = -128 + 256.f * current / maximum;
    bar->drawSolidRect({-128, 45}, {fill, 53}, tint(0x54ccac));
    // 若可以回血，用黄色区域标出即将恢复的生命值。
    if (heal > 0) {
        bar->drawSolidRect({fill, 45}, {fill + 256.f * heal / maximum, 53}, tint(0xffcc77));
        // 创建回血动画所用的独立绿色区域，初始横向缩放为 0。
        auto recovery = brush(scene, {550 + fill, 124}, 2);
        recovery->setName("recovery");
        recovery->drawSolidRect({0, 0}, {256.f * heal / maximum, 8}, tint(0x54ccac));
        recovery->setScaleX(0);
    }
    // 根据是否能够回血，显示恢复生命提示或满血提示。
    auto prompt = caption(
        scene,
        heal > 0 ? u8"休息  ·  恢复 " + std::to_string(heal) + u8" 生命" : u8"满血  ·  继续前进",
        23, {550, 79});
    prompt->setName("restCaption");
}
}
