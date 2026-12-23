#pragma once
#include <algorithm>
#include <array>
#include <random>

// 独立于 Cocos 引擎的冒险状态，可供角色和卡牌奖励场景使用。
// 战斗节点只有在 completeBattle(true) 成功时才能推进。
struct Campaign {
    // 地图节点类型：普通战斗、精英战斗、休息、首领战斗
    enum Node { Combat, Elite, Rest, Boss };

    // 当前生命值、当前层号、所在列、获胜次数
    // floor 从 0 开始，lane=-1 表示还没有选择路线
    int hp=60, floor=0, lane=-1, victories=0;

    // active：是否已进入当前节点且尚未完成
    // complete：是否已完成整场冒险
    bool active=false, complete=false;
    Node current=Combat;  // 当前节点类型
    static const int floors=5;  // 地图共有5层

    // 是否已经生成随机地图；旧版本存档仍使用固定地图
    bool generated = false;
    // 5行3列的地图，每个位置记录一个节点类型
    std::array<std::array<Node, 3>, floors> layout{};
    // 记录每一层选择的列号，-1表示尚未进入该层
    std::array<int, floors> path{{-1, -1, -1, -1, -1}};

    // 生成新的一局随机地图
    void generate(std::mt19937& rng) {
        *this = Campaign();  // 重置当前对象的所有冒险状态
        generated = true;

        // 设置每层包含的节点类型
        layout[0] = {{Combat, Combat, Combat}};
        layout[1] = {{Combat, Combat, Rest}};
        layout[2] = {{Combat, Elite, Combat}};
        layout[3] = {{Combat, Combat, Rest}};
        layout[4] = {{Boss, Boss, Boss}};

        // 打乱中间三层的节点位置，首层和首领层保持不变
        for (int row = 1; row < 4; ++row)
            std::shuffle(layout[row].begin(), layout[row].end(), rng);
    }

    // 判断第row层的from列是否可以连接到下一层的to列
    bool connected(int row, int from, int to) const {
        return row >= 0 && row < floors-1 &&  // 必须存在下一层
            from >= 0 && from < 3 &&          // 起始列合法
            to >= 0 && to < 3 &&              // 目标列合法
            std::abs(from-to) <= 1 &&         // 只能直走或向相邻列移动
            (row != floors-2 || to == 1);     // 进入首领层时只能走中间列
    }

    // 判断玩家是否曾经选择过指定的地图节点
    bool visited(int row, int col) const {
        return row >= 0 && row < floors && path[row] == col;
    }

    // 返回玩家最近一次进入的层号
    int positionRow() const {
        return active ? floor : floor-1;
    }

    // 检查地图与玩家路线是否合法，主要用于验证存档状态
    bool routeValid() const {
        // 检查层号、列号，以及完成全部层后是否仍处于节点中
        if (floor < 0 || floor > floors || lane < -1 || lane > 2 ||
            (active && floor == floors)) return false;

        // 如果是随机生成的地图，检查每个节点类型是否合法
        if (generated) {
            for (int r=0; r<floors; ++r)
                for (int c=0; c<3; ++c) {
                    const auto n=layout[r][c];
                    // 类型必须合法；Boss 只能出现在最后一层；
                    // 最后一层必须是 Boss，第一层必须是普通战斗
                    if (n<Combat || n>Boss || (r<4 && n==Boss) ||
                        (r==4 && n!=Boss) || (r==0 && n!=Combat)) return false;
                }
        }

        const int last=positionRow();  // 玩家最近进入的层号
        for (int r=0; r<floors; ++r) {
            // 路径只能为 -1 或 0~2，首领层只能选择中间列
            if (path[r]<-1 || path[r]>2 || (r==4 && path[r]>-1 && path[r]!=1)) return false;
            // 尚未到达的层不能已有访问记录
            if (r>last && path[r]!=-1) return false;
            // 随机地图中已经到达的层必须存在访问记录
            if (generated && r<=last && path[r]==-1) return false;
            // 检查连续两层的路径是否符合连接规则
            if (r>0 && path[r]>=0 && path[r-1]>=0 && !connected(r-1,path[r-1],path[r])) return false;
        }

        // 最近进入的节点必须与当前列号、节点类型一致
        if (last>=0 && (path[last]!=lane || lane<0 || node(last,lane)!=current)) return false;
        // 如果尚未进入任何节点，lane 应为 -1
        if (last<0 && lane!=-1) return false;
        return true;
    }

