/******************************************************************************
 * 贪吃蛇 Snake Game v3.0
 *
 * 模式:
 *   经典模式 - 含障碍物、护盾、食物倒计时、自动寻路(X键)
 *   双人模式 - 两蛇对战, WASD vs 方向键, 穿墙, 碰对方身体死亡
 *
 * 难度: 简单 / 普通 / 困难 / 地狱 (影响速度/障碍物数量/食物超时)
 * 设置: 蛇初始长度 / 难度 / 地图大小
 *
 * 操作:
 *   经典: ↑↓←→ 移动  P暂停  X自动寻路(不可进排行榜)  Q/Esc退出
 *   双人: P1:WASD  P2:↑↓←→  P暂停  Q/Esc退出
 *
 * 编译: cl /std:c++17 /EHsc /utf-8 snake.cpp
 ******************************************************************************/
#define NOMINMAX
#include <vector>
#include <deque>
#include <queue>
#include <fstream>
#include <string>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <conio.h>
#include <windows.h>

// ============================================================================
// 常量
// ============================================================================
// (CELL 改为成员变量 cellW, 动态自适应)
constexpr int MAX_LB     = 10;
constexpr int FOOD_SCORE = 10;
constexpr int MIN_LEN    = 3;
constexpr int MAX_LEN    = 12;
constexpr int NUM_DIFF   = 4;          // 简单/普通/困难/地狱
constexpr int NUM_MAP    = 3;          // 小/中/大
constexpr int SHIELD_DUR = 50;
constexpr int SHIELD_CD  = 25;
constexpr int FOOD_TIMEOUT = 120;

// ---- 难度配置 ---------------------------------------------------------------
struct DiffCfg { int tickMs, foodTout, obsPct; };
constexpr DiffCfg DIFFS[NUM_DIFF] = {
    {220, 150, 60},   // 简单
    {160, 110, 100},  // 普通
    {110, 80,  140},  // 困难
    {65,  55,  180},  // 地狱
};
const wchar_t* DIFF_NAMES[NUM_DIFF] = { L"简单", L"普通", L"困难", L"地狱" };

// 动态根据控制台大小计算 (在 calcMapOpts 中)
int mapWOpts[NUM_MAP];  // 可用地图宽度选项
int mapHOpts[NUM_MAP];  // 可用地图高度选项
// MAP_LABELS removed, show dimensions directly

// ============================================================================
// 枚举 / 结构
// ============================================================================
enum class Dir { NONE, UP, DOWN, LEFT, RIGHT };
enum class State { MENU, MODE_SEL, CONFIG, PLAYING, PAUSED, GAME_OVER, LEADERBOARD };

// 九种可选蛇颜色 (控制台颜色码)
const int PAL[9] = {10,11,12,14,13,9,6,5,15};
const wchar_t* PAL_NM[9] = {L"绿",L"青",L"红",L"黄",L"紫",L"蓝",L"棕",L"粉",L"白"};
const int PAL_BODY[9] = {2,3,4,6,5,1,6,5,7};
enum class GameMode { CLASSIC, DUAL };
enum class ObType { WALL, SLOW, DAMAGE };

struct Pt { int x=0, y=0; bool operator==(const Pt& o) const { return x==o.x && y==o.y; } };
struct Obstacle { int x, y; ObType type; };

struct ScoreEntry {
    std::wstring name; int score=0, length=0, mapIdx=1, diffIdx=2;
    std::wstring date;
};

// ============================================================================
// 输出工具
// ============================================================================
static HANDLE g_hCon = nullptr;
static void gxy(int x, int y) { SetConsoleCursorPosition(g_hCon, {(SHORT)x,(SHORT)y}); }
static void sc(int c) { SetConsoleTextAttribute(g_hCon, (WORD)c); }
static void wws(int x,int y,int col,const wchar_t* s) {
    sc(col); gxy(x,y); DWORD n; WriteConsoleW(g_hCon,s,(DWORD)wcslen(s),&n,nullptr);
}
static void wf(int x,int y,int col,const wchar_t* fmt,...) {
    wchar_t buf[200]; va_list ap;
    va_start(ap,fmt); vswprintf_s(buf,fmt,ap); va_end(ap);
    wws(x,y,col,buf);
}

