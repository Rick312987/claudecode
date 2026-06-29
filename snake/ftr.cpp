void SnakeGame::onPlaying() {
    if(!_kbhit()) return;
    int k=_getch();
    if(numP==1) {
        if(k==224) { k=_getch();
            switch(k) {
            case 72: if(dir!=Dir::DOWN)  nxt=Dir::UP;    break;
            case 80: if(dir!=Dir::UP)    nxt=Dir::DOWN;  break;
            case 75: if(dir!=Dir::RIGHT) nxt=Dir::LEFT;  break;
            case 77: if(dir!=Dir::LEFT)  nxt=Dir::RIGHT; break;
            }
        } else if(k=='x'||k=='X') {
            autoPathOn = !autoPathOn;
            if(autoPathOn) autoUsed=true; // 使用自动寻路 → 禁排行榜
        } else if(k=='p'||k=='P') {
            state=(state==State::PLAYING)?State::PAUSED:State::PLAYING;
        } else if(k=='q'||k=='Q'||k==27) {
            state=State::MENU;
        }
    } else {
        // 双人: P1=WASD, P2=方向键
        if(k=='w'||k=='W')      { if(dA!=Dir::DOWN)  ndA=Dir::UP; }
        else if(k=='a'||k=='A') { if(dA!=Dir::RIGHT) ndA=Dir::LEFT; }
        else if(k=='s'||k=='S') { if(dA!=Dir::UP)    ndA=Dir::DOWN; }
        else if(k=='d'||k=='D') { if(dA!=Dir::LEFT)  ndA=Dir::RIGHT; }
        else if(k==224) { k=_getch();
            switch(k) {
            case 72: if(dB!=Dir::DOWN)  ndB=Dir::UP;    break;
            case 80: if(dB!=Dir::UP)    ndB=Dir::DOWN;  break;
            case 75: if(dB!=Dir::RIGHT) ndB=Dir::LEFT;  break;
            case 77: if(dB!=Dir::LEFT)  ndB=Dir::RIGHT; break;
            }
        } else if(k=='p'||k=='P') {
            state=(state==State::PLAYING)?State::PAUSED:State::PLAYING;
        } else if(k=='q'||k=='Q'||k==27) {
            state=State::MENU;
        }
    }
}

// ============================================================================
// 输入 —— 游戏结束
// ============================================================================
void SnakeGame::onOver() {
    if(numP==1 && !autoUsed && !nameDone && isNewHigh() && score>0) {
        std::wstring nick; wchar_t ch;
        wws(16,17,10,L"> "); sc(15);
        while(true) {
            ch=_getwch();
            if(ch==L'\r') break;
            if(ch==L'\b' && !nick.empty()) {
                nick.pop_back();
                gxy(18,17); WriteConsoleW(g_hCon,nick.c_str(),(DWORD)nick.size(),nullptr,nullptr);
                WriteConsoleW(g_hCon,L" ",1,nullptr,nullptr);
            } else if(nick.size()<6 && ch>=32 && ch<=126) {
                nick+=ch;
                gxy(18,17); WriteConsoleW(g_hCon,nick.c_str(),(DWORD)nick.size(),nullptr,nullptr);
            }
        }
        if(nick.empty()) nick=L"无名";
        addLB(nick); nameDone=true;
        drawOver();
    }
    if(_kbhit()) {
        int k=_getch();
        if(k==224) { _getch(); }
        else if(k==13)  { newGame(); state=State::PLAYING; }
        else if(k==27)  { state=State::MENU; }
    }
}

// ============================================================================
// 输入 —— 排行榜
// ============================================================================
void SnakeGame::onLB() { int k=_getch(); if(k==27||k==13) state=State::MENU; }

// ============================================================================
// 自适应格子宽度
// ============================================================================
void SnakeGame::updateCellSize() {
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(g_hCon, &csbi)) { cellW = 2; return; }
    int cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    int rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    // 等比例填充: 同时考虑宽高, 取较小值
    int cellWid = (cols - 4) / (mapW + 2);     // 按宽度
    int cellHei = (rows - 6) / (mapH + 2);     // 按高度(+2 for status+bottom padding)
    cellW = std::max(1, std::min(cellWid, cellHei));
    if (cellW > 6) cellW = 6;
    // 计算居中偏移
    int gameW = (mapW + 2) * cellW;    // 边框宽
    int gameH = mapH + 4;               // 总高(状态栏+边框+内部+边框)
    baseX = std::max(0, (cols - gameW) / 2);
    baseY = std::max(0, (rows - gameH) / 2);
}

