#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>
using namespace std;

#ifdef _MSC_VER
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")
#endif

const int WIN_W = 960, WIN_H = 640;
const int SCENE = 640;
const int CX = 320, CY = 320;
const int ROAD_HALF = 50;
const int LANE = 25;
const int STOP = 56;
const int CAR_L = 36, CAR_W = 22;
const int SLOT = CAR_L + 6;
const float EXIT_S = 480.0f;
const float ACC = 700.0f;

const char* NAMES[4] = {"North", "East", "South", "West"};
const int STOP_X[4] = {CX - LANE, CX + STOP, CX + LANE, CX - STOP};
const int STOP_Y[4] = {CY - STOP, CY - LANE, CY + STOP, CY + LANE};
const int DIR_X[4]  = {0, -1, 0, 1};
const int DIR_Y[4]  = {1, 0, -1, 0};

const int LIGHT_X[4] = {CX - 72, CX + STOP + 30, CX + 72, CX - STOP - 30};
const int LIGHT_Y[4] = {CY - STOP - 30, CY - 88, CY + STOP + 30, CY + 88};

const int ARRIVALS[5][4] = {
    {3, 1, 0, 0},
    {0, 0, 3, 0},
    {0, 0, 0, 3},
    {3, 0, 0, 0},
    {0, 2, 0, 1}
};

const COLORREF CAR_COL[8] = {
    RGB(235, 64, 52),  RGB(52, 120, 246), RGB(250, 200, 40), RGB(255, 140, 30),
    RGB(150, 80, 220), RGB(30, 190, 170), RGB(235, 235, 235), RGB(255, 110, 170)
};

struct Car {
    float s;
    float v;
    float target;
    int wait;
    int color;
    bool leaving;
};

struct Game {
    string name;
    int player, computer;
};

enum Screen { S_MENU, S_NAME, S_PLAY, S_RESULT, S_HISTORY, S_EDIT };
enum Phase  { P_ARRIVE, P_CHOOSE, P_CROSS, P_ROUNDEND, P_TURNEND };

Game games[100];
int total = 0;

vector<Car> lanes[4];
int made[4];
int lamp[4];

Screen screen = S_MENU;
Phase phase = P_ARRIVE;
bool human = true;
int roundNo = 0, score = 0, playerScore = 0, compScore = 0;
int chosen = 0, passed = 0;
float phaseTime = 0;
double g_time = 0;
string msg;
string curName;
string input, inputErr;
string menuMsg, histMsg;
bool saveOK = true;
int editIndex = 0, sel = 0, topRow = 0;
double charBlock = 0;
int mouseX = 0, mouseY = 0;

HWND g_hwnd;
HDC g_mem;
HBITMAP g_bmp;
HFONT fTitle, fBig, fMed, fNorm, fSmall, fTiny;

string str(int n) {
    if (n == 0) return "0";
    bool neg = n < 0;
    if (neg) n = -n;
    string s;
    while (n > 0) {
        s = char('0' + n % 10) + s;
        n /= 10;
    }
    return neg ? "-" + s : s;
}

COLORREF mix(COLORREF a, COLORREF b, float t) {
    int r = (int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t);
    int g = (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t);
    int bl = (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t);
    return RGB(r, g, bl);
}

HFONT makeFont(int height, int weight) {
    return CreateFontA(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, "Segoe UI");
}

bool loadGames() {
    ifstream file("signal_history.txt");
    if (!file)
        return false;
    string name;
    while (getline(file, name)) {
        if (total == 100 || name.empty() || name.size() > 40)
            return false;
        games[total].name = name;
        int p, c;
        if (!(file >> p >> c) || p < 0 || p > 5 || c < 0 || c > 5)
            return false;
        games[total].player = p;
        games[total].computer = c;
        file.ignore(1000, '\n');
        total++;
    }
    return file.eof();
}

bool saveGames() {
    ofstream file("signal_history.txt");
    for (int i = 0; i < total; i++) {
        file << games[i].name << endl;
        file << games[i].player << " " << games[i].computer << endl;
    }
    file.close();
    return !file.fail();
}

int longestQueue() {
    int best = 0;
    for (int i = 1; i < 4; i++)
        if (lanes[i].size() > lanes[best].size())
            best = i;
    return best;
}

void beginRound() {
    for (int i = 0; i < 4; i++) {
        int old = (int)lanes[i].size();
        for (int j = 0; j < ARRIVALS[roundNo][i]; j++) {
            Car c;
            c.wait = 0;
            c.color = (made[i]++ + i * 3) % 8;
            c.s = -(float)(290 + j * SLOT);
            c.target = -(float)((old + j) * SLOT);
            c.v = 150;
            c.leaving = false;
            lanes[i].push_back(c);
        }
    }
    phase = P_ARRIVE;
    phaseTime = 0;
    msg = "Cars are arriving...";
}

void resetTurn(bool isHuman) {
    human = isHuman;
    roundNo = 0;
    score = 0;
    for (int i = 0; i < 4; i++) {
        lanes[i].clear();
        made[i] = 0;
        lamp[i] = 0;
    }
    beginRound();
}

