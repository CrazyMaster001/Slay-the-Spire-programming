//定义选择地图时的界面

//头文件保护
#ifndef MAP_MENU_SCENE_H
#define MAP_MENU_SCENE_H

#include "cocos2d.h"

class MapMenuScene : public cocos2d::Scene
{
    public:
        static cocos2d::Scene* createScene();
        virtual bool init();   //初始化页面
        CREATE_FUNC(MapMenuScene);
};



#endif