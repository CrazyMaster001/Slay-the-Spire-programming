// 防止该头文件在同一个编译单元中被重复包含。
#pragma once
// 提供 std::shuffle 和 std::min 等算法函数。
#include <algorithm>
// 提供固定长度的 std::array 容器。
#include <array>
// 提供随机数引擎 mt19937。
#include <random>

// Independent of Cocos: teammates can use this state with their own character
// and card-reward scenes. Only completeBattle(true) advances a combat node.
// 定义冒险地图与进度状态；它不依赖 Cocos 界面。
struct Campaign {
    // 节点类型：普通战斗、精英战斗、休息、首领战。
    enum Node { Combat, Elite, Rest, Boss };
    // 初始生命60；待进入第0层；-1表示尚未选择列；胜利次数0。
    int hp=60, floor=0, lane=-1, victories=0;
    // active 表示正在处理某节点；complete 表示已经通关。
    bool active=false, complete=false;
    // 记录当前节点类型，初始设为普通战斗。
    Node current=Combat;
    // 规定地图一共有5层，层下标为0~4。
    static const int floors=5;
    // 路线按左、中、右三列存档。首领只在最后一层的中列可选。
    static constexpr int kLaneCount = 3;
    static constexpr int kBossLane = kLaneCount / 2;
    // 通关后 floor 等于总层数，界面仍显示最后一层。
    int displayFloor() const { return std::min(floors - 1, floor) + 1; }

    // Fixed layout remains the default for pre-v7 saves and existing callers.
    // false 表示使用旧的固定地图，而非随机生成布局。
    bool generated = false;
    // 五行三列的节点类型数组；{} 进行值初始化。
    std::array<std::array<Node, kLaneCount>, floors> layout{};
    // 每层所选的列号，-1 表示该层尚未进入。
    std::array<int, floors> path{{-1, -1, -1, -1, -1}};

    // 接收随机数引擎的引用，用它生成一局地图。
    void generate(std::mt19937& rng) {
        // 构造默认 Campaign 并赋给当前对象，清除上一局进度。
        *this = Campaign();
        // 切换为随机布局读取模式。
        generated = true;
        // 第0层的三个位置都是普通战斗。
        layout[0] = {{Combat, Combat, Combat}};
        // 第1层安排两个战斗和一个休息节点。
        layout[1] = {{Combat, Combat, Rest}};
        // 第2层安排两个战斗和一个精英节点。
        layout[2] = {{Combat, Elite, Combat}};
        // 第3层安排两个战斗和一个休息节点。
        layout[3] = {{Combat, Combat, Rest}};
        // 末层三个格子都标为首领，实际只允许进入中间列。
        layout[floors - 1] = {{Boss, Boss, Boss}};
        // 仅遍历中间三层，首层和尾层保持不变。
        for (int row = 1; row < floors - 1; ++row)
            // 打乱这一层的三个节点类型，保留各类型数量。
            std::shuffle(layout[row].begin(), layout[row].end(), rng);
    // 结束地图生成。
    }
    // 判断从第 row 层的 from 列能否连到下一层的 to 列。
    bool connected(int row, int from, int to) const {
        // 起始层须存在下一层；起始列必须处于0~2。
        return row >= 0 && row < floors-1 && from >= 0 && from < kLaneCount &&
            // 目标列有效，且横向移动最多一列。
            to >= 0 && to < kLaneCount && std::abs(from-to) <= 1 &&
            // 若下一层是末层，则目标列必须为1；所有条件同时满足才返回true。
            (row != floors-2 || to == kBossLane);
    // 结束连通性检测。
    }
    // 查询某一地图格子是否被走过。
    bool visited(int row, int col) const {
        // 先检查层号合法，才访问 path[row]；列号相同即匹配路径记录。
        return row >= 0 && row < floors && path[row] == col;
    // 结束访问记录查询。
    }
    // 得到当前或最近一次进入节点的层号。
    int positionRow() const {
        // 正在节点中就是 floor，否则是上一个已经完成的 floor-1。
        return active ? floor : floor-1;
    // 结束位置查询。
    }
    // 检查整个地图与路线记录是否自洽，常用于读档校验。
    bool routeValid() const {
        // 拒绝层号、列号超出允许范围的状态。
        if (floor < 0 || floor > floors || lane < -1 || lane >= kLaneCount ||
            // 已经越过最后一层时不应仍处于活动节点中；非法就提前返回。
            (active && floor == floors)) return false;
        // 随机地图模式才需要检查 layout 的节点类型。
        if (generated) {
            // 逐层遍历五行。
            for (int r=0; r<floors; ++r)
                // 逐列检查每层的三个格子。
                for (int c=0; c < kLaneCount; ++c) {
                    // 读取此格的节点类型，auto 由编译器推导为 Node。
                    const auto n=layout[r][c];
                    // 节点类型不可越界；前四层不能出现 Boss。
                    if (n<Combat || n>Boss || (r<floors-1 && n==Boss) ||
                        // 末层必须是 Boss、首层必须是 Combat；有一项不符就失败。
                        (r==floors-1 && n!=Boss) || (r==0 && n!=Combat)) return false;
                // 结束当前格子的检查。
                }
        // 结束随机地图校验。
        }
        // last 代表最后一个已经进入或正在处理的层号。
        const int last=positionRow();
        // 依次检查路径数组中的每一层。
        for (int r=0; r<floors; ++r) {
            // 列号只能为-1~2；已进入末层时必须走中间列。
            if (path[r]<-1 || path[r]>=kLaneCount || (r==floors-1 && path[r]>-1 && path[r]!=kBossLane)) return false;
            // 未来层不应该已经记有列号。
            if (r>last && path[r]!=-1) return false;
            // 随机地图已到达的层不允许出现路径空缺。
            if (generated && r<=last && path[r]==-1) return false;
            // 相邻两个已记录层之间必须存在合法的连接。
            if (r>0 && path[r]>=0 && path[r-1]>=0 && !connected(r-1,path[r-1],path[r])) return false;
        // 结束路径数组遍历。
        }
        // 有已进入节点时，路径列号、lane 及 current 类型必须一致。
        if (last>=0 && (path[last]!=lane || lane<0 || node(last,lane)!=current)) return false;
        // 尚未进入任何层时，lane 必须仍为-1。
        if (last<0 && lane!=-1) return false;
        // 以上条件都满足，路线状态合法。
        return true;
    // 结束路线合法性检查。
    }
    // 根据层号和列号获取节点类别。
    Node node(int row,int col)const {
        // 随机模式且坐标合法时，直接读取二维布局。
        if (generated && row>=0 && row<floors && col>=0 && col<kLaneCount) return layout[row][col];
        // 固定地图的第4层是首领战。
        if(row==floors-1)return Boss;
        // 固定地图的第3层是休息。
        if(row==3)return Rest;
        // 第1层左右两列为休息，中间列继续判断。
        if(row==1&&col!=1)return Rest;
        // 第2层中间列是精英战斗。
        if(row==2&&col==1)return Elite;
        // 未触发特殊规则的其他位置都是普通战斗。
        return Combat;
    // 结束节点类型查询。
    }
    // 判断某个格子此时是否可以进入。
    bool available(int row,int col)const {
        // 不在其他节点中、未通关、生命大于0，且目标就是当前层的有效列。
        return !active&&!complete&&hp>0&&row==floor&&col>=0&&col<kLaneCount
            // 首层可任意起步；之后只走邻近列；第4层只允许中列。
            &&(lane<0||std::abs(lane-col)<=1)&&(row!=floors-1||col==kBossLane);
    // 结束进入条件判断。
    }
    // 尝试进入当前层的指定列。
    bool enter(int col){
        // 若 available 判断失败，不修改任何冒险状态。
        if(!available(floor,col))return false;
        // 记录列号与路径；取得该节点类型；置为活动状态并返回成功。
        lane=col;path[floor]=col;current=node(floor,col);active=true;return true;
    // 结束进入节点操作。
    }
    // 在休息点执行恢复，默认生命上限60。
    bool rest(int maxHp=60){
        // 必须处在活动的休息节点且仍存活，否则不能休息。
        if(!active||current!=Rest||hp<=0)return false;
        // 生命增加20但不超过上限；结束节点并前进一层，返回成功。
        hp=std::min(maxHp,hp+20);active=false;++floor;return true;
    // 结束休息操作。
    }
    // 接收战斗结果，尝试推进冒险层数。
    bool completeBattle(bool won){
        // 拒绝未进入节点、休息点、死亡或战败的情况。
        if(!active||current==Rest||hp<=0||!won)return false;
        // 结束战斗、胜利数加一、层数加一；到达5层即通关。
        active=false;++victories;++floor;complete=floor==floors;return true;
    // 结束战斗完成操作。
    }
    // 首领60血、精英42血；普通敌人为24+当前层号×4。
    int enemyHp()const{return current==Boss?60:current==Elite?42:24+floor*4;}
    // 按节点类型选基础伤害，再按回合号模3增加0、2或4。
    int damage(int turn)const{return (current==Boss?8:current==Elite?7:4)+turn%3*2;}
// 结束 Campaign 结构体。
};