// ============================================================================
// 逻辑 —— 新游戏入口
// ============================================================================
void SnakeGame::newGame() {
    autoPathOn=false; autoUsed=false; nameDone=false;
    tickMs=DIFFS[diffIdx].tickMs; baseTickMs=tickMs;
    mapW=MAP_W[mapIdx]; mapH=MAP_H[mapIdx];
    updateCellSize();  // 自适应格子宽度
    if(numP==1) newClassic(); else newDual();
}

// ============================================================================
// 逻辑 —— 经典模式初始化
// ============================================================================
void SnakeGame::newClassic() {
    dir=Dir::NONE; nxt=Dir::NONE;
    score=0; hasFood=false; snLen=0;
    shieldActive=false; shieldOnMap=false; shieldTimer=0; shieldSpawnCD=0;
    slowTimer=0; snake.clear();

    int sx=mapW/4, sy=mapH/2;
    for(int i=0;i<initLen;++i) snake.push_back({sx-i,sy});
    snLen=initLen;

    genObs(); spawnFood();

    // 画边框
    cls();
    int TOP=ay(2),BOT=ay(mapH+3),LFT=ax(0),RGT=ax((mapW+1)*cellW);
    sc(11);
    for(int x=LFT;x<=RGT;++x) {
        gxy(x,TOP); WriteConsoleW(g_hCon,L"━",1,nullptr,nullptr);
        gxy(x,BOT); WriteConsoleW(g_hCon,L"━",1,nullptr,nullptr);
    }
    for(int y=TOP;y<=BOT;++y) {
        gxy(LFT,y); WriteConsoleW(g_hCon,L"┃",1,nullptr,nullptr);
        gxy(RGT,y); WriteConsoleW(g_hCon,L"┃",1,nullptr,nullptr);
    }
    gxy(LFT,TOP); WriteConsoleW(g_hCon,L"┏",1,nullptr,nullptr);
    gxy(RGT,TOP); WriteConsoleW(g_hCon,L"┓",1,nullptr,nullptr);
    gxy(LFT,BOT); WriteConsoleW(g_hCon,L"┗",1,nullptr,nullptr);
    gxy(RGT,BOT); WriteConsoleW(g_hCon,L"┛",1,nullptr,nullptr);
}

// ============================================================================
// 逻辑 —— 双人模式初始化
// ============================================================================
void SnakeGame::newDual() {
    sA.clear(); sB.clear();
    // 初始速度: P1 向右, P2 向左
    dA=Dir::RIGHT; ndA=Dir::RIGHT;
    dB=Dir::LEFT;  ndB=Dir::LEFT;
    scA=0; scB=0;

    // P1(绿) 左上, P2(青) 右下
    for(int i=0;i<initLen;++i) sA.push_back({2+i,2});
    for(int i=0;i<initLen;++i) sB.push_back({mapW-3-i,mapH-3});
    lA=initLen; lB=initLen;

    hasFood=false; spawnFood();

    // 画边框
    cls();
    int TOP=ay(2),BOT=ay(mapH+3),LFT=ax(0),RGT=ax((mapW+1)*cellW);
    sc(11);
    for(int x=LFT;x<=RGT;++x) {
        gxy(x,TOP); WriteConsoleW(g_hCon,L"━",1,nullptr,nullptr);
        gxy(x,BOT); WriteConsoleW(g_hCon,L"━",1,nullptr,nullptr);
    }
    for(int y=TOP;y<=BOT;++y) {
        gxy(LFT,y); WriteConsoleW(g_hCon,L"┃",1,nullptr,nullptr);
        gxy(RGT,y); WriteConsoleW(g_hCon,L"┃",1,nullptr,nullptr);
    }
    gxy(LFT,TOP); WriteConsoleW(g_hCon,L"┏",1,nullptr,nullptr);
    gxy(RGT,TOP); WriteConsoleW(g_hCon,L"┓",1,nullptr,nullptr);
    gxy(LFT,BOT); WriteConsoleW(g_hCon,L"┗",1,nullptr,nullptr);
    gxy(RGT,BOT); WriteConsoleW(g_hCon,L"┛",1,nullptr,nullptr);
}

