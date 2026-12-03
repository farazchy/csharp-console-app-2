#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <graphics.h>   // EasyX
#include <windows.h>
#include <conio.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <random>


// --------- Math helpers ---------
struct Vec2 {
    float x{}, y{};
    Vec2() {}
    Vec2(float X, float Y) : x(X), y(Y) {}
    Vec2 operator+(const Vec2& o) const { return { x + o.x, y + o.y }; }
    Vec2 operator-(const Vec2& o) const { return { x - o.x, y - o.y }; }
    Vec2 operator*(float s) const { return { x * s, y * s }; }
};
static float length(const Vec2& v) { return std::sqrt(v.x * v.x + v.y * v.y); }
static Vec2 norm(const Vec2& v) { float L = length(v); return (L > 0) ? Vec2(v.x / L, v.y / L) : Vec2(); }
static float clampf(float v, float a, float b) { if (v < a) return a; if (v > b) return b; return v; }

// --------- Game types ---------
struct Bullet { Vec2 pos, vel; float r = 4; bool friendly = true; float life = 2.0f; };
struct Enemy { Vec2 pos, vel; float r = 16; int hp = 2; float t = 0; };
struct Particle { Vec2 pos, vel; float life = 0.5f; COLORREF col = RGB(255, 220, 120); };
struct Powerup { Vec2 pos; float r = 10; int kind = 0; bool taken = false; float t = 0; }; // 0=heal,1=rapid,2=burst

struct Player {
    Vec2 pos, vel; float r = 14; int hp = 5; int score = 0;
    float shootCd = 0;  // cooldown
    float rapid = 0;    // power timers
    float burst = 0;
};

// --------- Globals ---------
static const int WIDTH = 960, HEIGHT = 540;
static Player g_player;
static std::vector<Enemy> g_enemies;
static std::vector<Bullet> g_bullets;
static std::vector<Particle> g_particles;
static std::vector<Powerup> g_powerups;
static bool g_over = false, g_paused = false, g_running = true;
static std::mt19937 rng((unsigned)std::chrono::high_resolution_clock::now().time_since_epoch().count());

// --------- Timing ---------
static double nowSec() {
    using namespace std::chrono;
    static auto s = high_resolution_clock::now();
    auto t = high_resolution_clock::now();
    return duration<double>(t - s).count();
}

// --------- Drawing helpers (EasyX) ---------
static void drawCircle(int cx, int cy, int r, COLORREF fill, COLORREF stroke) {
    setfillcolor(fill); solidcircle(cx, cy, r);
    setlinecolor(stroke); circle(cx, cy, r);
}

static void gradientBackground(COLORREF top, COLORREF bottom) {
    for (int y = 0; y < HEIGHT; ++y) {
        float t = (float)y / (float)(HEIGHT - 1);
        int rr = (int)((1.0f - t) * GetRValue(top) + t * GetRValue(bottom));
        int gg = (int)((1.0f - t) * GetGValue(top) + t * GetGValue(bottom));
        int bb = (int)((1.0f - t) * GetBValue(top) + t * GetBValue(bottom));
        setlinecolor(RGB(rr, gg, bb));
        line(0, y, WIDTH, y);
    }
}

static void textOut(int x, int y, const std::wstring& s, COLORREF col) {
    setbkmode(TRANSPARENT); settextcolor(col); outtextxy(x, y, s.c_str());
}

// --------- Spawning ---------
static bool nonOverlapSpawn(const Vec2& p, float r) {
    for (const auto& e : g_enemies) { if (length(e.pos - p) < (e.r + r + 8)) return false; }
    return true;
}

