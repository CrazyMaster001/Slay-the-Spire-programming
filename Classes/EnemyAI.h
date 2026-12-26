#pragma once
#include "Campaign.h"

// 敌人的行动意图：记录敌人在当前回合准备执行的操作
struct EnemyIntent {
    int damage = 0;        // 单次攻击伤害
    int hits = 0;          // 攻击次数
    int guard = 0;         // 获得的护盾值
    int strengthGain = 0;  // 获得的力量值

    // 判断行动意图中的各项数值是否处于合法范围内
    bool valid() const {
        return damage >= 0 && damage <= 100 && hits >= 0 && hits <= 3 && guard >= 0 &&
               guard <= 30 && strengthGain >= 0 && strengthGain <= 3;
    }
};

// 根据敌人类型、当前回合、是否狂暴、当前力量值，生成敌人的行动意图
// ordinaryVariant：普通敌人的变体类型，默认为 0
inline EnemyIntent planEnemy(Campaign::Node kind, int turn, bool enraged, int strength,
                             int ordinaryVariant = 0) {
    EnemyIntent intent;
    // 将回合号映射为 0、1、2，形成三个回合的行动循环
    const int phase = (turn - 1) % 3;

    if (kind == Campaign::Boss) {
        // Boss：增加力量 → 连续攻击两次 → 一次重击
        if (phase == 0) {
            intent.strengthGain = 2;
        } else if (phase == 1) {
            intent.damage = 7;
            intent.hits = 2;
        } else {
            intent.damage = 14;
            intent.hits = 1;
        }

        // Boss 处于狂暴状态且本回合发动攻击时，每次攻击额外增加 2 点伤害
        if (intent.hits > 0 && enraged) {
            intent.damage += 2;
        }
    } else if (kind == Campaign::Elite) {
        // 精英敌人：连续攻击两次 → 获得护盾和力量 → 一次重击
        if (phase == 0) {
            intent.damage = 5;
            intent.hits = 2;
        } else if (phase == 1) {
            intent.guard = 8;
            intent.strengthGain = 1;
        } else {
            intent.damage = 10;
            intent.hits = 1;
        }
    } else if (ordinaryVariant == 1) {
        // 普通敌人的盾牌守卫变体：防御 → 连续攻击两次 → 一次重击
        if (phase == 0) {
            intent.guard = 8;
        } else if (phase == 1) {
            intent.damage = enraged ? 5 : 3;
            intent.hits = 2;
        } else {
            intent.damage = 9;
            intent.hits = 1;
        }
    } else {
        // 默认普通敌人：攻击 → 防御 → 攻击
        if (phase == 0) {
            intent.damage = 6;
            intent.hits = 1;
        } else if (phase == 1) {
            intent.guard = 6;
        } else {
            intent.damage = 8;
            intent.hits = 1;
        }
    }

    // damage 是每一击的伤害。力量只在这里加一次，结算时会按 hits 逐次扣血。
    if (intent.hits > 0) {
        intent.damage += strength;
    }

    return intent;  // 返回本回合的行动意图，尚未真正执行攻击或防御
}