// ============================================================================
// 逻辑 —— 障碍物生成(经典)
// ============================================================================
void SnakeGame::genObs() {
    obs.clear();
    int area=mapW*mapH, pct=DIFFS[diffIdx].obsPct;
    int maxObs = std::max(1, area / 30);   // 总数上限: 面积的三十分之一
    int nW = area * pct / 7000 + 2;
    int nS = area * pct / 12000 + 1;
    int nD = area * pct / 12000 + 1;
    // 超出上限则依次削减 D→S→W
    while (nW + nS + nD > maxObs) {
        if (nD > 0) nD--;
        else if (nS > 0) nS--;
        else if (nW > 0) nW--;
        else break;
    }

    auto free=[&](int x,int y)->bool {
        for(auto& s:snake) if(s.x==x&&s.y==y) return false;
        for(auto& o:obs)   if(o.x==x&&o.y==y) return false;
        return true;
    };
    auto pick=[&]()->Pt{ Pt p;
        do{p.x=rng(1,mapW-2);p.y=rng(1,mapH-2);}while(!free(p.x,p.y));
        return p; };
    for(int i=0;i<nW;++i){auto p=pick();obs.push_back({p.x,p.y,ObType::WALL});}
    for(int i=0;i<nS;++i){auto p=pick();obs.push_back({p.x,p.y,ObType::SLOW});}
    for(int i=0;i<nD;++i){auto p=pick();obs.push_back({p.x,p.y,ObType::DAMAGE});}
}

// ============================================================================
// 逻辑 —— 生成食物
// ============================================================================
void SnakeGame::spawnFood() {
    if(hasFood) return;
    std::vector<Pt> free;
    for(int y=0;y<mapH;++y) for(int x=0;x<mapW;++x) {
        bool occ=false;
        auto chk=[&](std::deque<Pt>& body)->void{
            if(!occ) for(auto& s:body) if(s.x==x&&s.y==y){occ=true;break;}
        };
        if(numP==1) chk(snake); else { chk(sA); chk(sB); }
        if(!occ && numP==1) for(auto& o:obs) if(o.x==x&&o.y==y){occ=true;break;}
        if(!occ && numP==1 && shieldOnMap && shieldPos.x==x&&shieldPos.y==y) occ=true;
        if(!occ) free.push_back({x,y});
    }
    if(free.empty()) return;
    Pt p=free[rng(0,(int)free.size()-1)];
    food=p; hasFood=true; foodTimer=DIFFS[diffIdx].foodTout;
}

// ============================================================================
// 逻辑 —— 护盾拾取物生成(经典)
// ============================================================================
void SnakeGame::spawnShield() {
    if(shieldOnMap||shieldActive) return;
    if(shieldSpawnCD>0){shieldSpawnCD--;return;}
    std::vector<Pt> free;
    for(int y=0;y<mapH;++y) for(int x=0;x<mapW;++x) {
        bool occ=false;
        for(auto& s:snake) if(s.x==x&&s.y==y){occ=true;break;}
        if(!occ) for(auto& o:obs) if(o.x==x&&o.y==y){occ=true;break;}
        if(!occ && hasFood && food.x==x&&food.y==y) occ=true;
        if(!occ) free.push_back({x,y});
    }
    if(free.empty()) return;
    Pt p=free[rng(0,(int)free.size()-1)];
    shieldPos=p; shieldOnMap=true;
}

// ============================================================================
// BFS 自动寻路 (经典模式)
// ============================================================================
Dir SnakeGame::bfsToFood() {
    if(!hasFood) return Dir::NONE;

    // 使用 int 数组存储父节点方向索引(0~3), -1=未访问
    std::vector<std::vector<char>> vis(mapW, std::vector<char>(mapH,0));
    std::vector<std::vector<int>>   par(mapW, std::vector<int>(mapH,-1));

    // 标记障碍物不可通行
    for(auto& o:obs) if(o.x>=0&&o.x<mapW&&o.y>=0&&o.y<mapH) vis[o.x][o.y]=1;
    // 标记蛇身(除蛇尾, 蛇尾下一帧会移走)
    for(size_t i=0;i<snake.size()-1;++i) {
        int sx=snake[i].x, sy=snake[i].y;
        if(sx>=0&&sx<mapW&&sy>=0&&sy<mapH) vis[sx][sy]=1;
    }

    struct QNode{int x,y;};
    std::queue<QNode> q;
    Pt head=snake.front();
    q.push({head.x,head.y});
    vis[head.x][head.y]=1;

    // 方向: 上/下/左/右
    int dx[4]={0,0,-1,1}, dy[4]={-1,1,0,0};
    Dir dirmap[4]={Dir::UP,Dir::DOWN,Dir::LEFT,Dir::RIGHT};

    while(!q.empty()) {
        QNode cur=q.front(); q.pop();
        if(cur.x==food.x && cur.y==food.y) {
            // 回溯找到第一步方向
            int x=food.x, y=food.y;
            while(true) {
                int pi=par[x][y];
                if(pi<0) return Dir::NONE;  // 不应发生
                int px=x-dx[pi], py=y-dy[pi];
                if(px==head.x && py==head.y) return dirmap[pi];
                x=px; y=py;
            }
        }
        for(int i=0;i<4;++i) {
            int nx=cur.x+dx[i], ny=cur.y+dy[i];
            if(nx>=0&&nx<mapW&&ny>=0&&ny<mapH && !vis[nx][ny]) {
                vis[nx][ny]=1;
                par[nx][ny]=i;  // 存储索引 0~3
                q.push({nx,ny});
            }
        }
    }
    return Dir::NONE; // 无路可走
}

