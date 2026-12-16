#include "HelloWorldScene.h"
#include "CoopScene.h"
#include "MapMenuScene.h"
#include "UIFont.h"
#include "ui/UIWidget.h"
#include <algorithm>
#include <array>

void showMusicSettings();

USING_NS_CC;

namespace {

using ui::Widget;
constexpr float kWidth = 132.0f;
constexpr float kHeight = 42.0f;
constexpr float kGap = 14.0f;
constexpr float kCloseSize = 30.0f;

enum class Icon { Map, Team, Music, Close };

// 叠放切角多边形，形成暗边、金属镶边和按钮面。
void drawPlate(DrawNode* draw, float w, float h, float inset, const Color4F& color)
{
    const float x = w * 0.5f - inset;
    const float y = h * 0.5f - inset;
    const float cut = 7.0f - inset * 0.6f;
    const Vec2 corners[] = {
        {-x + cut, -y}, {x - cut, -y}, {x, -y + cut}, {x, y - cut},
        {x - cut, y}, {-x + cut, y}, {-x, y - cut}, {-x, -y + cut}
    };
    draw->drawSolidPoly(corners, 8, color);
}

void drawIcon(DrawNode* draw, Icon icon, const Color4F& ink)
{
    auto line = [draw, ink](Vec2 a, Vec2 b) { draw->drawSegment(a, b, 1.0f, ink); };
    switch (icon) {
    case Icon::Map:
        // 折叠地图
        for (int i = 0; i < 4; ++i) {
            const float x = -9.0f + i * 6.0f;
            const float y = (i % 2 == 0) ? -1.5f : 1.5f;
            line({x, y - 7}, {x, y + 7});
            if (i < 3) {
                line({x, y - 7}, {x + 6, -y - 7});
                line({x, y + 7}, {x + 6, -y + 7});
            }
        }
        break;
    case Icon::Team:
        for (float x : {-5.0f, 5.0f}) {
            draw->drawSolidCircle({x, 4}, 3.5f, 0, 20, ink);
            const Vec2 shoulders[] = {
                {x - 4.5f, -7}, {x + 4.5f, -7}, {x + 4, -3},
                {x + 2, -1}, {x - 2, -1}, {x - 4, -3}
            };
            draw->drawSolidPoly(shoulders, 6, ink);
        }
        break;
    case Icon::Music:
        line({-4, -5}, {-4, 6});
        line({7, -3}, {7, 8});
        draw->drawSegment({-4, 5}, {7, 7}, 1.6f, ink);
        draw->drawSolidCircle({-6.5f, -5}, 3, 0, 20, 1.15f, 0.9f, ink);
        draw->drawSolidCircle({4.5f, -3}, 3, 0, 20, 1.15f, 0.9f, ink);
        break;
    case Icon::Close:
        line({-5, -5}, {5, 5});
        line({-5, 5}, {5, -5});
        break;
    }
}

Widget* makeButton(const char* title, Icon icon, const Widget::ccWidgetClickCallback& click)
{
    const bool close = icon == Icon::Close;
    const bool primary = icon == Icon::Map;
    const Size size = close ? Size(kCloseSize, kCloseSize) : Size(kWidth, kHeight);
    auto button = Widget::create();
    button->ignoreContentAdaptWithSize(false);
    button->setContentSize(size);
    button->setTouchEnabled(true);
    button->addClickEventListener(click);

    // 只缩放可见部分，手指移动时点击范围保持稳定。
    auto face = DrawNode::create();
    face->setPosition(size.width / 2, size.height / 2);
    button->addChild(face);
    drawPlate(face, size.width, size.height, 0, Color4F(0.10f, 0.06f, 0.09f, 1));
    drawPlate(face, size.width, size.height, 1.5f, Color4F(0.92f, 0.69f, 0.34f, 1));
    drawPlate(face, size.width, size.height, 3, primary
        ? Color4F(0.59f, 0.26f, 0.10f, 1) : Color4F(0.10f, 0.07f, 0.13f, 1));
    drawPlate(face, size.width, size.height, 4, primary
        ? Color4F(1.0f, 0.76f, 0.32f, 1) : Color4F(0.20f, 0.14f, 0.20f, 1));
    const float top = size.height / 2 - 4.5f;
    const float edge = size.width / 2 - 10;
    face->drawSegment({-edge, top}, {edge, top}, 0.55f, Color4F(1, 0.93f, 0.68f, 0.55f));

    auto glyph = DrawNode::create();
    glyph->setPositionX(close ? 0 : -41);
    drawIcon(glyph, icon, primary ? Color4F(0.28f, 0.13f, 0.09f, 1)
                                  : Color4F(1, 0.79f, 0.43f, 1));
    face->addChild(glyph);
    if (!close) {
        auto label = Label::createWithSystemFont(title, uiFontName(), 17);
        label->setTextColor(primary ? Color4B(66, 29, 21, 255) : Color4B(255, 240, 207, 255));
        label->setPosition(15, 0);
        face->addChild(label);
    }
    button->addTouchEventListener([button, face](Ref*, Widget::TouchEventType) {
        face->setScale(button->isHighlighted() ? 0.94f : 1.0f);
    });
    return button;
}

void layoutMenu(Sprite* background, const std::array<Widget*, 3>& buttons, Widget* close)
{
    auto director = Director::getInstance();
    const Size view = director->getVisibleSize();
    const Vec2 origin = director->getVisibleOrigin();
    const float centerX = origin.x + view.width / 2;

    // 使用精灵的实际尺寸，兼容各个平台的 contentScaleFactor。
    const Size image = background->getContentSize();
    background->setScale(std::max(view.width / image.width, view.height / image.height));
    background->setPosition(centerX, origin.y + view.height / 2);

    const bool stack = view.width < view.height;
    const float rowWidth = 3 * kWidth + 2 * kGap;
    const float scale = std::min(view.width / (stack ? kWidth + 32 : rowWidth + 32),
                                 view.height / 300.0f);
    for (int i = 0; i < 3; ++i) {
        const float x = stack ? 0 : (i - 1) * (kWidth + kGap);
        const float y = 15 + kHeight / 2 + (stack ? (2 - i) * (kHeight + kGap) : 0);
        buttons[i]->setScale(scale);
        buttons[i]->setPosition(Vec2(centerX + x * scale, origin.y + y * scale));
    }
    const float margin = (10 + kCloseSize / 2) * scale;
    close->setScale(scale);
    close->setPosition(origin + Vec2(view.width - margin, view.height - margin));
}

} // namespace

