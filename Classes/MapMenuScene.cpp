#include "MapMenuScene.h"

USING_NS_CC;

Scene* MapMenuScene::createScene()
{
    return MapMenuScene::create();
}

bool MapMenuScene::init()
{
    if(!Scene::init())
    {
        return false;
    }

    auto visibleSize = Director::getInstance() -> getVisibleSize();
    auto origin = Director::getInstance() -> getVisibleOrigin();

    auto background = Sprite::create("MapMenu.jpg");
    if(background == nullptr)
    {
        CCLOG("Failed to load MapMenu.jpg");
        return false;
    }

    background -> setPosition(Vec2(
        origin.x + visibleSize.width / 2,
        origin.y + visibleSize.height / 2
    ));

    auto imageSize = background -> getContentSize();
    background -> setScaleX(visibleSize.width / imageSize.width);
    background -> setScaleY(visibleSize.height / imageSize.height);

    this -> addChild(background,0);

    //标题
    auto title = Label::createWithTTF(
    "地图目录",
    "/System/Library/Fonts/STHeiti Medium.ttc",
    28
);

     title->setPosition(Vec2(
        origin.x + visibleSize.width / 2,
        origin.y + visibleSize.height / 1.1
    ));
    this->addChild(title, 1);

    return true;
}