// 独立的冒险模块自测；返回非零编号定位失败场景。
inline int campaignSelfTest(){
    // 创建新的默认冒险对象。
    Campaign c;
    // 确认越界列及非当前层不可进入，合法起点可进且不可重复进入。
    if(c.enter(5)||c.available(1,0)||!c.enter(0)||c.enter(1))return 1;
    // 将生命设为25；战败不能推进层数。
    c.hp=25;if(c.completeBattle(false)||c.floor!=0)return 2;
    // 胜利后推进且不凭空回血；验证跨两列不可进入。
    if(!c.completeBattle(true)||c.hp!=25||c.available(1,2))return 3;
    // 进入休息格并回血到45，且不能重复休息。
    if(!c.enter(0)||!c.rest()||c.hp!=45||c.rest())return 4;
    // 进入精英节点并验证胜利可以推进。
    if(!c.enter(1)||c.current!=Campaign::Elite||!c.completeBattle(true))return 5;
    // 下一次休息恢复到上限60，而不是65。
    if(!c.enter(1)||!c.rest()||c.hp!=60)return 6;
    // 末层拒绝左列，只接受中间的 Boss 节点。
    if(c.enter(0)||!c.enter(1)||c.current!=Campaign::Boss)return 7;
    // 首领战胜利后通关，禁止再次进入，总胜利数应为3。
    if(!c.completeBattle(true)||!c.complete||c.enter(1)||c.victories!=3)return 8;
    // 构造生命为0的角色，验证无法进入节点。
    Campaign dead;dead.hp=0;if(dead.enter(0))return 9;
    // 模拟战斗中死亡，验证即使传入 won=true 也不允许前进。
    Campaign loss;loss.enter(1);loss.hp=0;if(loss.completeBattle(true)||loss.floor!=0)return 10;
    // 全部10项通过，返回0。
    return 0;
// 结束自测函数。
}
