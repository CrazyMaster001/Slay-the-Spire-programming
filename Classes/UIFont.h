#pragma once

#include "cocos2d.h"

// 界面统一使用的字体名。
//
// 各平台自带的中文黑体名称不同，写死单一名字会导致在其他平台上
// 中文显示为方块或直接不显示：
//   - Windows 上的 "Microsoft YaHei" 在 macOS 上没有，反之亦然。
//   - 也不能直接写死字体文件的绝对路径，那个路径只在一台机器上存在。
//
// 因此这里按编译目标平台返回本机系统自带的中文字体名，由引擎交给
// 系统字体渲染器处理，仓库中无需额外携带字体文件。
inline const char* uiFontName()
{
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    return "Microsoft YaHei";   // 微软雅黑，Windows 7 及以上自带
#elif CC_TARGET_PLATFORM == CC_PLATFORM_MAC
    return "PingFang SC";       // 苹方，macOS 10.11 及以上自带
#elif CC_TARGET_PLATFORM == CC_PLATFORM_IOS
    return "PingFang SC";
#elif CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
    return "sans-serif";        // Android 默认无衬线字体包含中文
#elif CC_TARGET_PLATFORM == CC_PLATFORM_LINUX
    return "Noto Sans CJK SC";  // 大多数发行版安装的中日韩字体
#else
    return "Arial";
#endif
}
