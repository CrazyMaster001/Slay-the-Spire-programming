#pragma once
#include <algorithm>
#include <array>
#include <random>

// Independent of Cocos: teammates can use this state with their own character
// and card-reward scenes. Only completeBattle(true) advances a combat node.
struct Campaign {
    enum Node { Combat, Elite, Rest, Boss };
    int hp=60, floor=0, lane=-1, victories=0;
    bool active=false, complete=false;
    Node current=Combat;
    static const int floors=5;
    // Fixed layout remains the default for pre-v7 saves and existing callers.
    bool generated = false;
    std::array<std::array<Node, 3>, floors> layout{};
    std::array<int, floors> path{{-1, -1, -1, -1, -1}};

    void generate(std::mt19937& rng) {
        *this = Campaign();
        generated = true;
        layout[0] = {{Combat, Combat, Combat}};
        layout[1] = {{Combat, Combat, Rest}};
        layout[2] = {{Combat, Elite, Combat}};
        layout[3] = {{Combat, Combat, Rest}};
        layout[4] = {{Boss, Boss, Boss}};
        for (int row = 1; row < 4; ++row)
            std::shuffle(layout[row].begin(), layout[row].end(), rng);
    }
    bool connected(int row, int from, int to) const {
        return row >= 0 && row < floors-1 && from >= 0 && from < 3 &&
            to >= 0 && to < 3 && std::abs(from-to) <= 1 &&
            (row != floors-2 || to == 1);
    }
    bool visited(int row, int col) const {
        return row >= 0 && row < floors && path[row] == col;
    }
    int positionRow() const {
        return active ? floor : floor-1;
    }
    bool routeValid() const {
        if (floor < 0 || floor > floors || lane < -1 || lane > 2 ||
            (active && floor == floors)) return false;
        if (generated) {
            for (int r=0; r<floors; ++r)
                for (int c=0; c<3; ++c) {
                    const auto n=layout[r][c];
                    if (n<Combat || n>Boss || (r<4 && n==Boss) ||
                        (r==4 && n!=Boss) || (r==0 && n!=Combat)) return false;
                }
        }
        const int last=positionRow();
        for (int r=0; r<floors; ++r) {
            if (path[r]<-1 || path[r]>2 || (r==4 && path[r]>-1 && path[r]!=1)) return false;
            if (r>last && path[r]!=-1) return false;
            if (generated && r<=last && path[r]==-1) return false;
            if (r>0 && path[r]>=0 && path[r-1]>=0 && !connected(r-1,path[r-1],path[r])) return false;
        }
        if (last>=0 && (path[last]!=lane || lane<0 || node(last,lane)!=current)) return false;
        if (last<0 && lane!=-1) return false;
        return true;
    }
    Node node(int row,int col)const {
        if (generated && row>=0 && row<floors && col>=0 && col<3) return layout[row][col];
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
        lane=col;path[floor]=col;current=node(floor,col);active=true;return true;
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