void chooseRoad(int g) {
    chosen = g;
    int n = (int)lanes[g].size();
    passed = n < 3 ? n : 3;
    for (int k = 0; k < n; k++) {
        Car& c = lanes[g][k];
        if (k < passed) {
            c.leaving = true;
            c.target = EXIT_S + (float)((passed - k) * SLOT);
        } else {
            c.target = -(float)((k - passed) * SLOT);
        }
    }
    lamp[g] = 2;
    phase = P_CROSS;
    phaseTime = 0;
    msg = string(NAMES[g]) + " has the green light";
}

bool allSettled() {
    for (int r = 0; r < 4; r++)
        for (size_t k = 0; k < lanes[r].size(); k++)
            if (fabs(lanes[r][k].target - lanes[r][k].s) > 0.6)
                return false;
    return true;
}

void finishCross() {
    lanes[chosen].erase(lanes[chosen].begin(), lanes[chosen].begin() + passed);
    for (int r = 0; r < 4; r++) {
        for (size_t k = 0; k < lanes[r].size(); k++) {
            lanes[r][k].leaving = false;
            lanes[r][k].wait++;
            if (lanes[r][k].wait > score)
                score = lanes[r][k].wait;
        }
    }
    lamp[chosen] = 1;
    msg = string(NAMES[chosen]) + " green | Passed: " + str(passed) + " | Score: " + str(score);
    phase = P_ROUNDEND;
    phaseTime = 0;
}

void moveCars(float dt) {
    for (int r = 0; r < 4; r++) {
        for (size_t k = 0; k < lanes[r].size(); k++) {
            Car& c = lanes[r][k];
            float dist = c.target - c.s;
            if (dist <= 0.3f) {
                c.s = c.target;
                c.v = 0;
                continue;
            }
            float vmax = c.leaving ? 430.0f : 330.0f;
            float want = (float)sqrt(2.0 * ACC * dist);
            if (want > vmax) want = vmax;
            if (c.v < want) { c.v += ACC * dt; if (c.v > want) c.v = want; }
            else            { c.v -= ACC * 1.6f * dt; if (c.v < want) c.v = want; }
            c.s += c.v * dt;
            if (c.s > c.target) { c.s = c.target; c.v = 0; }
            if (k > 0) {
                const Car& f = lanes[r][k - 1];
                float limit = f.s - SLOT;
                if (c.s > limit) {
                    c.s = limit;
                    if (c.v > f.v) c.v = f.v;
                }
            }
        }
    }
}

void update(float dt) {
    g_time += dt;
    if (screen != S_PLAY)
        return;
    moveCars(dt);
    phaseTime += dt;
    switch (phase) {
    case P_ARRIVE:
        if (allSettled()) {
            phase = P_CHOOSE;
            phaseTime = 0;
            msg = human ? "Pick a road: press 1-4 or click it" : "Computer is thinking...";
        }
        break;
    case P_CHOOSE:
        if (!human) {
            int pick = longestQueue();
            if (phaseTime > 0.6f)
                msg = string("Computer picks ") + NAMES[pick] + " (longest queue)";
            if (phaseTime > 1.6f)
                chooseRoad(pick);
        }
        break;
    case P_CROSS:
        if (phaseTime > 1.2f && allSettled())
            finishCross();
        break;
    case P_ROUNDEND:
        if (phaseTime > 0.45f)
            lamp[chosen] = 0;
        if (phaseTime > 1.0f) {
            roundNo++;
            if (roundNo >= 5) {
                phase = P_TURNEND;
                msg = "Turn complete!";
            } else {
                beginRound();
            }
        }
        break;
    case P_TURNEND:
        break;
    }
}

