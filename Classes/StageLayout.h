#pragma once

#include "cocos2d.h"
#include <algorithm>
#include <cmath>

// 两套坐标系沿用原稿的设计单位，均与设备像素无关。
namespace stage {
// 参数来源约定：布局基准、调色板、动画节奏和手绘轮廓取自重构前的各页实现。
// 没有原始设计说明的值按原有取值保留，不从相近数字推测比例。坐标和长度用设计单位，
// 时间用秒，透明度按接口取 0 到 1 或 0 到 255，动画旋转用度，三角函数用弧度。
constexpr float kAppWidth = 480;   // 引擎设计分辨率，音乐面板按此比例适配
constexpr float kAppHeight = 320;
constexpr float kWidth = 1100;     // 冒险和联机共用的横向画布
constexpr float kHeight = 700;
constexpr float kCenterX = kWidth / 2;
constexpr float kCenterY = kHeight / 2;

// 所有字号以设计画布为基准，由场景整体等比缩放。沿用原版中文排版，
// 小字用于狭窄的状态栏，正文与按钮逐级放大，独立页面的标题在各页单独定义。
namespace font {
constexpr int footnote = 13, compactHint = 14, logTitle = 15;
constexpr int note = 16, compact = 17, hint = 18, detail = 19;
constexpr int body = 20, emphasis = 21, control = 22, button = 23;
constexpr int heading = 24, section = 26, cardTitle = 28;
constexpr int pageTitle = 36, banner = 46;
}

// 文字与血条共用原稿 RGB 色值。Color4B 最后一个分量为不透明度。
// 浮字和常驻状态使用不同明度，确保伤害、格挡、毒层在深色背景上能区分。
namespace ink {
const cocos2d::Color3B title{235, 204, 143};
const cocos2d::Color3B body{230, 235, 245};
const cocos2d::Color3B warning{255, 160, 130};
const cocos2d::Color3B damage{255, 150, 130};
const cocos2d::Color3B hurt{255, 140, 120};
const cocos2d::Color3B armor{120, 210, 255};
const cocos2d::Color3B poison{155, 220, 140};
const cocos2d::Color3B energy{130, 216, 242};
const cocos2d::Color3B playerStats{147, 212, 248};
const cocos2d::Color3B enemyStats{236, 194, 163};
const cocos2d::Color3B intent{255, 185, 138};
const cocos2d::Color3B logHeading{110, 124, 146};
const cocos2d::Color3B logLine{179, 194, 211};
const cocos2d::Color4B barTrack{54, 60, 76, 255};
const cocos2d::Color4B playerHealth{96, 203, 181, 255};
const cocos2d::Color4B enemyHealth{239, 118, 106, 255};
}

// 首尾元素之间只有 count - 1 个间隔，偶数张牌也能关于中线对称。
constexpr float rowX(int index, int count, float pitch) {
    return kCenterX + (index - (count - 1) * .5f) * pitch;
}

// 横向重复景物从 x=0 开始，覆盖到右边界或其外的第一个锚点。
// 先向上取整得到间隔数，再加左端第一个元素。调用者可按原图裁掉或补画边缘。
constexpr int coverCount(float pitch) {
    const int intervals = static_cast<int>(kWidth / pitch);
    return intervals + (intervals * pitch < kWidth ? 1 : 0) + 1;
}

inline void fit(cocos2d::Layer* layer) {
    auto director = cocos2d::Director::getInstance();
    const auto size = director->getVisibleSize();
    const float scale = std::min(size.width / kWidth, size.height / kHeight);
    layer->setAnchorPoint(cocos2d::Vec2::ZERO);
    layer->setIgnoreAnchorPointForPosition(true);
    layer->setScale(scale);
    layer->setPosition(director->getVisibleOrigin() + cocos2d::Vec2(
        (size.width - kWidth * scale) / 2, (size.height - kHeight * scale) / 2));
}

// 颜色按原稿的 RGB 起点与各通道增量保存，避免先算终点再相减导致浮点舍入变化。
// 进度由各场景决定，选角页从两端向中间变亮，结算页从天空向地平线渐变。
struct Gradient {
    float red, green, blue;
    float redGain, greenGain, blueGain;

    cocos2d::Color4F sample(float progress) const {
        return {red + redGain * progress, green + greenGain * progress,
                blue + blueGain * progress, 1};
    }
};

// 反复取模的装饰序列：从起点出发，每次前进 stride，越过 span 就折回。
// 步长是原画面选定的排布参数，横纵取不同值来错开元素。改步长会重排整片风景。
// 这里只按序号取样，不消耗游戏随机数，重绘后星点和山峰仍在同一位置。
struct Pattern {
    float origin;  // 最小坐标或尺寸，单位与调用处相同
    int span;      // 可取整数偏移为 [0, span)，必须为正
    int stride;    // 序号每加一前进多少，和 span 互质时可走完全部余数

    constexpr float sample(int index) const {
        return origin + (index * stride) % span;
    }
};

// 等分一周。按各图稿原来的小数精度取整，防止误差随圆周序号累积后改变顶点。
inline float angleStep(int count, double precision) {
    constexpr double kFullTurn = 6.283185307179586;
    return static_cast<float>(std::round(kFullTurn / count * precision) / precision);
}

// 地图和结算共用顶部留白，向下逐条绘制天空，每条高两个设计单位。
constexpr float kSkyTop = kHeight - 34;
constexpr float kBandHeight = 2;

// 卡面、发光框、拖动中的牌和浮字依次覆盖；联机浮字还要盖住联机提示。
constexpr int kPanelLayer = 1;
constexpr int kPortraitLayer = 2;
constexpr int kCaptionLayer = 3;
constexpr int kCardLayer = 4;
constexpr int kGlowLayer = kCardLayer + 1;
constexpr int kDragLayer = 7;
constexpr int kFeedbackLayer = kDragLayer + 1;
constexpr float kBarHeight = 8;  // 细血条，给名称和状态文字留出纵向空间
constexpr int kRecentEvents = 3; // 战场上只展示最近三条，完整日志另行分页
}  // namespace stage