static void spawnEnemy() {
    std::uniform_int_distribution<int> side(0, 3);
    int s = side(rng);
    Enemy e; e.r = 16; e.hp = 2; e.t = 0;
    float margin = 40.0f;
    Vec2 p;
    if (s == 0)      p = { -margin, (float)(rand() % HEIGHT) };
    else if (s == 1) p = { (float)(WIDTH)+margin, (float)(rand() % HEIGHT) };
    else if (s == 2) p = { (float)(rand() % WIDTH), -margin };
    else          p = { (float)(rand() % WIDTH), (float)(HEIGHT)+margin };

    for (int i = 0; i < 6; i++) {
        if (nonOverlapSpawn(p, 16.0f)) break;
        p.x = (float)(rand() % WIDTH); p.y = (float)(rand() % HEIGHT);
    }

    e.pos = p;
    Vec2 toP = norm(g_player.pos - e.pos);
    std::normal_distribution<float> noise(0.f, 0.28f);
    Vec2 dir = norm(Vec2(toP.x + noise(rng), toP.y + noise(rng)));
    e.vel = dir * (90.0f + (float)(rand() % 70));
    g_enemies.push_back(e);
}

static void spawnPower(const Vec2& p) { Powerup u; u.pos = p; u.kind = rand() % 3; u.r = 10.0f; g_powerups.push_back(u); }
static void spawnBurst(const Vec2& p, COLORREF c) {
    for (int i = 0; i < 16; i++) {
        float a = (float)i / 16.0f * 6.28318f;
        Particle pr; pr.pos = p; pr.vel = { std::cos(a) * (60.0f + (float)(rand() % 80)), std::sin(a) * (60.0f + (float)(rand() % 80)) }; pr.life = 0.45f + (float)(rand() % 100) / 400.0f; pr.col = c; g_particles.push_back(pr);
    }
}

// --------- Reset ---------
static void resetGame() {
    g_player = Player();
    g_player.pos = { WIDTH / 2.0f, HEIGHT / 2.0f };
    g_enemies.clear(); g_bullets.clear(); g_particles.clear(); g_powerups.clear();
    g_over = false; g_paused = false;
}