Scene* HelloWorld::createScene()
{
    return HelloWorld::create();
}

bool HelloWorld::init()
{
    if (!Scene::init()) return false;

    auto background = Sprite::create("MainInterface.jpeg");
    if (!background) {
        CCLOGERROR("Failed to load MainInterface.jpeg");
        return false;
    }
    addChild(background);

    // 仅在主界面使用 NO_BORDER，避免 SHOW_ALL 在宽屏上留下黑边。
    auto view = Director::getInstance()->getOpenGLView();
    const Size design = view->getDesignResolutionSize();
    const auto previousPolicy = view->getResolutionPolicy();
    auto setPolicy = [view, design](ResolutionPolicy policy) {
        if (view->getResolutionPolicy() != policy) {
            view->setDesignResolutionSize(design.width, design.height, policy);
        }
    };
    // 关卡和联机界面在创建时就读取可见尺寸，需要提前恢复原来的适配策略。
    auto openScene = [setPolicy, previousPolicy](Scene* (*create)()) {
        setPolicy(previousPolicy);
        if (auto scene = create()) {
            Director::getInstance()->replaceScene(scene);
        } else {
            setPolicy(ResolutionPolicy::NO_BORDER);
        }
    };

    const std::array<Widget*, 3> buttons = {{
        makeButton("选择关卡", Icon::Map, [openScene](Ref*) { openScene(MapMenuScene::createScene); }),
        makeButton("双人合作", Icon::Team, [openScene](Ref*) { openScene(coop::createCoopScene); }),
        makeButton("音乐设置", Icon::Music, [](Ref*) { showMusicSettings(); })
    }};
    for (auto button : buttons) addChild(button, 1);
    auto close = makeButton("", Icon::Close, CC_CALLBACK_1(HelloWorld::menuCloseCallback, this));
    addChild(close, 1);

    setOnEnterCallback([=]() {
        setPolicy(ResolutionPolicy::NO_BORDER);
        layoutMenu(background, buttons, close);
    });
    setOnExitCallback([=]() { setPolicy(previousPolicy); });
    auto resize = EventListenerCustom::create(Director::EVENT_PROJECTION_CHANGED, [=](EventCustom*) {
        layoutMenu(background, buttons, close);
    });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(resize, this);
    return true;
}

void HelloWorld::menuCloseCallback(Ref*)
{
    Director::getInstance()->end();
}
