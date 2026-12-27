# 联机卡组构筑冒险

同济大学《程序设计范式》课程期末项目 · C++14 · Cocos2d-x 3.17.2

从十张初始牌出发，沿五层分支地图挑战首领。你可以独自爬塔，也可以和一名局域网队友轮流出牌。两人共用一条路线、面对同一个敌人，各自管理生命、能量、牌组和遗物。

[构建与启动](#构建与启动) · [单人冒险](#单人冒险) · [双人合作](#双人合作) · [代码导览](#代码导览) · [运行测试](#运行测试)

## 构建与启动

已有完整程序包时，Windows 用户在解压目录运行 `MyFirstGame.exe`，保留同目录下的 DLL 和 `Resources` 文件夹。macOS 用户打开 `MyFirstGame.app`。

从源码构建时，先获取仓库。仓库包含引擎源码和第三方库，后续命令均从仓库根目录执行。

```bash
git clone https://github.com/CrazyMaster001/Slay-the-Spire-programming.git
cd Slay-the-Spire-programming
```

### Windows

1. 在 Visual Studio Installer 中安装「使用 C++ 的桌面开发」，包含 MSVC x86 工具链和 Windows SDK。
2. 用 Visual Studio 打开 [proj.win32/MyFirstGame.sln](proj.win32/MyFirstGame.sln)。若提示重定目标，选择本机安装的 Windows SDK 和工具集。
3. 选择 **Release** 和 **Win32**，将 `MyFirstGame` 设为启动项目，生成解决方案。
4. 按 `Ctrl + F5` 运行，或打开 `proj.win32/Release.win32/MyFirstGame.exe`。

### macOS

开发环境为 macOS 26.5.1、Apple Clang 21.0.0、CMake 3.31.8 和 Ninja 1.13.2。安装 Xcode 命令行工具、CMake 3.31 和 Ninja，确保终端可以调用 `clang++`、`cmake` 和 `ninja`。

仓库中的 macOS 预编译库使用 x86_64 架构。Apple 芯片的 Mac 运行该版本时需要 Rosetta 2。

```bash
cmake -S . -B build/mac-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15
cmake --build build/mac-debug --target MyFirstGame -j 4
open build/mac-debug/bin/MyFirstGame/MyFirstGame.app
```

## 单人冒险

从主菜单进入 **选择关卡 → 开始冒险**，选好角色后点击第一层的战斗节点。

| 角色 | 初始生命 | 专属机制 | 首回合建议 |
| --- | ---: | --- | --- |
| 守御者 | 80 | 坚守，每回合开始时最多保留 8 点格挡 | 对照敌人的攻击预告，算出下回合能留下多少格挡。 |
| 毒术师 | 70 | 毒刃，直接攻击前消耗敌人 3 层中毒，额外造成 6 点伤害 | 先打「淬毒」再打「刺击」，观察毒层和伤害的变化。 |
| 故障机器人 | 72 | 过载，攻击前消耗 5 点格挡，额外造成 8 点伤害 | 用「回路」积攒格挡，再用「脉冲」触发过载。 |

### 怎样出牌

- **查看意图**　查看战场中央的「敌方意图」，再决定留多少能量防御。每回合有 3 点能量，手牌最多 5 张。
- **打出卡牌**　单击手牌可以直接出牌。拖动时，攻击牌和施毒牌指向敌人，纯防御牌指向自己。拖回手牌区松开即可取消。
- **结束回合**　剩余手牌进入弃牌堆。抽牌堆用尽后，系统将弃牌洗回抽牌堆。
- **战后选牌**　胜利后点击「继续爬塔」，从三张奖励牌中选一张，或点击「跳过，不拿牌」。

**试试两张牌的出牌顺序。** 故障机器人从 0 格挡开始，装备初始遗物「回流线圈」。先打「回路」造成 4 点伤害，获得 3 点格挡，线圈再补 2 点。接着打「脉冲」正好触发过载，造成 14 点伤害。对没有格挡的敌人，两张牌合计造成 **18 点伤害**。反过来打，合计造成 **10 点伤害**，还能保留 **5 点格挡**。

### 选路与存档

每层可以直走或移到相邻列。第 2、4 层各有一处营火，最多恢复 20 点生命。第 3 层可挑战精英，获胜后得到「坚守护符」。第 5 层的路线汇入中央首领战。

单人进度自动保存。下次进入「选择关卡」后，点击「继续游戏」恢复战局。选择「重新开始」会覆盖当前进度。「冒险记录」保留最近 10 局的结算、路线、最终牌组和遗物。

## 双人合作

两台电脑连接同一局域网，运行相同版本的游戏，分别进入主菜单的 **双人合作**。

1. **房主**点击「创建房间」，把界面上的 6 位房间号发给队友。
2. **队友**输入房间号，点击「加入房间」或按回车。若搜索不到房间，可在同一输入框填写房主界面显示的局域网 IPv4 地址。
3. **双方**在大厅分别选择角色并点击「准备」。两人都准备后，由房主点击「开始冒险」。
4. **战斗中**按房主、队友、敌人的顺序行动。留意「当前行动」和敌人预告的攻击目标。战斗获胜后，两人依次从各自的奖励池选牌。

| 遇到的情况 | 处理方法 |
| --- | --- |
| 房间号搜索不到，或房主只显示 IP | 房间发现使用 UDP 9527。改用房主的局域网 IPv4 地址直接连接。 |
| 输入 IP 也无法连接 | 确认两台设备可以互访，房主仍在等待加入，且防火墙允许游戏在局域网接收 TCP 9527 连接。 |
| 想在同一台电脑试用联机 | 启动两个游戏实例，一个创建房间，另一个输入 `127.0.0.1`。macOS 可用 `open -n build/mac-debug/bin/MyFirstGame/MyFirstGame.app` 启动第二个实例。 |

**已知问题**　联机模式下，守御者的「守护徽章」在首回合未发放开战格挡。单人模式下该遗物正常提供 8 点格挡。

## 代码导览

游戏规则可以脱离图形引擎运行。单人场景直接操作 `RunState`，联机时由房主维护 `CoopState`。队友发出操作指令，房主检查行动权、手牌位置和能量，完成结算后将战局快照发回队友。

| 模块 | 主要文件 | 职责 |
| --- | --- | --- |
| 主菜单与音频 | [HelloWorldScene.cpp](Classes/HelloWorldScene.cpp) · [MusicSettings.cpp](Classes/MusicSettings.cpp) | 场景入口、背景音乐与音量设置 |
| 角色与卡牌 | [Character.h](Classes/Character.h) · [TowerRoles.h](Classes/TowerRoles.h) | 角色多态、初始牌组、奖励池与攻击修正 |
| 遗物 | [Relic.h](Classes/Relic.h) · [Relic.cpp](Classes/Relic.cpp) | 装备管理、对象克隆与战斗事件回调 |
| 地图与敌人 | [Campaign.h](Classes/Campaign.h) · [EnemyAI.h](Classes/EnemyAI.h) | 路线生成、节点连通与敌人意图 |
| 单人冒险 | [MapMenuScene.cpp](Classes/MapMenuScene.cpp) · [RunState.h](Classes/RunState.h) · [RunArchive.h](Classes/RunArchive.h) | 拖拽预览、出牌结算、轮换存档与历史战绩 |
| 双人战局 | [CoopScene.cpp](Classes/CoopScene.cpp) · [CoopState.h](Classes/CoopState.h) | 大厅、行动顺序、共享敌人与独立奖励 |
| 网络通信 | [CoopSession.h](Classes/CoopSession.h) · [CoopProtocol.h](Classes/CoopProtocol.h) · [CoopNet.cpp](Classes/CoopNet.cpp) | 房间发现、连接管理、消息收发与状态同步 |

## 运行测试

以下命令适用于 macOS，使用 C++14 编译器即可运行，无需先构建 Cocos2d-x。

### 核心规则

```bash
mkdir -p build/tests
c++ -std=c++14 -O2 -IClasses Classes/GameTests.cpp Classes/Relic.cpp \
  -o build/tests/game_tests
./build/tests/game_tests
```

[核心测试](Classes/GameTests.cpp)覆盖路线、存档、伤害、中毒、过载、遗物复制和战后选牌。可在命令末尾追加 `poison` 或 `fault_bot`，只运行匹配的用例。

### 联机房间

```bash
mkdir -p build/tests
c++ -std=c++14 -IClasses tests/CoopRoomTests.cpp Classes/CoopNet.cpp \
  Classes/Relic.cpp -o build/tests/coop_rooms
./build/tests/coop_rooms
```

[房间测试](tests/CoopRoomTests.cpp)使用本机端口 `19527`，依次检查房间号加入、断开连接、IP 直连和 UDP 端口占用时的连接行为。通过后输出 `Co-op room tests passed`。

## 引擎与音乐

- **引擎**　Cocos2d-x 3.17.2，采用 [MIT 许可](cocos2d/licenses/LICENSE_cocos2d-x.txt)。随引擎分发的其他组件见 [licenses](cocos2d/licenses/)。
- **背景音乐**　[The Path of the Goblin King](https://incompetech.com/music/royalty-free/index.html?isrc=USUAN1100873)，作者 Kevin MacLeod，采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 许可。原录音重命名为 `music.mp3` 并在游戏中循环播放，署名随 [music-credits.txt](Resources/music-credits.txt) 分发。