// ============================================================================
// 逻辑 —— tick 入口
// ============================================================================
bool SnakeGame::tick() {
    return (numP==1) ? tickClassic() : tickDual();
}

// ============================================================================
// 逻辑 —— 经典模式 tick
// ============================================================================
bool SnakeGame::tickClassic() {
    // 自动寻路
    if(autoPathOn) {
        Dir bd=bfsToFood();
        if(bd!=Dir::NONE) nxt=bd;
        // 无路可走时保持当前方向
    }

    if(dir==Dir::NONE && nxt!=Dir::NONE) dir=nxt;
    else if(nxt!=Dir::NONE) dir=nxt;
    if(dir==Dir::NONE) return true;

    Pt h=snake.front(), nh=h;
    switch(dir) {
    case Dir::UP:    nh.y--; break;
    case Dir::DOWN:  nh.y++; break;
    case Dir::LEFT:  nh.x--; break;
    case Dir::RIGHT: nh.x++; break;
    default: return true;
    }

    // 撞墙
    if(nh.x<0||nh.x>=mapW||nh.y<0||nh.y>=mapH) return false;
    // 撞自身
    for(auto& s:snake) if(s.x==nh.x&&s.y==nh.y) return false;

    snake.push_front(nh);

    // 护盾拾取
    if(shieldOnMap && nh.x==shieldPos.x&&nh.y==shieldPos.y) {
        shieldActive=true; shieldTimer=SHIELD_DUR; shieldOnMap=false;
    }

    // 障碍物
    if(!shieldActive) for(auto& o:obs) {
        if(nh.x==o.x&&nh.y==o.y) {
            switch(o.type) {
            case ObType::WALL:  return false;
            case ObType::SLOW:
                if(tickMs<500){tickMs=std::min(tickMs+80,500);slowTimer=35;}
                break;
            case ObType::DAMAGE:
                if(snake.size()<=4) return false;
                for(int i=0;i<3&&snake.size()>MIN_LEN;++i) snake.pop_back();
                break;
            }
            break;
        }
    }

    // 吃食物
    bool ate=(hasFood && nh.x==food.x && nh.y==food.y);
    if(ate) { hasFood=false; score+=FOOD_SCORE; }
    if(!ate) snake.pop_back();
    if(!hasFood) spawnFood();

    // 食物倒计时
    if(hasFood) { foodTimer--; if(foodTimer<=0) return false; }

    // 护盾
    if(shieldActive) {
        shieldTimer--;
        if(shieldTimer<=0){shieldActive=false;shieldSpawnCD=SHIELD_CD;}
    }
    if(!shieldOnMap && !shieldActive) spawnShield();

    // 减速恢复
    if(slowTimer>0){slowTimer--;if(slowTimer==0)tickMs=baseTickMs;}

    snLen=(int)snake.size();
    return true;
}

