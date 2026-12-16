#include "HelloWorldScene.h"
#include "SimpleAudioEngine.h"
#include "MapMenuScene.h"
#include "CoopScene.h"
#include "UIFont.h"
#include "ui/CocosGUI.h"
void startBackgroundMusic();
void showMusicSettings();

USING_NS_CC;

Scene* HelloWorld::createScene()
{
    return HelloWorld::create();
}

// Print useful error message instead of segfaulting when files are not there.
static void problemLoading(const char* filename)
{
    printf("Error while loading: %s\n", filename);
    printf("Depending on how you compiled you might have to add 'Resources/' in front of filenames in HelloWorldScene.cpp\n");
}

// on "init" you need to initialize your instance
bool HelloWorld::init()
{
    //////////////////////////////
    // 1. super init first
    if ( !Scene::init() )
    {
        return false;
    }

    auto visibleSize = Director::getInstance()->getVisibleSize();
    Vec2 origin = Director::getInstance()->getVisibleOrigin();

    /////////////////////////////
    // 2. add a menu item with "X" image, which is clicked to quit the program
    //    you may modify it.

    // add a "close" icon to exit the progress. it's an autorelease object
    auto closeItem = MenuItemImage::create(
                                           "CloseNormal.png",
                                           "CloseSelected.png",
                                           CC_CALLBACK_1(HelloWorld::menuCloseCallback, this));

    if (closeItem == nullptr ||
        closeItem->getContentSize().width <= 0 ||
        closeItem->getContentSize().height <= 0)
    {
        problemLoading("'CloseNormal.png' and 'CloseSelected.png'");
    }
    else
    {
        float x = origin.x + visibleSize.width - closeItem->getContentSize().width/2;
        float y = origin.y + closeItem->getContentSize().height/2;
        closeItem->setPosition(Vec2(x,y));
    }

    // create menu, it's an autorelease object
    auto menu = Menu::create(closeItem, NULL);
    menu->setPosition(Vec2::ZERO);
    this->addChild(menu, 1);

    /////////////////////////////
    // 3. add your codes below...

    // add a label shows "Hello World"
    // create and initialize a label

    auto label = Label::createWithTTF("Game Test", "fonts/Marker Felt.ttf", 24);
    if (label == nullptr)
    {
        problemLoading("'fonts/Marker Felt.ttf'");
    }
    else
    {
        // position the label on the center of the screen
        label->setPosition(Vec2(origin.x + visibleSize.width/2,
                                origin.y + visibleSize.height - label->getContentSize().height));

        // add the label as a child to this layer
        this->addChild(label, 1);
    }

    // add "HelloWorld" splash screen"
    auto sprite = Sprite::create("MainInterface.jpeg");
    if (sprite == nullptr)
    {
        problemLoading("'MainInterface.jpeg'");
    }
    else
    {
        // position the sprite on the center of the screen
        sprite->setPosition(Vec2(visibleSize.width/2 + origin.x, visibleSize.height/2 + origin.y));

        // add the sprite as a child to this layer
        this->addChild(sprite, 0);
    }

    // 从底部向上排列，按完整的按钮点击区域预留间距。
    const Size buttonSize(240.0f, 80.0f);
    const float centerX = origin.x + visibleSize.width / 2.0f;
    const float gap = 6.0f;
    const float musicCenterY = origin.y + 4.0f + buttonSize.height / 2.0f;
    const float coopCenterY = musicCenterY + buttonSize.height + gap;
    const float chooseCenterY = coopCenterY + buttonSize.height + gap;

    auto button = ui::Button::create("Button-01-ChooseMap.png");

    // 设置按钮上的文字
    // 使用与平台匹配的系统字体名，避免写死某一平台的字体路径导致其他平台中文不显示
    button->setTitleFontName(uiFontName());
    button->setTitleFontSize(28);
    button->setTitleText("选择关卡");
    button->setTitleColor(Color3B::BLACK);

    // 设置按钮大小，图片会适配这个尺寸
    button->ignoreContentAdaptWithSize(false);
    button->setContentSize(buttonSize);
    button->setPosition(Vec2(centerX, chooseCenterY));

    // 按下时显示缩放反馈
    button->setPressedActionEnabled(true);

    // 点击后跳转到地图选择场景
    button->addClickEventListener([](Ref* sender)
    {
        auto scene = MapMenuScene::createScene();

        if (scene != nullptr)
        {
            Director::getInstance()->replaceScene(scene);
        }
    });

    this->addChild(button, 2);

    auto coopButton = ui::Button::create("Button-01-ChooseMap.png");

    coopButton->setTitleFontName(uiFontName());
    coopButton->setTitleFontSize(24);
    coopButton->setTitleText("双人合作");
    coopButton->setTitleColor(Color3B::BLACK);
    coopButton->ignoreContentAdaptWithSize(false);
    coopButton->setContentSize(buttonSize);

    coopButton->setPosition(Vec2(centerX, coopCenterY));

    coopButton->setPressedActionEnabled(true);

    // 点击后进入联机场景，由玩家选择创建房间或加入房间。
    coopButton->addClickEventListener([](Ref*) {
        auto scene = coop::createCoopScene();
        if (scene != nullptr) {
            Director::getInstance()->replaceScene(scene);
        }
    });

    this->addChild(coopButton, 2);

    auto musicButton = ui::Button::create("Button-01-ChooseMap.png");

    musicButton->setTitleFontName(uiFontName());
    musicButton->setTitleFontSize(24);
    musicButton->setTitleText("音乐设置");
    musicButton->setTitleColor(Color3B::BLACK);
    musicButton->ignoreContentAdaptWithSize(false);
    musicButton->setContentSize(buttonSize);

    musicButton->setPosition(Vec2(centerX, musicCenterY));

    musicButton->setPressedActionEnabled(true);
    musicButton->addClickEventListener([](Ref*) {
        showMusicSettings();
    });

    this->addChild(musicButton, 2);

    return true;
}


void HelloWorld::menuCloseCallback(Ref* pSender)
{
    //Close the cocos2d-x game scene and quit the application
    Director::getInstance()->end();

    /*To navigate back to native iOS screen(if present) without quitting the application  ,do not use Director::getInstance()->end() as given above,instead trigger a custom event created in RootViewController.mm as below*/

    //EventCustom customEndEvent("game_scene_close_event");
    //_eventDispatcher->dispatchEvent(&customEndEvent);


}