// --------- Input ---------
static bool keyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// --------- Update ---------
static void updateGame(float dt) {
    if (g_over || g_paused) return;

    // --- input / movement ---
    Vec2 acc{ 0,0 };
    if (keyDown('W') || keyDown(VK_UP)) acc.y -= 1.0f;
    if (keyDown('S') || keyDown(VK_DOWN)) acc.y += 1.0f;
    if (keyDown('A') || keyDown(VK_LEFT)) acc.x -= 1.0f;
    if (keyDown('D') || keyDown(VK_RIGHT)) acc.x += 1.0f;
    acc = norm(acc) * 520.0f;

    g_player.vel = g_player.vel * 0.90f + acc * dt;
    g_player.pos = g_player.pos + g_player.vel * dt;
    g_player.pos.x = clampf(g_player.pos.x, g_player.r, (float)WIDTH - g_player.r);
    g_player.pos.y = clampf(g_player.pos.y, g_player.r, (float)HEIGHT - g_player.r);

    // --- shooting ---
    g_player.shootCd -= dt; if (g_player.shootCd < 0.0f) g_player.shootCd = 0.0f;
    bool shoot = keyDown(VK_SPACE);
    float gap = (g_player.rapid > 0.0f ? 0.08f : 0.18f);
    if (shoot && g_player.shootCd <= 0.0f) {
        if (g_player.burst > 0.0f) {
            for (int i = -2; i <= 2; i++) {
                Bullet b; b.pos = g_player.pos; float ang = -3.14159f / 2.0f + i * 0.16f; b.vel = { (float)std::cos(ang) * 380.0f, (float)std::sin(ang) * 380.0f }; b.friendly = true; g_bullets.push_back(b);
            }
        }
        else {
            Bullet b; b.pos = g_player.pos; b.vel = { 0.0f,-420.0f }; b.friendly = true; g_bullets.push_back(b);
        }
        g_player.shootCd = gap;
    }

    if (keyDown('P')) g_paused = true;

    if (g_player.rapid > 0.0f) g_player.rapid -= dt; else g_player.rapid = 0.0f;
    if (g_player.burst > 0.0f) g_player.burst -= dt; else g_player.burst = 0.0f;

    // --- spawn enemies ---
    static double enemyAcc = 0.0; enemyAcc += dt; if (enemyAcc > 0.7) { enemyAcc = 0.0; spawnEnemy(); }

    // --- enemies ---
    for (auto& e : g_enemies) { e.t += dt; e.pos = e.pos + e.vel * dt; }

    for (auto& e : g_enemies) {
        if (e.pos.x<-60.0f || e.pos.x>(float)WIDTH + 60.0f || e.pos.y<-60.0f || e.pos.y>(float)HEIGHT + 60.0f) { Vec2 d = norm(g_player.pos - e.pos); e.vel = d * (100.0f + (float)(rand() % 80)); }
    }

    // --- enemy bullets ---
    static double shootAcc = 0.0; shootAcc += dt; if (shootAcc > 0.6) { shootAcc = 0.0; for (auto& e : g_enemies) { if (rand() % 3 == 0) { Bullet b; b.pos = e.pos; Vec2 d = norm(g_player.pos - e.pos); b.vel = { d.x * 250.0f,d.y * 250.0f }; b.friendly = false; g_bullets.push_back(b); } } }

    // --- bullets ---
    for (auto& b : g_bullets) { b.pos = b.pos + b.vel * dt; b.life -= dt; }
    g_bullets.erase(std::remove_if(g_bullets.begin(), g_bullets.end(), [](const Bullet& b) { return b.life <= 0.0f || b.pos.x<-20.0f || b.pos.x>(float)WIDTH + 20.0f || b.pos.y<-20.0f || b.pos.y>(float)HEIGHT + 20.0f; }), g_bullets.end());

    // collisions: player bullets vs enemies
    for (auto& b : g_bullets) { if (!b.friendly) continue; for (auto& e : g_enemies) { float d = length(e.pos - b.pos); if (d < e.r + b.r) { e.hp--; b.life = 0.0f; spawnBurst(b.pos, RGB(255, 160, 60)); if (e.hp <= 0) { g_player.score += 10; spawnBurst(e.pos, RGB(255, 80, 120)); if (rand() % 4 == 0) spawnPower(e.pos); e.pos.x = -9999.0f; } } } }
    g_enemies.erase(std::remove_if(g_enemies.begin(), g_enemies.end(), [](const Enemy& e) { return e.pos.x < -900.0f; }), g_enemies.end());

    // collisions: enemy bullets vs player
    for (auto& b : g_bullets) { if (b.friendly) continue; float d = length(g_player.pos - b.pos); if (d < g_player.r + b.r) { b.life = 0.0f; g_player.hp--; spawnBurst(g_player.pos, RGB(255, 255, 255)); if (g_player.hp <= 0) g_over = true; } }

    // collisions: enemies vs player (separate + damage)
    for (auto& e : g_enemies) { float d = length(g_player.pos - e.pos); float rr = g_player.r + e.r; if (d < rr) { Vec2 n = (d > 0.0f ? (e.pos - g_player.pos) * (1.0f / d) : Vec2{ 1.0f,0.0f }); float push = rr - d; e.pos = e.pos + n * (push * 0.7f); g_player.pos = g_player.pos - n * (push * 0.3f); g_player.hp--; spawnBurst(g_player.pos, RGB(255, 255, 255)); if (g_player.hp <= 0) g_over = true; } }

    // powerups
    for (auto& u : g_powerups) { u.t += dt; float d = length(g_player.pos - u.pos); if (d < g_player.r + u.r) { u.taken = true; if (u.kind == 0) { int nh = g_player.hp + 1; g_player.hp = (nh > 7 ? 7 : nh); } else if (u.kind == 1) g_player.rapid = 8.0f; else g_player.burst = 7.0f; spawnBurst(u.pos, RGB(120, 220, 255)); } }
    g_powerups.erase(std::remove_if(g_powerups.begin(), g_powerups.end(), [](const Powerup& u) { return u.taken; }), g_powerups.end());

    // particles
    for (auto& p : g_particles) { p.life -= dt; p.pos = p.pos + p.vel * dt; p.vel = p.vel * 0.92f; }
    g_particles.erase(std::remove_if(g_particles.begin(), g_particles.end(), [](const Particle& p) { return p.life <= 0.0f; }), g_particles.end());
}