// ============================================================================
// 逻辑 —— 双人模式 tick
// ============================================================================
bool SnakeGame::tickDual() {
    if(ndA!=Dir::NONE) dA=ndA;
    if(ndB!=Dir::NONE) dB=ndB;

    // 新蛇头 P1
    Pt hA=sA.front(), nhA=hA;
    if(dA!=Dir::NONE) {
        switch(dA) {
        case Dir::UP:    nhA.y--; break;
        case Dir::DOWN:  nhA.y++; break;
        case Dir::LEFT:  nhA.x--; break;
        case Dir::RIGHT: nhA.x++; break;
        default: break;
        }
        nhA.x=(nhA.x+mapW)%mapW; nhA.y=(nhA.y+mapH)%mapH;
    }
    // 新蛇头 P2
    Pt hB=sB.front(), nhB=hB;
    if(dB!=Dir::NONE) {
        switch(dB) {
        case Dir::UP:    nhB.y--; break;
        case Dir::DOWN:  nhB.y++; break;
        case Dir::LEFT:  nhB.x--; break;
        case Dir::RIGHT: nhB.x++; break;
        default: break;
        }
        nhB.x=(nhB.x+mapW)%mapW; nhB.y=(nhB.y+mapH)%mapH;
    }

    // 移动
    sA.push_front(nhA);
    sB.push_front(nhB);

    // 吃食物 (A 优先)
    bool ateA=(hasFood && nhA.x==food.x && nhA.y==food.y);
    bool ateB=(hasFood && nhB.x==food.x && nhB.y==food.y && !ateA);
    if(ateA) { hasFood=false; scA+=FOOD_SCORE; }
    else     { sA.pop_back(); }
    if(ateB) { hasFood=false; scB+=FOOD_SCORE; }
    else     { sB.pop_back(); }

    lA=(int)sA.size(); lB=(int)sB.size();

    // 死亡: 碰对方身体
    bool aDead=false, bDead=false;
    for(auto& s:sB) if(nhA.x==s.x && nhA.y==s.y) { aDead=true; break; }
    for(auto& s:sA) if(nhB.x==s.x && nhB.y==s.y) { bDead=true; break; }
    if(aDead && bDead) { lA=0; lB=0; return false; }
    if(aDead) { lA=0; return false; }
    if(bDead) { lB=0; return false; }

    // 生成新食物
    if(!hasFood) spawnFood();
    return true;
}

// ============================================================================
// 排行榜
// ============================================================================
void SnakeGame::loadLB() {
    lb.clear();
    std::wifstream f(L"leaderboard.dat");
    if(!f.is_open()) return;
    f.imbue(std::locale("chs"));
    std::wstring line;
    while(std::getline(f,line)) {
        if(line.empty()) continue;
        size_t p1=line.find(L'|'); if(p1==std::wstring::npos) continue;
        size_t p2=line.find(L'|',p1+1); if(p2==std::wstring::npos) continue;
        size_t p3=line.find(L'|',p2+1); if(p3==std::wstring::npos) continue;
        size_t p4=line.find(L'|',p3+1); if(p4==std::wstring::npos) continue;
        size_t p5=line.find(L'|',p4+1); if(p5==std::wstring::npos) continue;
        ScoreEntry e;
        e.name=line.substr(0,p1);
        e.score=std::stoi(line.substr(p1+1,p2-p1-1));
        e.length=std::stoi(line.substr(p2+1,p3-p2-1));
        e.mapIdx=std::stoi(line.substr(p3+1,p4-p3-1));
        e.diffIdx=std::stoi(line.substr(p4+1,p5-p4-1));
        e.date=line.substr(p5+1);
        lb.push_back(e);
    }
    f.close();
    std::sort(lb.begin(),lb.end(),[](auto& a,auto& b){return a.score>b.score;});
    if((int)lb.size()>MAX_LB) lb.resize(MAX_LB);
}

void SnakeGame::saveLB() {
    std::wofstream f(L"leaderboard.dat");
    if(!f.is_open()) return;
    f.imbue(std::locale("chs"));
    for(auto& e:lb) f<<e.name<<L'|'<<e.score<<L'|'<<e.length<<L'|'
        <<e.mapIdx<<L'|'<<e.diffIdx<<L'|'<<e.date<<L'\n';
    f.close();
}

bool SnakeGame::isNewHigh() const {
    if(autoUsed) return false;
    if(score<=0) return false;
    if((int)lb.size()<MAX_LB) return true;
    return !lb.empty() && score>lb.back().score;
}

void SnakeGame::addLB(const std::wstring& n) {
    ScoreEntry e; e.name=n; e.score=score; e.length=snLen;
    e.mapIdx=mapIdx; e.diffIdx=diffIdx; e.date=today();
    lb.push_back(e);
    std::sort(lb.begin(),lb.end(),[](auto& a,auto& b){return a.score>b.score;});
    if((int)lb.size()>MAX_LB) lb.resize(MAX_LB);
    saveLB();
}

// ============================================================================
// 主函数
// ============================================================================
int main() {
    SetConsoleOutputCP(CP_UTF8);
    SnakeGame g; g.run();
    return 0;
}
