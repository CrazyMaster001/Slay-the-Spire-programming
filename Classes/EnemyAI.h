// 防止本头文件重复包含。
#pragma once
// 引入 Campaign 与节点枚举，供敌人类型判断使用。
#include "Campaign.h"

// 敌人的行动意图：记录敌人在当前回合准备执行的操作
// 建立一个行动计划对象，只描述本回合意图，不直接修改战斗状态。
struct EnemyIntent {
    // 每一次命中造成的伤害，默认没有攻击伤害。
    int damage = 0; // 单次攻击伤害
    // 计划连续攻击的次数，0表示不攻击。
    int hits = 0; // 攻击次数
    // 计划增加的格挡值。
    int guard = 0; // 获得的护盾值
    // 计划增加的力量值，不是当前已有力量。
    int strengthGain = 0; // 获得的力量值

    // 判断行动意图中的各项数值是否处于合法范围内
    // const 表示这里只校验对象，不修改其中的数据。
    bool valid() const {
        // 伤害范围0~100，攻击次数0~3，格挡至少为0。
        return damage >= 0 && damage <= 100 && hits >= 0 && hits <= 3 && guard >= 0 &&
            // 格挡不超过30，力量增量在0~3；全部条件成立才为true。
            guard <= 30 && strengthGain >= 0 && strengthGain <= 3;
    // 结束合法性校验。
    }
// 结束行动计划结构体。
};

// 根据敌人类型、当前回合、是否狂暴、当前力量值，生成敌人的行动意图
// ordinaryVariant：普通敌人的变体类型，默认为 0
// 输入节点类型、从1开始的回合号、狂暴标志和已有力量。
inline EnemyIntent planEnemy(Campaign::Node kind, int turn, bool enraged, int strength,
    // 普通敌人变体参数可省略，默认为0；开始计算计划。
    int ordinaryVariant = 0) {
    // 创建四个字段都为0的空行动计划。
    EnemyIntent intent;
    // 将回合号映射为 0、1、2，形成三个回合的行动循环
    // 第1、2、3回合依次映射为0、1、2，第4回合重新从0开始。
    const int phase = (turn - 1) % 3;

    // 当前节点是首领战，优先进入 Boss 逻辑。
    if (kind == Campaign::Boss) {
        // Boss：增加力量 → 连续攻击两次 → 一次重击
        // 循环第一个阶段。
        if (phase == 0) {
            // 本回合只准备增加2点力量，不攻击。
            intent.strengthGain = 2;
        // 循环第二个阶段。
        } else if (phase == 1) {
            // 设置每次攻击的基础伤害为7。
            intent.damage = 7;
            // 攻击两次，后续会分别结算两次伤害。
            intent.hits = 2;
        // 剩余阶段，即 phase 为2。
        } else {
            // 设置重击的基础伤害为14。
            intent.damage = 14;
            // 本回合只发动一次重击。
            intent.hits = 1;
        // 结束 Boss 三阶段行动选择。
        }

        // Boss 处于狂暴状态且本回合发动攻击时，每次攻击额外增加 2 点伤害
        // 只有计划攻击且处于狂暴状态，才获得额外伤害。
        if (intent.hits > 0 && enraged) {
            // 每一击的伤害再增加2点。
            intent.damage += 2;
        // 结束狂暴加成判断。
        }
    // 非 Boss，若当前节点为精英战，执行精英逻辑。
    } else if (kind == Campaign::Elite) {
        // 精英敌人：连续攻击两次 → 获得护盾和力量 → 一次重击
        // 精英的第一个循环阶段。
        if (phase == 0) {
            // 每次攻击的基础伤害为5。
            intent.damage = 5;
            // 本回合攻击两次。
            intent.hits = 2;
        // 精英的第二个循环阶段。
        } else if (phase == 1) {
            // 计划获得8点格挡。
            intent.guard = 8;
            // 同时增加1点力量；hits仍为0，因此不攻击。
            intent.strengthGain = 1;
        // 剩余阶段。
        } else {
            // 基础伤害设为10。
            intent.damage = 10;
            // 一次重击。
            intent.hits = 1;
        // 结束精英阶段选择。
        }
    // 非首领和精英，且普通敌人变体编号为1，进入盾牌守卫逻辑。
    } else if (ordinaryVariant == 1) {
        // 普通敌人的盾牌守卫变体：防御 → 连续攻击两次 → 一次重击
        // 守卫的第一个阶段。
        if (phase == 0) {
            // 只获得8点格挡。
            intent.guard = 8;
        // 守卫的第二个阶段。
        } else if (phase == 1) {
            // 狂暴时每击5点，否则每击3点。
            intent.damage = enraged ? 5 : 3;
            // 连续攻击两次。
            intent.hits = 2;
        // 剩余阶段。
        } else {
            // 重击基础伤害9点。
            intent.damage = 9;
            // 本回合攻击一次。
            intent.hits = 1;
        // 结束盾牌守卫阶段选择。
        }
    // 其余情况使用默认普通敌人逻辑。
    } else {
        // 默认普通敌人：攻击 → 防御 → 攻击
        // 默认敌人的第一个阶段。
        if (phase == 0) {
            // 基础攻击伤害6点。
            intent.damage = 6;
            // 攻击一次。
            intent.hits = 1;
        // 第二个阶段。
        } else if (phase == 1) {
            // 只获得6点格挡，不攻击。
            intent.guard = 6;
        // 剩余阶段。
        } else {
            // 基础攻击伤害8点。
            intent.damage = 8;
            // 攻击一次。
            intent.hits = 1;
        // 结束默认敌人阶段选择。
        }
    // 结束敌人类型分类。
    }

    // damage 是每一击的伤害。力量只在这里加一次，结算时会按 hits 逐次扣血。
    // 只有本回合确实攻击时才把已有力量加到伤害中。
    if (intent.hits > 0) {
        // 每击伤害=当前基础/狂暴伤害+已有力量；不是只给总伤害加一次。
        intent.damage += strength;
    // 结束力量加成。
    }

    // 返回计算好的意图对象，实际攻击、格挡等留给战斗结算模块。
    return intent; // 返回本回合的行动意图，尚未真正执行攻击或防御
// 结束 planEnemy 函数。
}
