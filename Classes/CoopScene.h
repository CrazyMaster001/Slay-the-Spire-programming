#pragma once

// 双人合作模式的场景入口。
//
// 界面全部实现在 CoopScene.cpp 里，这里只暴露一个创建函数，
// 和单机使用的 MapMenuScene::createScene() 保持同一种调用方式。

#include "cocos2d.h"

namespace coop {

// 创建双人合作场景。主界面的「双人合作」按钮会调用它。
cocos2d::Scene* createCoopScene();

}  // namespace coop