// ============================================================================
// 游戏主类
// ============================================================================
class SnakeGame {
private:
    // ---- 状态 ----
    State    state;
    bool     running;
    int      menuSel;       // 主菜单 0~3
    int      modeSel;       // 模式选择 0=经典,1=双人
    int      setSel;        // 设置项 0=长度,1=难度,2=地图
    int      initLen;       // 蛇初始长度
    int      diffIdx;       // 难度索引 0~3
    int      mapIdx;        // 地图索引 0~2
    int      mapW, mapH;    // 当前地图尺寸
    GameMode gameMode;      // 当前游戏模式
    int      numP;          // 玩家数 1 或 2

    // ---- 经典模式数据 ----
    std::deque<Pt> snake;   // 蛇身
    Dir dir, nxt;           // 方向
    int score, snLen;       // 分数 / 长度
    Pt   food;              // 食物
    bool hasFood;
    int  foodTimer;         // 食物倒计时
    int  tickMs, baseTickMs;
    bool shieldOnMap;       // 护盾拾取物存在
    Pt   shieldPos;
    bool shieldActive;
    int  shieldTimer, shieldSpawnCD;
    int  slowTimer;         // 减速剩余 tick
    Pt   clearExtra;        // 额外需要清除的尾部位置(扣长度时)
    std::vector<Obstacle> obs;
    bool autoPathOn;        // 自动寻路开启
    bool autoUsed;          // 本局用过自动寻路(禁排行榜)
    bool nameDone;
    int  cellW;             // 格子字符宽度(自适应控制台)
            int  configSel;         // 综合设置光标
    bool obsEnabled;        // 经典模式障碍物开关
    int  mapWOpts[NUM_MAP], mapHOpts[NUM_MAP];  // 动态地图选项
    int  snakeCol[2];       // 玩家选择的调色板索引

    // ---- 双人模式数据 ----
    std::deque<Pt> sA, sB;  // P1(WASD) / P2(方向键)
    Dir dA, dB, ndA, ndB;
    int scA, scB, lA, lB;

    // ---- 排行榜 ----
    std::vector<ScoreEntry> lb;

public:
    SnakeGame();
    ~SnakeGame();
    void run();

private:
    void cls();
    std::wstring today();
    int rng(int a, int b);
    int cx(int gx) { return cellW + gx * cellW; }
    int ax(int x)  { return x; }
    int ay(int y)  { return y; }
    void updateCellSize();
    void calcMapOpts();

    // 渲染
    void drawMenu();
    void drawModeSel();
    void drawConfig();
            void drawGame();
    void drawPause();
    void drawOver();
    void drawLB();

    // 输入
    void onMenu();
    void onModeSel();
    void onConfig();
            void onPlaying();
    void onOver();
    void onLB();

    // 逻辑
    void newGame();
    void newClassic();
    void newDual();
    void genObs();
    void spawnFood();
    void spawnShield();
    bool tick();
    bool tickClassic();
    bool tickDual();
    Dir  bfsToFood();       // 自动寻路(经典)

    // 排行榜
    void loadLB();
    void saveLB();
    bool isNewHigh() const;
    void addLB(const std::wstring& n);
};

// ============================================================================
// 构造 / 析构
// ============================================================================
SnakeGame::SnakeGame()
    : state(State::MENU), running(true)
    , menuSel(0), modeSel(0), setSel(0), initLen(3), diffIdx(1), mapIdx(1)
    , mapW(20), mapH(20), gameMode(GameMode::CLASSIC), numP(1)
    , dir(Dir::NONE), nxt(Dir::NONE), score(0), snLen(0)
    , hasFood(false), foodTimer(0), tickMs(160), baseTickMs(160)
    , shieldOnMap(false), shieldActive(false), shieldTimer(0), shieldSpawnCD(0)
    , slowTimer(0), clearExtra{-1,-1}, autoPathOn(false), autoUsed(false), nameDone(false)
    , dA(Dir::NONE), dB(Dir::NONE), ndA(Dir::NONE), ndB(Dir::NONE)
    , scA(0), scB(0), lA(0), lB(0), cellW(2)
    , configSel(0), obsEnabled(true), snakeCol{0,1}
{
    std::srand((unsigned)std::time(nullptr));
    g_hCon = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTitleW(L"贪吃蛇 Snake Game v3");
    CONSOLE_CURSOR_INFO ci = {1,FALSE};
    SetConsoleCursorInfo(g_hCon, &ci);
    cls(); loadLB();
}

