#pragma once
#include <algorithm>

// Independent of Cocos: teammates can use this state with their own character
// and card-reward scenes. Only completeBattle(true) advances a combat node.
struct Campaign {
    enum Node { Combat, Elite, Rest, Boss };
    int hp=60, floor=0, lane=-1, victories=0;
    bool active=false, complete=false;
    Node current=Combat;
    static const int floors=5;
    Node node(int row,int col)const {
        if(row==4)return Boss;
        if(row==3)return Rest;
        if(row==1&&col!=1)return Rest;
        if(row==2&&col==1)return Elite;
        return Combat;
    }
    bool available(int row,int col)const {
        return !active&&!complete&&hp>0&&row==floor&&col>=0&&col<3
            &&(lane<0||std::abs(lane-col)<=1)&&(row!=4||col==1);
    }
    bool enter(int col){
        if(!available(floor,col))return false;
        lane=col;current=node(floor,col);active=true;return true;
    }
    bool rest(int maxHp=60){
        if(!active||current!=Rest||hp<=0)return false;
        hp=std::min(maxHp,hp+20);active=false;++floor;return true;
    }
    bool completeBattle(bool won){
        if(!active||current==Rest||hp<=0||!won)return false;
        active=false;++victories;++floor;complete=floor==floors;return true;
    }
    int enemyHp()const{return current==Boss?60:current==Elite?42:24+floor*4;}
    int damage(int turn)const{return (current==Boss?8:current==Elite?7:4)+turn%3*2;}
};

inline int campaignSelfTest(){
    Campaign c;
    if(c.enter(5)||c.available(1,0)||!c.enter(0)||c.enter(1))return 1;
    c.hp=25;if(c.completeBattle(false)||c.floor!=0)return 2;
    if(!c.completeBattle(true)||c.hp!=25||c.available(1,2))return 3;
    if(!c.enter(0)||!c.rest()||c.hp!=45||c.rest())return 4;
    if(!c.enter(1)||c.current!=Campaign::Elite||!c.completeBattle(true))return 5;
    if(!c.enter(1)||!c.rest()||c.hp!=60)return 6;
    if(c.enter(0)||!c.enter(1)||c.current!=Campaign::Boss)return 7;
    if(!c.completeBattle(true)||!c.complete||c.enter(1)||c.victories!=3)return 8;
    Campaign dead;dead.hp=0;if(dead.enter(0))return 9;
    Campaign loss;loss.enter(1);loss.hp=0;if(loss.completeBattle(true)||loss.floor!=0)return 10;
    return 0;
}