void fillRect(HDC h, int x, int y, int w, int hh, COLORREF c) {
    RECT r = {x, y, x + w, y + hh};
    SetDCBrushColor(h, c);
    FillRect(h, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

void roundBox(HDC h, int x, int y, int w, int hh, int rad, COLORREF fill, COLORREF line, bool outline) {
    SelectObject(h, GetStockObject(DC_BRUSH));
    SetDCBrushColor(h, fill);
    if (outline) {
        SelectObject(h, GetStockObject(DC_PEN));
        SetDCPenColor(h, line);
        RoundRect(h, x, y, x + w, y + hh, rad * 2, rad * 2);
    } else {
        SelectObject(h, GetStockObject(NULL_PEN));
        RoundRect(h, x, y, x + w + 1, y + hh + 1, rad * 2, rad * 2);
    }
}

void disc(HDC h, int cx, int cy, int rad, COLORREF fill, COLORREF line, bool outline) {
    SelectObject(h, GetStockObject(DC_BRUSH));
    SetDCBrushColor(h, fill);
    if (outline) {
        SelectObject(h, GetStockObject(DC_PEN));
        SetDCPenColor(h, line);
        Ellipse(h, cx - rad, cy - rad, cx + rad + 1, cy + rad + 1);
    } else {
        SelectObject(h, GetStockObject(NULL_PEN));
        Ellipse(h, cx - rad, cy - rad, cx + rad + 2, cy + rad + 2);
    }
}

void text(HDC h, int x, int y, const string& s, HFONT f, COLORREF c, int align) {
    SelectObject(h, f);
    SetTextColor(h, c);
    SetBkMode(h, TRANSPARENT);
    SetTextAlign(h, align | TA_TOP);
    TextOutA(h, x, y, s.c_str(), (int)s.size());
}

void textIn(HDC h, int x, int y, int w, int hh, const string& s, HFONT f, COLORREF c, UINT flags) {
    RECT r = {x, y, x + w, y + hh};
    SelectObject(h, f);
    SetTextColor(h, c);
    SetBkMode(h, TRANSPARENT);
    DrawTextA(h, s.c_str(), -1, &r, flags);
}

const UINT CENTER = DT_CENTER | DT_VCENTER | DT_SINGLELINE;

COLORREF waitColor(int w) {
    if (w <= 0) return RGB(110, 240, 140);
    if (w == 1) return RGB(255, 225, 90);
    if (w == 2) return RGB(255, 165, 60);
    return RGB(255, 85, 85);
}

void carRect(float cx, float cy, int dx, int dy, float u0, float u1, float w0, float w1,
             int& x, int& y, int& w, int& hh) {
    float xa = cx + dx * u0 - dy * w0, ya = cy + dy * u0 + dx * w0;
    float xb = cx + dx * u1 - dy * w1, yb = cy + dy * u1 + dx * w1;
    x = (int)floor(min(xa, xb) + 0.5f);
    y = (int)floor(min(ya, yb) + 0.5f);
    w = (int)floor(max(xa, xb) + 0.5f) - x;
    hh = (int)floor(max(ya, yb) + 0.5f) - y;
}

void drawCar(HDC h, int r, const Car& c) {
    float u = c.s - CAR_L / 2.0f;
    float cx = STOP_X[r] + DIR_X[r] * u;
    float cy = STOP_Y[r] + DIR_Y[r] * u;
    if (cx < -40 || cx > SCENE + 40 || cy < -40 || cy > SCENE + 40)
        return;
    int dx = DIR_X[r], dy = DIR_Y[r];
    float hl = CAR_L / 2.0f, hw = CAR_W / 2.0f;
    int x, y, w, hh;
    COLORREF body = CAR_COL[c.color];

    carRect(cx + 3, cy + 3, dx, dy, -hl, hl, -hw, hw, x, y, w, hh);
    roundBox(h, x, y, w, hh, 5, RGB(36, 39, 46), 0, false);
    carRect(cx, cy, dx, dy, -hl, hl, -hw, hw, x, y, w, hh);
    roundBox(h, x, y, w, hh, 5, body, mix(body, RGB(0, 0, 0), 0.45f), true);
    COLORREF glass = RGB(42, 66, 96);
    carRect(cx, cy, dx, dy, 5, 12, -hw + 3, hw - 3, x, y, w, hh);
    roundBox(h, x, y, w, hh, 2, glass, 0, false);
    carRect(cx, cy, dx, dy, -13, -9, -hw + 3, hw - 3, x, y, w, hh);
    roundBox(h, x, y, w, hh, 2, glass, 0, false);

    COLORREF head = RGB(255, 240, 160);
    carRect(cx, cy, dx, dy, hl - 3, hl, -9, -5, x, y, w, hh);
    fillRect(h, x, y, w, hh, head);
    carRect(cx, cy, dx, dy, hl - 3, hl, 5, 9, x, y, w, hh);
    fillRect(h, x, y, w, hh, head);

    COLORREF tail = (c.v < 8) ? RGB(255, 50, 50) : RGB(125, 25, 25);
    carRect(cx, cy, dx, dy, -hl, -hl + 3, -9, -5, x, y, w, hh);
    fillRect(h, x, y, w, hh, tail);
    carRect(cx, cy, dx, dy, -hl, -hl + 3, 5, 9, x, y, w, hh);
    fillRect(h, x, y, w, hh, tail);

    carRect(cx, cy, dx, dy, -9, 5, -7, 7, x, y, w, hh);
    roundBox(h, x, y, w, hh, 3, RGB(20, 24, 32), 0, false);
    textIn(h, x, y, w, hh, str(c.wait), fTiny, waitColor(c.wait), CENTER);
}

void drawLight(HDC h, int r, int state, bool blink) {
    int x = LIGHT_X[r], y = LIGHT_Y[r];
    roundBox(h, x - 11, y - 29, 22, 58, 6, RGB(24, 26, 32), RGB(70, 74, 86), true);
    COLORREF on[3]   = {RGB(255, 60, 60), RGB(255, 205, 40), RGB(60, 255, 110)};
    COLORREF off[3]  = {RGB(70, 22, 22), RGB(70, 58, 18), RGB(18, 62, 30)};
    COLORREF glow[3] = {RGB(125, 38, 38), RGB(125, 105, 28), RGB(32, 118, 58)};
    for (int i = 0; i < 3; i++) {
        int ly = y - 18 + i * 18;
        bool lit = (i == 0 && state == 0) || (i == 1 && state == 1) || (i == 2 && state == 2);
        if (lit) disc(h, x, ly, 10, glow[i], 0, false);
        disc(h, x, ly, 7, lit ? on[i] : off[i], 0, false);
    }

    int ly = y - 29 - 17;
    COLORREF ring = (state == 2) ? RGB(60, 255, 110) : (blink ? RGB(255, 255, 255) : RGB(120, 130, 150));
    disc(h, x, ly, 12, RGB(20, 24, 32), ring, true);
    textIn(h, x - 12, ly - 12, 24, 24, str(r + 1), fSmall, RGB(255, 255, 255), CENTER);
}

void outlineRoad(HDC h, int r, COLORREF c) {
    int x, y, w, hh;
    if (r == 0)      { x = CX - ROAD_HALF; y = 0;             w = ROAD_HALF;               hh = CY - ROAD_HALF; }
    else if (r == 1) { x = CX + ROAD_HALF; y = CY - ROAD_HALF; w = SCENE - CX - ROAD_HALF; hh = ROAD_HALF; }
    else if (r == 2) { x = CX;             y = CY + ROAD_HALF; w = ROAD_HALF;              hh = SCENE - CY - ROAD_HALF; }
    else             { x = 0;              y = CY;             w = CX - ROAD_HALF;         hh = ROAD_HALF; }
    HPEN pen = CreatePen(PS_SOLID, 3, c);
    HGDIOBJ oldPen = SelectObject(h, pen);
    HGDIOBJ oldBr = SelectObject(h, GetStockObject(NULL_BRUSH));
    Rectangle(h, x + 2, y + 2, x + w - 1, y + hh - 1);
    SelectObject(h, oldPen);
    SelectObject(h, oldBr);
    DeleteObject(pen);
}

int roadAt(int x, int y) {
    int dx = x - CX, dy = y - CY;
    if (abs(dx) < abs(dy)) return dy < 0 ? 0 : 2;
    return dx > 0 ? 1 : 3;
}

void drawScene(HDC h, const int* lampState, bool blink) {
    fillRect(h, 0, 0, SCENE, SCENE, RGB(52, 128, 58));
    static const int trees[][3] = {
        {60, 70, 28}, {150, 40, 18}, {170, 130, 22}, {55, 190, 20}, {210, 90, 16},
        {470, 60, 26}, {560, 130, 24}, {420, 120, 18}, {590, 220, 16}, {500, 210, 20},
        {470, 560, 26}, {560, 480, 24}, {430, 520, 18}, {590, 420, 18}, {520, 420, 16},
        {60, 560, 26}, {150, 590, 18}, {170, 470, 22}, {50, 440, 18}, {210, 540, 16}
    };
    for (size_t i = 0; i < sizeof(trees) / sizeof(trees[0]); i++) {
        int tx = trees[i][0], ty = trees[i][1], tr = trees[i][2];
        disc(h, tx + 4, ty + 5, tr, RGB(36, 98, 44), 0, false);
        disc(h, tx, ty, tr, RGB(30, 110, 50), 0, false);
        disc(h, tx - tr / 4, ty - tr / 4, tr * 6 / 10, RGB(62, 152, 72), 0, false);
    }
    fillRect(h, CX - 58, 0, 116, SCENE, RGB(172, 172, 166));
    fillRect(h, 0, CY - 58, SCENE, 116, RGB(172, 172, 166));
    fillRect(h, CX - ROAD_HALF, 0, 2 * ROAD_HALF, SCENE, RGB(56, 60, 68));
    fillRect(h, 0, CY - ROAD_HALF, SCENE, 2 * ROAD_HALF, RGB(56, 60, 68));
    COLORREF yel = RGB(240, 200, 50);
    for (int d = 0; d < SCENE; d += 30) {
        if (d + 16 < CY - ROAD_HALF - 4 || d > CY + ROAD_HALF + 4) {
            fillRect(h, CX - 1, d, 3, 16, yel);
            fillRect(h, d, CY - 1, 16, 3, yel);
        }
    }
    COLORREF wh = RGB(235, 235, 235);
    fillRect(h, CX - ROAD_HALF, CY - ROAD_HALF - 5, ROAD_HALF, 5, wh);
    fillRect(h, CX + ROAD_HALF, CY - ROAD_HALF, 5, ROAD_HALF, wh);
    fillRect(h, CX, CY + ROAD_HALF, ROAD_HALF, 5, wh);
    fillRect(h, CX - ROAD_HALF - 5, CY, 5, ROAD_HALF, wh);
    for (int r = 0; r < 4; r++)
        drawLight(h, r, lampState[r], blink);
}

void drawHUD(HDC h) {
    const int X = SCENE;
    fillRect(h, X, 0, WIN_W - SCENE, WIN_H, RGB(22, 26, 36));
    fillRect(h, X, 0, 3, WIN_H, RGB(60, 70, 95));
    text(h, X + 20, 10, "SIGNAL SENSE", fMed, RGB(120, 200, 255), TA_LEFT);

    COLORREF tcol = human ? RGB(30, 130, 75) : RGB(185, 95, 20);
    roundBox(h, X + 20, 48, 280, 34, 8, tcol, 0, false);
    textIn(h, X + 20, 48, 280, 34, human ? "YOUR TURN" : "COMPUTER'S TURN", fSmall, RGB(255, 255, 255), CENTER);

    text(h, X + 20, 98, "ROUND", fTiny, RGB(140, 150, 170), TA_LEFT);
    for (int i = 0; i < 5; i++) {
        bool done = i < roundNo;
        bool now = (i == roundNo);
        COLORREF c = done ? RGB(80, 220, 120) : (now ? RGB(255, 210, 70) : RGB(50, 58, 78));
        disc(h, X + 100 + i * 28, 106, 9, c, RGB(110, 120, 145), true);
    }

    text(h, X + 20, 130, "LONGEST WAIT (SCORE)", fTiny, RGB(140, 150, 170), TA_LEFT);
    text(h, X + 20, 142, str(score), fBig, waitColor(score - 1), TA_LEFT);
    text(h, X + 20, 198, "lower is better", fTiny, RGB(110, 120, 140), TA_LEFT);

    for (int i = 0; i < 4; i++) {
        int y0 = 232 + i * 70;
        bool isGreen = (lamp[i] == 2);
        roundBox(h, X + 14, y0, 292, 64, 8, isGreen ? RGB(26, 60, 42) : RGB(30, 36, 50),
                 isGreen ? RGB(70, 220, 120) : RGB(50, 58, 80), true);
        COLORREF lc = lamp[i] == 2 ? RGB(60, 255, 110) : (lamp[i] == 1 ? RGB(255, 205, 40) : RGB(255, 70, 70));
        disc(h, X + 38, y0 + 20, 13, lc, 0, false);
        textIn(h, X + 25, y0 + 7, 26, 26, str(i + 1), fSmall, RGB(20, 20, 20), CENTER);
        int n = (int)lanes[i].size();
        int oldest = n > 0 ? lanes[i][0].wait : 0;
        text(h, X + 62, y0 + 4, NAMES[i], fSmall, RGB(240, 240, 245), TA_LEFT);
        text(h, X + 296, y0 + 6, "cars " + str(n) + "   oldest " + str(oldest), fTiny, RGB(150, 160, 180), TA_RIGHT);
        for (int k = 0; k < n && k < 8; k++) {
            COLORREF bc = waitColor(lanes[i][k].wait);
            roundBox(h, X + 24 + k * 34, y0 + 36, 30, 20, 4, mix(bc, RGB(22, 26, 36), 0.55f), bc, true);
            textIn(h, X + 24 + k * 34, y0 + 36, 30, 20, str(lanes[i][k].wait), fTiny, bc, CENTER);
        }
    }

    roundBox(h, X + 14, 520, 292, 80, 8, RGB(18, 21, 30), RGB(60, 70, 95), true);
    textIn(h, X + 24, 526, 272, 68, msg, fNorm, RGB(235, 240, 250), DT_WORDBREAK | DT_VCENTER | DT_LEFT);
    text(h, X + 160, 612, "Esc = back to menu", fTiny, RGB(110, 120, 140), TA_CENTER);
}

void modal(HDC h, int cx, int cy, int w, int hh, const string& title) {
    roundBox(h, cx - w / 2 + 6, cy - hh / 2 + 8, w, hh, 16, RGB(12, 14, 20), 0, false);
    roundBox(h, cx - w / 2, cy - hh / 2, w, hh, 16, RGB(28, 34, 48), RGB(90, 140, 220), true);
    text(h, cx, cy - hh / 2 + 16, title, fMed, RGB(255, 215, 90), TA_CENTER);
}

struct Btn { int x, y, w, h; const char* label; };
const Btn MENU_BTNS[3] = {{680, 290, 240, 54, "PLAY"}, {680, 358, 240, 54, "HISTORY"}, {680, 426, 240, 54, "QUIT"}};

bool inside(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

void drawDemoScene(HDC h) {
    int demoLamp[4] = {0, 0, 0, 0};
    double cycle = fmod(g_time, 12.0);
    int active = (int)(cycle / 3.0);
    float tau = (float)(cycle - active * 3.0);
    demoLamp[active] = 2;
    drawScene(h, demoLamp, false);
    float base = -300.0f + 1000.0f * tau / 3.0f;
    for (int j = 0; j < 3; j++) {
        Car c;
        c.s = base - j * SLOT * 1.4f;
        c.v = 300;
        c.target = c.s;
        c.wait = j;
        c.color = (active * 2 + j * 3) % 8;
        c.leaving = true;
        drawCar(h, active, c);
    }
}

void drawMenu(HDC h) {
    drawDemoScene(h);
    fillRect(h, SCENE, 0, WIN_W - SCENE, WIN_H, RGB(22, 26, 36));
    fillRect(h, SCENE, 0, 3, WIN_H, RGB(60, 70, 95));
    text(h, SCENE + 160, 36, "SIGNAL", fTitle, RGB(120, 200, 255), TA_CENTER);
    text(h, SCENE + 160, 92, "SENSE", fTitle, RGB(110, 240, 140), TA_CENTER);
    text(h, SCENE + 160, 160, "Control the lights.", fNorm, RGB(170, 180, 200), TA_CENTER);
    text(h, SCENE + 160, 184, "Keep the cars moving.", fNorm, RGB(170, 180, 200), TA_CENTER);
    for (int i = 0; i < 3; i++) {
        const Btn& b = MENU_BTNS[i];
        bool hot = inside(b, mouseX, mouseY);
        roundBox(h, b.x, b.y, b.w, b.h, 12, hot ? RGB(50, 130, 230) : RGB(36, 44, 66), hot ? RGB(150, 200, 255) : RGB(70, 84, 120), true);
        textIn(h, b.x, b.y, b.w, b.h, b.label, fMed, RGB(255, 255, 255), CENTER);
    }
    if (!menuMsg.empty())
        text(h, SCENE + 160, 494, menuMsg, fTiny, RGB(255, 110, 110), TA_CENTER);
    text(h, SCENE + 160, 520, "Press 1-4 or click a road to give", fTiny, RGB(130, 140, 160), TA_CENTER);
    text(h, SCENE + 160, 536, "it the GREEN light. 3 cars pass at a time.", fTiny, RGB(130, 140, 160), TA_CENTER);
    text(h, SCENE + 160, 552, "Score = longest any car waited.", fTiny, RGB(130, 140, 160), TA_CENTER);
    text(h, SCENE + 160, 568, "LOWER IS BETTER!", fTiny, RGB(255, 215, 90), TA_CENTER);
    text(h, SCENE + 160, 604, "Enter = play   H = history   Esc = quit", fTiny, RGB(110, 120, 140), TA_CENTER);
}

void drawPlay(HDC h) {
    bool pick = (phase == P_CHOOSE);
    drawScene(h, lamp, pick && human && ((int)(g_time * 3) % 2 == 0));
    if (pick && human && mouseX < SCENE)
        outlineRoad(h, roadAt(mouseX, mouseY), RGB(110, 255, 150));
    if (pick && !human && phaseTime > 0.6f)
        outlineRoad(h, longestQueue(), RGB(255, 200, 80));
    for (int r = 0; r < 4; r++)
        for (size_t k = 0; k < lanes[r].size(); k++)
            drawCar(h, r, lanes[r][k]);
    drawHUD(h);
    if (phase == P_TURNEND) {
        modal(h, CX, CY, 440, 190, "TURN COMPLETE");
        text(h, CX, CY - 40, (human ? "Your score: " : "Computer's score: ") + str(score), fBig, RGB(255, 255, 255), TA_CENTER);
        text(h, CX, CY + 36, human ? "Press Enter for the computer's turn" : "Press Enter to see the result",
             fNorm, RGB(170, 200, 255), TA_CENTER);
    }
}

void drawInputBox(HDC h, const string& title) {
    modal(h, WIN_W / 2, WIN_H / 2, 540, 230, title);
    roundBox(h, WIN_W / 2 - 240, WIN_H / 2 - 30, 480, 48, 8, RGB(14, 18, 26), RGB(110, 150, 230), true);
    string shown = input.size() > 36 ? input.substr(input.size() - 36) : input;
    if ((int)(g_time * 2) % 2 == 0) shown += "|";
    text(h, WIN_W / 2 - 228, WIN_H / 2 - 22, shown, fMed, RGB(255, 255, 255), TA_LEFT);
    if (!inputErr.empty())
        text(h, WIN_W / 2, WIN_H / 2 + 28, inputErr, fNorm, RGB(255, 110, 110), TA_CENTER);
    text(h, WIN_W / 2, WIN_H / 2 + 64, "Enter = OK        Esc = back", fNorm, RGB(150, 165, 195), TA_CENTER);
}

void drawResult(HDC h) {
    drawMenu(h);
    modal(h, WIN_W / 2, WIN_H / 2, 580, 320, "RESULT");
    text(h, WIN_W / 2, WIN_H / 2 - 100, curName, fMed, RGB(255, 255, 255), TA_CENTER);
    text(h, WIN_W / 2 - 130, WIN_H / 2 - 62, "YOU", fSmall, RGB(150, 160, 180), TA_CENTER);
    text(h, WIN_W / 2 - 130, WIN_H / 2 - 44, str(playerScore), fTitle, RGB(110, 240, 140), TA_CENTER);
    text(h, WIN_W / 2 + 130, WIN_H / 2 - 62, "COMPUTER", fSmall, RGB(150, 160, 180), TA_CENTER);
    text(h, WIN_W / 2 + 130, WIN_H / 2 - 44, str(compScore), fTitle, RGB(255, 170, 70), TA_CENTER);
    string verdict = playerScore < compScore ? "YOU WIN!" : (playerScore > compScore ? "COMPUTER WINS" : "IT'S A TIE");
    COLORREF vc = playerScore < compScore ? RGB(110, 240, 140) : (playerScore > compScore ? RGB(255, 100, 100) : RGB(255, 220, 90));
    text(h, WIN_W / 2, WIN_H / 2 + 40, verdict, fBig, vc, TA_CENTER);
    text(h, WIN_W / 2, WIN_H / 2 + 100, saveOK ? "Game saved." : "Save failed. Check signal_history.txt.",
         fNorm, saveOK ? RGB(150, 200, 160) : RGB(255, 110, 110), TA_CENTER);
    text(h, WIN_W / 2, WIN_H / 2 + 124, "Press Enter to continue", fNorm, RGB(150, 165, 195), TA_CENTER);
}

const int HIST_ROWS = 13, HIST_Y = 116, HIST_H = 34;

void drawHistory(HDC h) {
    fillRect(h, 0, 0, WIN_W, WIN_H, RGB(18, 22, 32));
    text(h, 40, 24, "GAME HISTORY", fMed, RGB(120, 200, 255), TA_LEFT);
    text(h, WIN_W - 40, 30, str(total) + " / 100 games", fNorm, RGB(140, 150, 170), TA_RIGHT);
    text(h, 60, 86, "ID", fTiny, RGB(140, 150, 170), TA_LEFT);
    text(h, 130, 86, "NAME", fTiny, RGB(140, 150, 170), TA_LEFT);
    text(h, 600, 86, "YOU", fTiny, RGB(140, 150, 170), TA_CENTER);
    text(h, 700, 86, "COMPUTER", fTiny, RGB(140, 150, 170), TA_CENTER);
    text(h, 830, 86, "WINNER", fTiny, RGB(140, 150, 170), TA_CENTER);
    if (total == 0)
        text(h, WIN_W / 2, 280, "No games yet - go and play one!", fMed, RGB(150, 160, 180), TA_CENTER);
    for (int i = 0; i < HIST_ROWS; i++) {
        int idx = topRow + i;
        if (idx >= total) break;
        int y = HIST_Y + i * HIST_H;
        bool isSel = (idx == sel);
        roundBox(h, 30, y, WIN_W - 60, HIST_H - 4, 6, isSel ? RGB(40, 90, 170) : (i % 2 ? RGB(24, 29, 42) : RGB(28, 34, 48)), 0, false);
        const Game& g = games[idx];
        text(h, 60, y + 5, str(idx + 1), fNorm, RGB(255, 255, 255), TA_LEFT);
        text(h, 130, y + 5, g.name, fNorm, RGB(255, 255, 255), TA_LEFT);
        text(h, 600, y + 5, str(g.player), fNorm, RGB(255, 255, 255), TA_CENTER);
        text(h, 700, y + 5, str(g.computer), fNorm, RGB(255, 255, 255), TA_CENTER);
        if (g.player < g.computer)      text(h, 830, y + 5, "YOU", fSmall, RGB(110, 240, 140), TA_CENTER);
        else if (g.player > g.computer) text(h, 830, y + 5, "COMPUTER", fSmall, RGB(255, 110, 110), TA_CENTER);
        else                            text(h, 830, y + 5, "TIE", fSmall, RGB(255, 220, 90), TA_CENTER);
    }
    if (!histMsg.empty())
        text(h, 40, 580, histMsg, fNorm, RGB(150, 220, 170), TA_LEFT);
    text(h, WIN_W / 2, 608, "Up / Down = select      E = edit name      Esc = back", fNorm, RGB(130, 145, 175), TA_CENTER);
}

void render() {
    HDC h = g_mem;
    switch (screen) {
    case S_MENU:    drawMenu(h); break;
    case S_NAME:    drawMenu(h); drawInputBox(h, "ENTER YOUR NAME"); break;
    case S_PLAY:    drawPlay(h); break;
    case S_RESULT:  drawResult(h); break;
    case S_HISTORY: drawHistory(h); break;
    case S_EDIT:    drawHistory(h); drawInputBox(h, "EDIT PLAYER NAME"); break;
    }
}

void startName() {
    if (total >= 100) {
        menuMsg = "History is full (100 games).";
        return;
    }
    menuMsg = "";
    input = "";
    inputErr = "";
    screen = S_NAME;
    charBlock = g_time + 0.15;
}

void openHistory() {
    screen = S_HISTORY;
    histMsg = "";
    sel = total > 0 ? total - 1 : 0;
    topRow = sel >= HIST_ROWS ? sel - HIST_ROWS + 1 : 0;
}

void submitName() {
    bool ok = input.size() >= 1 && input.size() <= 40 && input.find_first_not_of(" \t\r") != string::npos;
    if (!ok) {
        inputErr = "Enter a name of 1 to 40 characters";
        return;
    }
    if (screen == S_NAME) {
        curName = input;
        screen = S_PLAY;
        resetTurn(true);
    } else {
        games[editIndex].name = input;
        histMsg = saveGames() ? "Name updated." : "Save failed. Check signal_history.txt.";
        screen = S_HISTORY;
    }
}

void endTurn() {
    if (human) {
        playerScore = score;
        resetTurn(false);
    } else {
        compScore = score;
        games[total].name = curName;
        games[total].player = playerScore;
        games[total].computer = compScore;
        total++;
        saveOK = saveGames();
        screen = S_RESULT;
    }
}

void selectRow(int s) {
    if (total == 0) return;
    if (s < 0) s = 0;
    if (s >= total) s = total - 1;
    sel = s;
    if (sel < topRow) topRow = sel;
    if (sel >= topRow + HIST_ROWS) topRow = sel - HIST_ROWS + 1;
}

void onKey(int vk) {
    switch (screen) {
    case S_MENU:
        if (vk == VK_RETURN || vk == '1') startName();
        else if (vk == 'H' || vk == '2') openHistory();
        else if (vk == VK_ESCAPE || vk == 'Q' || vk == '3') PostQuitMessage(0);
        break;
    case S_NAME:
    case S_EDIT:
        if (vk == VK_RETURN) submitName();
        else if (vk == VK_ESCAPE) screen = (screen == S_NAME) ? S_MENU : S_HISTORY;
        break;
    case S_PLAY:
        if (vk == VK_ESCAPE) { screen = S_MENU; menuMsg = ""; }
        else if (phase == P_TURNEND && vk == VK_RETURN) endTurn();
        else if (phase == P_CHOOSE && human) {
            if (vk >= '1' && vk <= '4') chooseRoad(vk - '1');
            else if (vk >= VK_NUMPAD1 && vk <= VK_NUMPAD4) chooseRoad(vk - VK_NUMPAD1);
        }
        break;
    case S_RESULT:
        if (vk == VK_RETURN || vk == VK_ESCAPE) screen = S_MENU;
        break;
    case S_HISTORY:
        if (vk == VK_ESCAPE) screen = S_MENU;
        else if (vk == VK_UP) selectRow(sel - 1);
        else if (vk == VK_DOWN) selectRow(sel + 1);
        else if (vk == VK_PRIOR) selectRow(sel - HIST_ROWS);
        else if (vk == VK_NEXT) selectRow(sel + HIST_ROWS);
        else if (vk == VK_HOME) selectRow(0);
        else if (vk == VK_END) selectRow(total - 1);
        else if (vk == 'E' && total > 0) {
            editIndex = sel;
            input = games[sel].name;
            inputErr = "";
            histMsg = "";
            screen = S_EDIT;
            charBlock = g_time + 0.15;
        }
        break;
    }
}

void onChar(int c) {
    if (screen != S_NAME && screen != S_EDIT) return;
    if (g_time < charBlock) return;
    inputErr = "";
    if (c == 8) { if (!input.empty()) input.erase(input.size() - 1); }
    else if (c >= 32 && c < 127 && input.size() < 40) input += (char)c;
}

void onClick(int x, int y) {
    switch (screen) {
    case S_MENU:
        if (inside(MENU_BTNS[0], x, y)) startName();
        else if (inside(MENU_BTNS[1], x, y)) openHistory();
        else if (inside(MENU_BTNS[2], x, y)) PostQuitMessage(0);
        break;
    case S_PLAY:
        if (phase == P_CHOOSE && human && x < SCENE) chooseRoad(roadAt(x, y));
        else if (phase == P_TURNEND) endTurn();
        break;
    case S_RESULT:
        screen = S_MENU;
        break;
    case S_HISTORY: {
        int row = (y - HIST_Y) / HIST_H;
        if (y >= HIST_Y && row < HIST_ROWS && topRow + row < total) selectRow(topRow + row);
        break;
    }
    default:
        break;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_KEYDOWN:     onKey((int)wp); return 0;
    case WM_CHAR:        onChar((int)wp); return 0;
    case WM_MOUSEMOVE:   mouseX = (short)LOWORD(lp); mouseY = (short)HIWORD(lp); return 0;
    case WM_LBUTTONDOWN: onClick((short)LOWORD(lp), (short)HIWORD(lp)); return 0;
    case WM_ERASEBKGND:  return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        BitBlt(dc, 0, 0, WIN_W, WIN_H, g_mem, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:     PostQuitMessage(0); return 0;
    }
    return DefWindowProc(hwnd, m, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    srand((unsigned)time(0));

    typedef BOOL (WINAPI *DpiFn)(void);
    DpiFn setDpi = (DpiFn)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware");
    if (setDpi) setDpi();

    ofstream create("signal_history.txt", ios::app);
    create.close();
    if (!loadGames()) {
        MessageBoxA(0, "Cannot read signal_history.txt. Check the file.", "Signal Sense", MB_ICONERROR);
        return 1;
    }

    WNDCLASSA wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "SignalSenseWindow";
    RegisterClassA(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = {0, 0, WIN_W, WIN_H};
    AdjustWindowRect(&rc, style, FALSE);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    int px = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, py = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    g_hwnd = CreateWindowA("SignalSenseWindow", "Signal Sense", style | WS_VISIBLE, px, py, ww, wh,
                           NULL, NULL, inst, NULL);

    HDC wdc = GetDC(g_hwnd);
    g_mem = CreateCompatibleDC(wdc);
    g_bmp = CreateCompatibleBitmap(wdc, WIN_W, WIN_H);
    SelectObject(g_mem, g_bmp);
    ReleaseDC(g_hwnd, wdc);

    fTitle = makeFont(50, FW_BOLD);
    fBig   = makeFont(44, FW_BOLD);
    fMed   = makeFont(24, FW_SEMIBOLD);
    fNorm  = makeFont(17, FW_NORMAL);
    fSmall = makeFont(17, FW_BOLD);
    fTiny  = makeFont(12, FW_BOLD);

    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    MSG m;
    bool running = true;
    while (running) {
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) running = false;
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart);
        last = now;
        if (dt > 0.05f) dt = 0.05f;

        update(dt);
        render();
        HDC dc = GetDC(g_hwnd);
        BitBlt(dc, 0, 0, WIN_W, WIN_H, g_mem, 0, 0, SRCCOPY);
        ReleaseDC(g_hwnd, dc);
        Sleep(8);
    }
    return 0;
}

int main() {
    return WinMain(GetModuleHandle(NULL), NULL, GetCommandLineA(), SW_SHOWDEFAULT);
}