// --------- Render ---------
static void render() {
    gradientBackground(RGB(18, 24, 32), RGB(8, 10, 14));

    setlinecolor(RGB(30, 40, 54));
    for (int x = 0; x < WIDTH; x += 40) { line(x, 0, x, HEIGHT); }
    for (int y = 0; y < HEIGHT; y += 40) { line(0, y, WIDTH, y); }

    drawCircle((int)g_player.pos.x, (int)g_player.pos.y, (int)g_player.r, RGB(120, 220, 255), RGB(30, 100, 140));

    for (auto& e : g_enemies) { drawCircle((int)e.pos.x, (int)e.pos.y, (int)e.r, RGB(255, 90, 130), RGB(130, 20, 60)); }

    for (auto& b : g_bullets) { COLORREF c = b.friendly ? RGB(255, 210, 90) : RGB(255, 255, 255); drawCircle((int)b.pos.x, (int)b.pos.y, (int)b.r, c, RGB(40, 40, 40)); }

    for (auto& p : g_particles) { int r = (int)(2.0f + 3.0f * p.life); drawCircle((int)p.pos.x, (int)p.pos.y, r, p.col, p.col); }

    for (auto& u : g_powerups) { COLORREF c = u.kind == 0 ? RGB(80, 230, 120) : (u.kind == 1 ? RGB(120, 160, 255) : RGB(240, 120, 255)); drawCircle((int)u.pos.x, (int)u.pos.y, (int)u.r, c, RGB(30, 30, 30)); }

    settextstyle(18, 0, L"Consolas");
    std::wstring hud = L"HP: " + std::to_wstring(g_player.hp) + L"   Score: " + std::to_wstring(g_player.score);
    if (g_player.rapid > 0.0f) hud += L"   Rapid:" + std::to_wstring((int)std::ceil(g_player.rapid));
    if (g_player.burst > 0.0f) hud += L"   Burst:" + std::to_wstring((int)std::ceil(g_player.burst));
    textOut(12, 10, hud, RGB(230, 240, 255));

    if (g_paused)  textOut(WIDTH / 2 - 120, HEIGHT / 2 - 10, L"PAUSED - Press O to resume", RGB(240, 240, 240));
    if (g_over)    textOut(WIDTH / 2 - 150, HEIGHT / 2 - 10, L"GAME OVER - Press R to restart", RGB(255, 220, 220));
}

// --------- Main ---------
int main() {
    initgraph(WIDTH, HEIGHT); // EasyX window
    setbkcolor(RGB(0, 0, 0)); cleardevice();
    setbkmode(TRANSPARENT);
    BeginBatchDraw();

    resetGame();

    double last = nowSec();
    while (g_running) {
        while (_kbhit()) { (void)_getch(); }

        if (GetAsyncKeyState(VK_ESCAPE) & 1) { break; }
        if (GetAsyncKeyState('O') & 1) { g_paused = false; }
        if ((GetAsyncKeyState('R') & 1) && g_over) { resetGame(); }

        double t = nowSec(); float dt = (float)(t - last); last = t;
        if (dt < 0.0f) dt = 0.0f; if (dt > 0.033f) dt = 0.033f;

        updateGame(dt);

        cleardevice();
        render();
        FlushBatchDraw();
        Sleep(1);
    }

    EndBatchDraw();
    closegraph();
    return 0;
}