    // 获取指定行列对应的节点类型
    Node node(int row,int col)const {
        // 已生成随机地图时，直接读取对应位置
        if (generated && row>=0 && row<floors && col>=0 && col<3) return layout[row][col];

        // 否则使用旧版本固定地图的节点分布规则
        if(row==4)return Boss;
        if(row==3)return Rest;
        if(row==1&&col!=1)return Rest;
        if(row==2&&col==1)return Elite;
        return Combat;
    }

    // 判断指定节点当前是否允许进入
    bool available(int row,int col)const {
        // 未处于事件中、未通关、仍然存活，且目标必须位于当前待进入的层
        return !active&&!complete&&hp>0&&row==floor&&col>=0&&col<3
            // 尚未选择路线时可任意选列，否则只能移动到相邻列
            &&(lane<0||std::abs(lane-col)<=1)
            // 最后一层只能进入中间的 Boss 节点
            &&(row!=4||col==1);
    }

    // 进入当前层的指定列
    bool enter(int col){
        if(!available(floor,col))return false;
        lane=col;                 // 更新所在列
        path[floor]=col;           // 记录本层选择的路线
        current=node(floor,col);   // 获取当前节点类型
        active=true;              // 标记进入节点，等待完成事件
        return true;
    }

    // 完成休息节点：回复20点生命值，但不超过最大生命值
    bool rest(int maxHp=60){
        if(!active||current!=Rest||hp<=0)return false;
        hp=std::min(maxHp,hp+20);
        active=false;  // 休息结束
        ++floor;       // 推进至下一层
        return true;
    }

    // 完成战斗节点，只有获胜且玩家存活时才允许推进
    bool completeBattle(bool won){
        if(!active||current==Rest||hp<=0||!won)return false;
        active=false;           // 当前战斗结束
        ++victories;            // 获胜次数加一
        ++floor;                // 推进至下一层
        complete=floor==floors; // 如果全部层已完成，则冒险通关
        return true;
    }

    // 根据节点类型决定敌人的初始生命值
    // Boss 为 60，精英为 42，普通敌人为 24+当前层号×4
    int enemyHp()const{return current==Boss?60:current==Elite?42:24+floor*4;}

    // 计算指定回合的敌方伤害
    // 基础伤害：Boss=8，精英=7，普通敌人=4
    // turn%3*2 使额外伤害按 0、2、4 周期性变化
    int damage(int turn)const{return (current==Boss?8:current==Elite?7:4)+turn%3*2;}
};

// 冒险系统自测函数：返回 0 表示全部测试通过，非 0 表示失败的测试编号
inline int campaignSelfTest(){
    Campaign c;

    // 测试 1：禁止非法列、跨层进入以及重复进入节点
    if(c.enter(5)||c.available(1,0)||!c.enter(0)||c.enter(1))return 1;

    // 测试 2：战斗失败不能推进层号
    c.hp=25;if(c.completeBattle(false)||c.floor!=0)return 2;

    // 测试 3：获胜后保留当前血量，且禁止跨两列移动
    if(!c.completeBattle(true)||c.hp!=25||c.available(1,2))return 3;

    // 测试 4：休息恢复 20 点生命值，不能重复休息
    if(!c.enter(0)||!c.rest()||c.hp!=45||c.rest())return 4;

    // 测试 5：进入精英节点并成功完成战斗
    if(!c.enter(1)||c.current!=Campaign::Elite||!c.completeBattle(true))return 5;

    // 测试 6：回血不能超过最大生命值 60
    if(!c.enter(1)||!c.rest()||c.hp!=60)return 6;

    // 测试 7：Boss 层只允许进入中间列
    if(c.enter(0)||!c.enter(1)||c.current!=Campaign::Boss)return 7;

    // 测试 8：击败 Boss 后通关，不能再次进入节点，累计获胜 3 次
    if(!c.completeBattle(true)||!c.complete||c.enter(1)||c.victories!=3)return 8;

    // 测试 9：生命值为零时不能进入节点
    Campaign dead;dead.hp=0;if(dead.enter(0))return 9;

    // 测试 10：玩家死亡后不能完成战斗或推进层号
    Campaign loss;loss.enter(1);loss.hp=0;if(loss.completeBattle(true)||loss.floor!=0)return 10;
    return 0;
}