SnakeGame::~SnakeGame() {
    CONSOLE_CURSOR_INFO ci = {1,TRUE};
    SetConsoleCursorInfo(g_hCon, &ci);
    sc(7); cls(); gxy(0,0);
}

// ============================================================================
// 工具
// ============================================================================
void SnakeGame::cls() {
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(g_hCon,&csbi)) return;
    DWORD n;
    FillConsoleOutputCharacterW(g_hCon,L' ',csbi.dwSize.X*csbi.dwSize.Y,{0,0},&n);
    FillConsoleOutputAttribute(g_hCon,7,csbi.dwSize.X*csbi.dwSize.Y,{0,0},&n);
}
std::wstring SnakeGame::today() {
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t b[12]; swprintf_s(b,L"%04d-%02d-%02d",st.wYear,st.wMonth,st.wDay);
    return b;
}
int SnakeGame::rng(int a, int b) { return a + std::rand()%(b-a+1); }

// ============================================================================
// 主循环
// ============================================================================
void SnakeGame::run() {
    while (running) {
        switch (state) {
        case State::MENU:       drawMenu();    onMenu();    break;
        case State::MODE_SEL:   drawModeSel(); onModeSel(); break;
        case State::CONFIG:    drawConfig();  onConfig();  break;
        case State::PLAYING:
            drawGame(); onPlaying();
            if (state==State::PLAYING && !tick()) { state=State::GAME_OVER; nameDone=false; }
            Sleep(tickMs);
            break;
        case State::PAUSED:     drawGame(); drawPause(); onPlaying(); Sleep(50); break;
        case State::GAME_OVER:  drawOver();  onOver();    Sleep(50); break;
        case State::LEADERBOARD:drawLB();    onLB();      Sleep(50); break;
        }
    }
}

