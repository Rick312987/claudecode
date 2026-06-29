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

// ---- 难度配置 ---------------------------------------------------------------
struct DiffCfg { int tickMs, foodTout, obsPct; };
constexpr DiffCfg DIFFS[NUM_DIFF] = {
    {220, 150, 60},   // 简单
    {160, 110, 100},  // 普通
    {110, 80,  140},  // 困难
    {65,  55,  180},  // 地狱
};
const wchar_t* DIFF_NAMES[NUM_DIFF] = { L"简单", L"普通", L"困难", L"地狱" };

// ---- 地图 -------------------------------------------------------------------
constexpr int MAP_W[NUM_MAP] = { 14, 20, 28 };
constexpr int MAP_H[NUM_MAP] = { 12, 16, 20 };
const wchar_t* MAP_NAMES[NUM_MAP] = { L"小 14×12", L"中 20×16", L"大 28×20" };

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
    std::vector<Obstacle> obs;
    bool autoPathOn;        // 自动寻路开启
    bool autoUsed;          // 本局用过自动寻路(禁排行榜)
    bool nameDone;
    int  cellW;             // 格子字符宽度(自适应控制台)
    int  baseX, baseY;      // 居中偏移
    int  colorSelPlayer;    // 0=P1, 1=P2
    int  colorSelGrid;      // 颜色选择光标 0~8
    int  configSel;         // 综合设置光标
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
    int cx(int gx) { return baseX + cellW + gx * cellW; }
    int ax(int x)  { return baseX + x; }
    int ay(int y)  { return baseY + y; }
    void updateCellSize();

    // 渲染
    void drawConfig();
    void drawColorSel();
    void drawSettings();
    void drawGame();
    void drawPause();
    void drawOver();
    void drawLB();

    // 输入
    void onConfig();
    void onMenu();
    void onSettings();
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
    , mapW(MAP_W[1]), mapH(MAP_H[1]), gameMode(GameMode::CLASSIC), numP(1)
    , dir(Dir::NONE), nxt(Dir::NONE), score(0), snLen(0)
    , hasFood(false), foodTimer(0), tickMs(160), baseTickMs(160)
    , shieldOnMap(false), shieldActive(false), shieldTimer(0), shieldSpawnCD(0)
    , slowTimer(0), autoPathOn(false), autoUsed(false), nameDone(false)
    , dA(Dir::NONE), dB(Dir::NONE), ndA(Dir::NONE), ndB(Dir::NONE)
    , scA(0), scB(0), lA(0), lB(0), cellW(2), baseX(0), baseY(0)
    , colorSelPlayer(0), colorSelGrid(0), snakeCol{0,1}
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
    const wchar_t* it[]={L"开始游戏",L"游戏设置",L"排行榜",L"结束游戏"};
    for(int i=0;i<4;++i)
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
