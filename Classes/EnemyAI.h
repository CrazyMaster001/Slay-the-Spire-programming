#pragma once
#include "Campaign.h"

struct EnemyIntent {
    int damage=0,hits=0,guard=0,strengthGain=0;
    bool valid()const{return damage>=0&&damage<=100&&hits>=0&&hits<=3&&guard>=0&&guard<=30&&strengthGain>=0&&strengthGain<=3;}
};

inline EnemyIntent planEnemy(Campaign::Node kind,int turn,bool enraged,int strength,int ordinaryVariant=0){
    EnemyIntent p;const int step=(turn-1)%3;
    if(kind==Campaign::Boss){
        if(step==0)p.strengthGain=2;
        else if(step==1){p.damage=7;p.hits=2;}
        else{p.damage=14;p.hits=1;}
        if(p.hits&&enraged)p.damage+=2;
    }else if(kind==Campaign::Elite){
        if(step==0){p.damage=5;p.hits=2;}
        else if(step==1){p.guard=8;p.strengthGain=1;}
        else{p.damage=10;p.hits=1;}
    }else if(ordinaryVariant==1){
        // Shield sentry: defend, double strike, heavy strike.
        if(step==0)p.guard=8;
        else if(step==1){p.damage=enraged?5:3;p.hits=2;}
        else{p.damage=9;p.hits=1;}
    }else{
        if(step==0){p.damage=6;p.hits=1;}
        else if(step==1)p.guard=6;
        else{p.damage=8;p.hits=1;}
    }
    if(p.hits)p.damage+=strength;
    return p;
}