// ============================================================================
// 渲染 —— 主菜单
// ============================================================================
void SnakeGame::drawMenu() {
    cls();
    wws(18,2,11,L"🐍 贪 吃 蛇 🐍 v3");
    wws(20,3,14,L"Snake Game");
    wws(10,4,8,L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    const wchar_t* it[]={L"开始游戏",L"排行榜",L"结束游戏"};
    for(int i=0;i<3;++i)
        wf(22,8+i*2,i==menuSel?10:7,i==menuSel?L">> %s <<":L"   %s",it[i]);
    wws(8,18,8,L"────────────────────────────────────────────");
    wws(12,20,7,L"↑ ↓ 选择    Enter 确认");
    gxy(0,24);
}

// ============================================================================
// 渲染 —— 模式选择
// ============================================================================
void SnakeGame::drawModeSel() {
    cls();
    wws(18,3,11,L"请选择游戏模式");
    wws(10,4,8,L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    const wchar_t* mds[]={L"经典模式 (障碍物/护盾/自动寻路)",L"双人模式 (WASD vs 方向键)"};
    for(int i=0;i<2;++i)
        wf(14,8+i*2,i==modeSel?10:7,i==modeSel?L">> %s <<":L"   %s",mds[i]);
    wws(8,14,8,L"────────────────────────────────────────────");
    wws(12,16,7,L"↑ ↓ 选择    Enter 确认    Esc 返回");
    gxy(0,20);
}

// ============================================================================
// 渲染 —— 设置
// ============================================================================
// ============================================================================
// 渲染 —— 游戏(经典+双人)
// ============================================================================
void SnakeGame::drawGame() {
    // ---- 顶栏 ----
    if (numP==1) {
        wf(0,0,14,L"分数:%d",score);
        wf(12,0,14,L"蛇长:%d",snLen);
        wf(22,0,14,L"初始:%d",initLen);
        int cx2=32;
        if(shieldActive)    { wf(cx2,0,11,L"🛡%d ",shieldTimer); cx2+=6; }
        else if(shieldOnMap){ wws(cx2,0,11,L"🛡待捡 "); cx2+=7; }
        if(slowTimer>0)     { wf(cx2,0,14,L"慢%d ",slowTimer); cx2+=6; }
        if(hasFood)         { wf(cx2,0,13,L"⏱%d ",foodTimer); cx2+=6; }
        if(autoPathOn)      { wws(cx2,0,13,L"自动 "); cx2+=5; }
        wf(cx2>32?cx2:46,0,8,L"[P]暂停 [X]寻路 [Q]退出");
    } else {
        wf(0,0,10,L"P1:%d ",scA); wf(8,0,11,L"P2:%d",scB);
        wf(16,0,14,L"蛇长:%d/%d",lA,lB);
        wf(32,0,14,L"初始:%d",initLen);
        wws(42,0,8,L"[P暂停] [Q退出]");
    }

    // 清除上一帧蛇尾(减少闪烁)
    DWORD _n;
    if(numP==1) {
        static Pt oldTail={-1,-1};
        if(oldTail.x>=0) FillConsoleOutputCharacterW(g_hCon,L' ',cellW,{(SHORT)cx(oldTail.x),(SHORT)(3+oldTail.y)},&_n);
        if(snake.size()>0) oldTail=snake.back(); else oldTail={-1,-1};
    } else {
        static Pt oldTailA={-1,-1}, oldTailB={-1,-1};
        if(oldTailA.x>=0) FillConsoleOutputCharacterW(g_hCon,L' ',cellW,{(SHORT)cx(oldTailA.x),(SHORT)(3+oldTailA.y)},&_n);
        if(oldTailB.x>=0) FillConsoleOutputCharacterW(g_hCon,L' ',cellW,{(SHORT)cx(oldTailB.x),(SHORT)(3+oldTailB.y)},&_n);
        if(sA.size()>0) oldTailA=sA.back(); else oldTailA={-1,-1};
        if(sB.size()>0) oldTailB=sB.back(); else oldTailB={-1,-1};
    }

    // 清除因扣长度而消失的尾部残影
    if(clearExtra.x>=0) {
        FillConsoleOutputCharacterW(g_hCon,L' ',cellW,{(SHORT)cx(clearExtra.x),(SHORT)(3+clearExtra.y)},&_n);
        clearExtra = {-1,-1};
    }

    // 内容居中偏移: cellW=1→0, cellW=2→0, cellW=3→1
    int cxo = (cellW - 1) / 2;

    // ---- 障碍物(经典) ----
    if(numP==1) for(auto& o:obs) {
        gxy(cx(o.x)+cxo,3+o.y);
        switch(o.type) {
        case ObType::WALL:  sc(4);  WriteConsoleW(g_hCon,L"█",1,nullptr,nullptr); break;
        case ObType::SLOW:  sc(14); WriteConsoleW(g_hCon,L"~",1,nullptr,nullptr); break;
        case ObType::DAMAGE:sc(12); WriteConsoleW(g_hCon,L"X",1,nullptr,nullptr); break;
        }
    }

    // ---- 护盾(经典) ----
    if(numP==1 && shieldOnMap) { sc(11); gxy(cx(shieldPos.x)+cxo,3+shieldPos.y);
        WriteConsoleW(g_hCon,L"◆",1,nullptr,nullptr); }

    // ---- 食物 ----
    if(hasFood) { sc(13); gxy(cx(food.x)+cxo,3+food.y);
        WriteConsoleW(g_hCon,L"●",1,nullptr,nullptr); }

    // ---- 画蛇 ----
    auto drawSnake = [&](std::deque<Pt>& body, int headCol, int bodyCol, int offX, int offY) {
        for(size_t i=0;i<body.size();++i) {
            gxy(cx(body[i].x)+offX+cxo,3+body[i].y+offY);
            sc(i==0?headCol:bodyCol);
            WriteConsoleW(g_hCon,i==0?L"◎":L"●",1,nullptr,nullptr);
        }
    };

    if(numP==1)
        drawSnake(snake, autoPathOn?13:PAL[snakeCol[0]], PAL_BODY[snakeCol[0]], 0,0);
    else {
        drawSnake(sA, PAL[snakeCol[0]], PAL_BODY[snakeCol[0]], 0,0);
        drawSnake(sB, PAL[snakeCol[1]], PAL_BODY[snakeCol[1]], 0,0);
    }

    gxy(ax(0), ay(mapH+6));
}

// ============================================================================
// 渲染 —— 暂停
// ============================================================================
void SnakeGame::drawPause() {
    sc(14); gxy(16,mapH/2+2); WriteConsoleW(g_hCon,L"═══ 游戏暂停 ═══",13,nullptr,nullptr);
    sc(7);  gxy(12,mapH/2+4); WriteConsoleW(g_hCon,L"按 P 继续    Q 退出",17,nullptr,nullptr);
    gxy(0,mapH+6);
}

// ============================================================================
// 渲染 —— 游戏结束
// ============================================================================
void SnakeGame::drawOver() {
    cls();
    wws(20,3,12,L"GAME OVER");
    wws(10,4,8,L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");

    if(numP==1) {
        wf(18,7,14,L"最终得分: %d",score);
        wf(18,9,14,L"最终蛇长: %d 节",snLen);
        wf(18,11,14,L"吃掉食物: %d 个",snLen-initLen);
        if(autoUsed) wws(14,13,13,L"(已使用自动寻路, 不计入排行榜)");

        if(!autoUsed && isNewHigh() && score>0 && !nameDone) {
            wws(14,14,10,L"★ 新纪录！请输入名字 ★");
            wws(14,16,7,L"名字 (<=6 字符, Enter 确认): ");
        }
    } else {
        // 双人结果
        if(lA>0 && lB==0) { wws(18,7,10,L"★ 玩家1 获胜！★");
            wf(18,9,14,L"玩家1分数: %d  蛇长: %d",scA,lA);
            wf(18,10,14,L"玩家2分数: %d  蛇长: %d",scB,lB);
        } else if(lB>0 && lA==0) { wws(18,7,11,L"★ 玩家2 获胜！★");
            wf(18,9,14,L"玩家1分数: %d  蛇长: %d",scA,lA);
            wf(18,10,14,L"玩家2分数: %d  蛇长: %d",scB,lB);
        } else { wws(18,7,14,L"平局！");
            wf(18,9,14,L"玩家1: %d  玩家2: %d",scA,scB);
        }
    }

    wws(8,20,8,L"────────────────────────────────────────────");
    wws(14,22,7,L"Enter 重新开始    Esc 返回主菜单");
    gxy(0,24);
}

// ============================================================================
// 渲染 —— 排行榜
// ============================================================================
void SnakeGame::drawLB() {
    cls();
    wws(21,2,11,L"排 行 榜");
    wws(10,3,8,L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    wws(8,5,14,L"排名  名字        分数    蛇长   难度  地图  日期");
    wws(8,6,8,L"────────────────────────────────────────────────────────");
    if(lb.empty()) { wws(18,10,7,L"暂无记录"); }
    else for(size_t i=0;i<lb.size()&&i<MAX_LB;++i) {
        int r=8+(int)i, c=i<3?(int)(12+i):7;
        wf(8,r,c,L" %2d.  %-12s  %5d    %3d    %s   %s  %s",
           (int)i+1,lb[i].name.c_str(),lb[i].score,lb[i].length,
           DIFF_NAMES[lb[i].diffIdx],lb[i].date.c_str());
    }
    wws(8,22,8,L"────────────────────────────────────────────────────────");
    wws(18,24,7,L"Esc 返回主菜单");
    gxy(0,26);
}

// ============================================================================
// 输入 —— 主菜单
// ============================================================================
void SnakeGame::onMenu() {
    int k=_getch();
    if(k==224) { k=_getch();
        if(k==72) menuSel=(menuSel+2)%3;
        if(k==80) menuSel=(menuSel+1)%3;
    } else if(k==13) {
        switch(menuSel) {
        case 0: state=State::MODE_SEL; break;
        case 1: state=State::LEADERBOARD; break;
        case 3: running=false; break;
        }
    }
}

// ============================================================================
// 输入 —— 模式选择
// ============================================================================
void SnakeGame::onModeSel() {
    int k=_getch();
    if(k==224) { k=_getch();
        if(k==72) modeSel=(modeSel+1)%2;
        if(k==80) modeSel=(modeSel+1)%2;
    } else if(k==13) {
        gameMode = (modeSel==0) ? GameMode::CLASSIC : GameMode::DUAL;
        numP = (modeSel==0) ? 1 : 2;
        
        snakeCol[0]=0; snakeCol[1]= (snakeCol[0]==0) ? 1 : 0;
        if(numP==2) initLen=3;
        calcMapOpts(); if(configSel>=((numP==2)?4:5)) configSel=0; state = State::CONFIG;
    } else if(k==27) {
        state = State::MENU;
    }
}

// ============================================================================
// 渲染 —— 颜色选择
// ============================================================================
// ============================================================================
// 输入 —— 颜色选择
// ============================================================================
// ============================================================================
// 输入 —— 设置
// ============================================================================
// ============================================================================
// 输入 —— 游戏/暂停
// ============================================================================

// ============================================================================
// 渲染 —— 综合设置
// ============================================================================
void SnakeGame::drawConfig() {
    cls();
    int rows = (numP==2) ? 4 : 5;
    int xc = 14;
    wws(xc,2,11,L"游戏配置");
    wws(xc-4,3,8,L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    wchar_t vals[5][24]; int vi=0;
    swprintf_s(vals[vi++],L"%s",DIFF_NAMES[diffIdx]);
    if(numP==1) swprintf_s(vals[vi++],L"%d节",initLen);
    { static const wchar_t* ML[3]={L"小",L"中",L"大"}; swprintf_s(vals[vi++],L"%s",ML[mapIdx]); }
    if(numP==1) {
        swprintf_s(vals[vi++],L"%s",PAL_NM[snakeCol[0]]);
        swprintf_s(vals[vi++],L"%s",obsEnabled?L"开":L"关");
    } else {
        swprintf_s(vals[vi++],L"P1:%s",PAL_NM[snakeCol[0]]);
        swprintf_s(vals[vi++],L"P2:%s",PAL_NM[snakeCol[1]]);
    }
    const wchar_t* lbl_c[5]={L"难度",L"长度",L"地图",L"颜色",L"障碍"};
    const wchar_t* lbl_d[4]={L"难度",L"地图",L"玩家1",L"玩家2"};
    const wchar_t* const* lbl = (numP==2) ? lbl_d : lbl_c;
    int rowCnt = (numP==2) ? 4 : 5;
    for(int i=0;i<rowCnt;++i) {
        int y = 6 + i*2;
        if(i==configSel) {
            wws(xc, y, 10, lbl[i]);
            wws(xc+5, y, 15, L"< ");
            wws(xc+7, y, 14, vals[i]);
            wws(xc+9+(int)wcslen(vals[i]), y, 15, L" >");
        } else {
            wws(xc, y, 7, lbl[i]);
            wws(xc+5, y, 8, L"  ");
            wws(xc+7, y, 7, vals[i]);
        }
    }
    wws(xc-4, rowCnt*2+6, 8, L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    wws(xc-2, rowCnt*2+8, 7, L"方向键/AD 调整    Enter 开始    Esc 返回");
    gxy(0,24);
}
// ============================================================================
// 输入 —— 综合设置
// ============================================================================
void SnakeGame::onConfig() {
    int rows = (numP==2) ? 4 : 5;
    int k=_getch();
    if(k==224) { k=_getch();
        if(k==72)      { configSel=(configSel+rows-1)%rows; return; }
        else if(k==80) { configSel=(configSel+1)%rows; return; }
        else if(k==77) {
            switch(configSel) {
            case 0: if(diffIdx<NUM_DIFF-1) diffIdx++; break;
            case 1:
                if(numP==1) { if(initLen<MAX_LEN) initLen++; }
                else        { if(mapIdx<NUM_MAP-1) mapIdx++; }
                break;
            case 2:
                if(numP==1) { if(mapIdx<NUM_MAP-1) mapIdx++; }
                else        { do{snakeCol[0]=(snakeCol[0]+1)%9;}while(snakeCol[0]==snakeCol[1]); }
                break;
            case 3:
                if(numP==1) { do{snakeCol[0]=(snakeCol[0]+1)%9;}while(0); }
                else        { do{snakeCol[1]=(snakeCol[1]+1)%9;}while(snakeCol[1]==snakeCol[0]); }
                break;
            case 4: if(numP==1) obsEnabled=!obsEnabled; break;
            }
            mapW=mapWOpts[mapIdx]; mapH=mapHOpts[mapIdx];
        } else if(k==75) {
            switch(configSel) {
            case 0: if(diffIdx>0) diffIdx--; break;
            case 1:
                if(numP==1) { if(initLen>MIN_LEN) initLen--; }
                else        { if(mapIdx>0) mapIdx--; }
                break;
            case 2:
                if(numP==1) { if(mapIdx>0) mapIdx--; }
                else        { do{snakeCol[0]=(snakeCol[0]+8)%9;}while(snakeCol[0]==snakeCol[1]); }
                break;
            case 3:
                if(numP==1) { do{snakeCol[0]=(snakeCol[0]+8)%9;}while(0); }
                else        { do{snakeCol[1]=(snakeCol[1]+8)%9;}while(snakeCol[1]==snakeCol[0]); }
                break;
            case 4: if(numP==1) obsEnabled=!obsEnabled; break;
            }
            mapW=mapWOpts[mapIdx]; mapH=mapHOpts[mapIdx];
        }
    } else if(k=='a'||k=='a') {
        switch(configSel) {
        case 0: if(diffIdx>0) diffIdx--; break;
        case 1:
            if(numP==1) { if(initLen>MIN_LEN) initLen--; }
            else        { if(mapIdx>0) mapIdx--; }
            break;
        case 2:
            if(numP==1) { if(mapIdx>0) mapIdx--; }
            else        { do{snakeCol[0]=(snakeCol[0]+8)%9;}while(snakeCol[0]==snakeCol[1]); }
            break;
        case 3:
            if(numP==1) { do{snakeCol[0]=(snakeCol[0]+8)%9;}while(0); }
            else        { do{snakeCol[1]=(snakeCol[1]+8)%9;}while(snakeCol[1]==snakeCol[0]); }
            break;
        case 4: if(numP==1) obsEnabled=!obsEnabled; break;
        }
        mapW=mapWOpts[mapIdx]; mapH=mapHOpts[mapIdx];
    } else if(k=='d'||k=='D') {
        switch(configSel) {
        case 0: if(diffIdx<NUM_DIFF-1) diffIdx++; break;
        case 1:
            if(numP==1) { if(initLen<MAX_LEN) initLen++; }
            else        { if(mapIdx<NUM_MAP-1) mapIdx++; }
            break;
        case 2:
            if(numP==1) { if(mapIdx<NUM_MAP-1) mapIdx++; }
            else        { do{snakeCol[0]=(snakeCol[0]+1)%9;}while(snakeCol[0]==snakeCol[1]); }
            break;
        case 3:
            if(numP==1) { do{snakeCol[0]=(snakeCol[0]+1)%9;}while(0); }
            else        { do{snakeCol[1]=(snakeCol[1]+1)%9;}while(snakeCol[1]==snakeCol[0]); }
            break;
        case 4: if(numP==1) obsEnabled=!obsEnabled; break;
        }
        mapW=mapWOpts[mapIdx]; mapH=mapHOpts[mapIdx];
    } else if(k==13) {
        newGame(); state=State::PLAYING;
    } else if(k==27) {
        state=State::MENU;
    }
}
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
    cellW = 2;
}

// ============================================================================
// 根据控制台大小计算地图选项
// ============================================================================
void SnakeGame::calcMapOpts() {
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(g_hCon, &csbi)) {
        for(int i=0;i<NUM_MAP;++i) mapWOpts[i]=20+i*15, mapHOpts[i]=20+i*15;
        return;
    }
    int cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    int rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    int maxW = (cols - 4) / cellW;  // 按格子数计算
    int maxH = rows - 4;  // 状态栏 + 上下边框
    // 百分比: 小/中/大
    const double pct_c[3] = {0.50, 0.70, 0.90};
    const double pct_d[3] = {0.65, 0.82, 1.00};
    const double* p = (numP==1) ? pct_c : pct_d;
    for(int i=0;i<NUM_MAP;++i) {
        if(mapIdx>=NUM_MAP) mapIdx=NUM_MAP-1;
        mapWOpts[i] = std::max(10, (int)(maxW * p[i]));
        mapHOpts[i] = std::max(10, (int)(maxH * p[i]));
    }
}

// ============================================================================
// 逻辑 —— 新游戏入口
// ============================================================================
void SnakeGame::newGame() {
    autoPathOn=false; autoUsed=false; nameDone=false;
    tickMs=DIFFS[diffIdx].tickMs; baseTickMs=tickMs;
    mapW=mapWOpts[mapIdx]; mapH=mapHOpts[mapIdx];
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
    slowTimer=0; clearExtra={-1,-1}; snake.clear();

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

    // P1(绿) 左上 → 向右移动, 身体向左延伸
    for(int i=0;i<initLen;++i) sA.push_back({2-i,2});
    // P2(青) 右下 → 向左移动, 身体向右延伸
    for(int i=0;i<initLen;++i) sB.push_back({mapW-3+i,mapH-3});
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
    if(!obsEnabled) return;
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
    for(int y=1;y<mapH-1;++y) for(int x=1;x<mapW-1;++x) {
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
    food=p; hasFood=true; foodTimer=FOOD_TIMEOUT;
}

// ============================================================================
// 逻辑 —— 护盾拾取物生成(经典)
// ============================================================================
void SnakeGame::spawnShield() {
    if(!obsEnabled) return;
    if(shieldOnMap||shieldActive) return;
    if(shieldSpawnCD>0){shieldSpawnCD--;return;}
    std::vector<Pt> free;
    for(int y=1;y<mapH-1;++y) for(int x=1;x<mapW-1;++x) {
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

    // 吃食物 (先吃, 自然 pop_back 由 oldTail 擦除)
    bool ate=(hasFood && nh.x==food.x && nh.y==food.y);
    if(ate) { hasFood=false; score+=FOOD_SCORE; }
    if(!ate) snake.pop_back();

    // 障碍物 (护盾可抵消任意障碍物一次, 所有障碍物碰一次就消失)
    for(size_t i=0;i<obs.size();++i) {
        if(nh.x==obs[i].x&&nh.y==obs[i].y) {
            switch(obs[i].type) {
            case ObType::WALL:
                if(shieldActive) {
                    shieldActive = false; shieldSpawnCD = SHIELD_CD;
                } else { return false; }
                break;
            case ObType::SLOW:
                if(shieldActive) {
                    shieldActive = false; shieldSpawnCD = SHIELD_CD;
                } else {
                    if(tickMs<500){tickMs=std::min(tickMs+80,500);slowTimer=35;}
                }
                break;
            case ObType::DAMAGE:
                if(shieldActive) {
                    shieldActive = false; shieldSpawnCD = SHIELD_CD;
                } else {
                    if(!snake.empty()) {
                        clearExtra = snake.back();
                        snake.pop_back();
                    }
                    if(snake.empty()) return false;  // 扣到0死亡
                }
                break;
            }
            obs.erase(obs.begin()+i);  // 碰一次就消失
            break;
        }
    }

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

    // === 死亡判定: 碰到对方(头或身体)即死, 头对头平局 ===
    bool aDead=false, bDead=false;
    // 头对头撞同一个格子 → 同时死 (平局)
    if(nhA.x==nhB.x && nhA.y==nhB.y) { aDead=true; bDead=true; }
    else {
        // P1 新头撞到 P2 任意部位(含头)
        for(auto& s:sB) if(nhA.x==s.x && nhA.y==s.y) { aDead=true; break; }
        // P2 新头撞到 P1 任意部位(含头)
        for(auto& s:sA) if(nhB.x==s.x && nhB.y==s.y) { bDead=true; break; }
    }

    if(aDead && bDead) { lA=0; lB=0; return false; }
    if(aDead) { lA=0; return false; }
    if(bDead) { lB=0; return false; }

    // 移动
    sA.push_front(nhA);
    sB.push_front(nhB);

    // 吃食物: 只有吃到才增加长度, 否则pop_back保持长度不变
    bool ateA=(hasFood && nhA.x==food.x && nhA.y==food.y);
    bool ateB=(hasFood && nhB.x==food.x && nhB.y==food.y && !ateA);
    if(ateA) { hasFood=false; scA+=FOOD_SCORE; }
    else sA.pop_back();
    if(ateB) { hasFood=false; scB+=FOOD_SCORE; }
    else sB.pop_back();

    lA=(int)sA.size(); lB=(int)sB.size();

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
