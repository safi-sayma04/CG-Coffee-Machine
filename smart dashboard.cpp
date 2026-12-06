#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>

#ifdef __APPLE__
#include <GLUT/glut.h>
#else
#include <GL/glut.h>
#endif

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

using namespace std;

#include <cmath>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>

#ifdef __APPLE__
#include <GLUT/glut.h>
#else
#include <GL/glut.h>
#endif

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

using namespace std;

static const float PI = 3.14159265358979f;
static const int WIN_W = 900, WIN_H = 840, CY = 112;   // canvas = 900x600, coffee machine scene in the centre

struct P { float x, y; };
typedef vector<P> Poly;
struct C { float r, g, b, a; };
struct Stop { float t; C c; };
typedef vector<Stop> SS;

static float gA = 1.0f;   // globalAlpha
static C rgba(float r, float g, float b, float a = 1) { return { r / 255, g / 255, b / 255, a }; }
static C hex(unsigned h, float a = 1) { return { ((h >> 16) & 255) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f, a }; }
static void setc(C c) { glColor4f(c.r, c.g, c.b, c.a * gA); }
static C lerpC(C a, C b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t }; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float ease(float t) { t = max(0.f, min(1.f, t)); return t * t * (3 - 2 * t); }
static float rnd() { return rand() / (float)RAND_MAX; }

static C sampleS(const SS& s, float t) {
    if (t <= s.front().t) return s.front().c;
    if (t >= s.back().t) return s.back().c;
    for (size_t i = 0; i + 1 < s.size(); i++)
        if (t <= s[i + 1].t) { float u = (t - s[i].t) / (s[i + 1].t - s[i].t); return lerpC(s[i].c, s[i + 1].c, u); }
    return s.back().c;
}

// ============================================================ paints / shapes
struct Paint { bool grad = false; int axis = 0; float a0 = 0, a1 = 1; C c{ 0, 0, 0, 1 }; SS s; };
static Paint S(C c) { Paint p; p.c = c; return p; }
static Paint G(int axis, float a0, float a1, SS s) { Paint p; p.grad = true; p.axis = axis; p.a0 = a0; p.a1 = a1; p.s = s; return p; }
static Paint GX(float a0, float a1, SS s) { return G(0, a0, a1, s); }
static Paint GY(float a0, float a1, SS s) { return G(1, a0, a1, s); }
static Paint chrome(float x0, float w) { return GX(x0, x0 + w, SS{ {0, hex(0x8d949e)}, {.5f, hex(0xf2f4f7)}, {1, hex(0x8d949e)} }); }

static Poly clipAxis(const Poly& in, int axis, float v, bool keepGE) {
    Poly out; size_t n = in.size();
    for (size_t i = 0; i < n; i++) {
        P a = in[i], b = in[(i + 1) % n];
        float av = axis ? a.y : a.x, bv = axis ? b.y : b.x;
        bool ain = keepGE ? av >= v : av <= v, bin = keepGE ? bv >= v : bv <= v;
        if (ain) out.push_back(a);
        if (ain != bin) { float t = (v - av) / (bv - av); out.push_back({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t }); }
    }
    return out;
}

template <class F> static void fan(const Poly& p, F col) {
    if (p.size() < 3) return;
    P c{ 0, 0 };
    for (auto& q : p) { c.x += q.x; c.y += q.y; }
    c.x /= p.size(); c.y /= p.size();
    glBegin(GL_TRIANGLE_FAN);
    setc(col(c)); glVertex2f(c.x, c.y);
    for (auto& q : p) { setc(col(q)); glVertex2f(q.x, q.y); }
    setc(col(p[0])); glVertex2f(p[0].x, p[0].y);
    glEnd();
}

static void fill(const Poly& p, const Paint& pt) {
    if (!pt.grad) { C c = pt.c; fan(p, [&](P) { return c; }); return; }
    const int N = 32; float span = pt.a1 - pt.a0;
    for (int i = 0; i < N; i++) {
        Poly q = p;
        if (i > 0) q = clipAxis(q, pt.axis, pt.a0 + span * i / N, true);
        if (i < N - 1) q = clipAxis(q, pt.axis, pt.a0 + span * (i + 1) / N, false);
        if (q.size() < 3) continue;
        fan(q, [&](P v) { float t = ((pt.axis ? v.y : v.x) - pt.a0) / span; return sampleS(pt.s, t); });
    }
}

static Poly rrect(float x, float y, float w, float h, float r) {
    r = min(r, min(w, h) / 2); Poly p; const int n = 8;
    auto arc = [&](float cx, float cy, float a0) { for (int i = 0; i <= n; i++) { float a = a0 + PI / 2 * i / n; p.push_back({ cx + r * cosf(a), cy + r * sinf(a) }); } };
    arc(x + w - r, y + r, -PI / 2); arc(x + w - r, y + h - r, 0); arc(x + r, y + h - r, PI / 2); arc(x + r, y + r, PI);
    return p;
}
static void rr(float x, float y, float w, float h, float r, const Paint& pt) { fill(rrect(x, y, w, h, r), pt); }
static void rect(float x, float y, float w, float h, const Paint& pt) { fill(Poly{ {x, y}, {x + w, y}, {x + w, y + h}, {x, y + h} }, pt); }

// ellipse centred (cx,cy), radii rx,ry, rotated by rot about the origin, then translated by (ox,oy)
static Poly ellT(float cx, float cy, float rx, float ry, float rot, float ox, float oy, int n = 40) {
    Poly p; float cr = cosf(rot), sr = sinf(rot);
    for (int i = 0; i < n; i++) {
        float a = 2 * PI * i / n; float lx = cx + rx * cosf(a), ly = cy + ry * sinf(a);
        p.push_back({ ox + lx * cr - ly * sr, oy + lx * sr + ly * cr });
    }
    return p;
}
static Poly ell(float cx, float cy, float rx, float ry, int n = 40) { return ellT(cx, cy, rx, ry, 0, 0, 0, n); }
static void circle(float cx, float cy, float r, C c) { fill(ell(cx, cy, r, r, 36), S(c)); }

static vector<P> arcP(float cx, float cy, float r, float a0, float a1, int n = 24) {
    vector<P> v; for (int i = 0; i <= n; i++) { float a = a0 + (a1 - a0) * i / n; v.push_back({ cx + r * cosf(a), cy + r * sinf(a) }); } return v;
}
static vector<P> quadP(P a, P c, P b, int n = 16) {
    vector<P> v; for (int i = 0; i <= n; i++) { float t = (float)i / n, u = 1 - t; v.push_back({ u * u * a.x + 2 * u * t * c.x + t * t * b.x, u * u * a.y + 2 * u * t * c.y + t * t * b.y }); } return v;
}
static vector<P> cubicP(P a, P c1, P c2, P b, int n = 20) {
    vector<P> v; for (int i = 0; i <= n; i++) { float t = (float)i / n, u = 1 - t;
        v.push_back({ u * u * u * a.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * b.x,
                      u * u * u * a.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * b.y }); } return v;
}

static void stroke(const vector<P>& pts, float w, C c, bool closed = false) {
    size_t n = pts.size(); if (n < 2) return;
    size_t segs = closed ? n : n - 1;
    setc(c);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < segs; i++) {
        P a = pts[i], b = pts[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
        if (len < 1e-6f) continue;
        float nx = -dy / len * w / 2, ny = dx / len * w / 2;
        glVertex2f(a.x + nx, a.y + ny); glVertex2f(b.x + nx, b.y + ny);
        glVertex2f(b.x - nx, b.y - ny); glVertex2f(a.x - nx, a.y - ny);
    }
    glEnd();
    if (w > 2) for (auto& q : pts) fill(ell(q.x, q.y, w / 2, w / 2, 12), S(c));
}
static void line(float x0, float y0, float x1, float y1, float w, C c) { stroke(vector<P>{ {x0, y0}, {x1, y1} }, w, c); }
static void ring(float cx, float cy, float r, float w, C c) { stroke(arcP(cx, cy, r, 0, 2 * PI, 48), w, c, true); }

// radial gradient disc/ellipse; stops' t are fractions of R
static void radial(float cx, float cy, float R, const SS& s, float ys = 1, bool inner = true) {
    const int n = 40;
    if (inner && s[0].t > 0) {
        float r0 = s[0].t * R;
        fan(ell(cx, cy, r0, r0 * ys, n), [&](P) { return s[0].c; });
    }
    for (size_t k = 0; k + 1 < s.size(); k++) {
        float r0 = s[k].t * R, r1 = s[k + 1].t * R;
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= n; i++) {
            float a = 2 * PI * i / n, ca = cosf(a), sa = sinf(a);
            setc(s[k].c);     glVertex2f(cx + ca * r0, cy + sa * r0 * ys);
            setc(s[k + 1].c); glVertex2f(cx + ca * r1, cy + sa * r1 * ys);
        }
        glEnd();
    }
}

// ============================================================ text
static int tw(void* f, const string& s) { int w = 0; for (unsigned char ch : s) w += glutBitmapWidth(f, ch); return w; }
static void text(const string& s, float x, float y, void* f, C c, bool center = true) {
    setc(c);
    float w = center ? tw(f, s) / 2.f : 0;
    glRasterPos2f(x - w, y);
    for (unsigned char ch : s) glutBitmapCharacter(f, ch);
}


// ============================================================
// SMART DASHBOARD ONLY - standalone demo state
// These values replace the coffee-machine state used by the original module.
static int stage = 0;                 // 0 = idle
static float gr = 0, shot = 0, milkF = 0;
static float press = 8.5f;
struct DashboardDrinkType { bool water; };
static DashboardDrinkType dashboardDrink = { false };
static DashboardDrinkType* T = &dashboardDrink;

// ============================================================
// SMART DASHBOARD MODULE
static const char* SD_NAME[4] = { "Water", "Beans", "Milk", "Cups" };
static const char* SD_UP[4]   = { "WATER", "BEANS", "MILK", "CUPS" };
static const float SD_X = 12, SD_Y = 118, SD_W = 190, SD_H = 382;     // panel position (left of the grinder)
static const float SD_LOW = 25.f;                                     // below this % = LOW warning + auto-refill

// ---- state
static float sdLev[4] = { 82, 64, 48, 80 };       // water, beans, milk, cups (percent; cups: 20 cups = 100 %)
static float sdTemp = 22;                         // boiler temperature (C), heats up when the program starts
static int sdCoffees = 0;                         // coffees made today
static int sdCleanLeft = 4;                       // drinks until the next auto-clean
static int sdRefill = -1;                         // meter that is being refilled (-1 = none)
static int sdCleanT = -1;                         // frames of the running auto-clean (-1 = not cleaning)
static int sdA = 0, sdPrevStage = 0;
static float sdPrevGr = 0, sdPrevShot = 0, sdPrevMilkF = 0;
static string sdStatus = "Heating up...";
static int sdKind = 1;                            // 0 ready (green), 1 busy (orange), 2 low (red), 3 service (blue)

static C sdLevelColor(float lev) {
    if (lev < SD_LOW) return hex(0xff4d4d);
    if (lev < 50) return hex(0xffc13d);
    return hex(0x3ddc84);
}
static void sdTextR(const string& s, float x, float y, void* f, C c) { text(s, x - tw(f, s), y, f, c, false); }

// ---------------- update: consumption, refill, cleaning, temperature, status
static void sdUpdate() {
    sdA++;
    // consumption follows what the machine is doing (read-only)
    float d;
    d = gr - sdPrevGr;       if (d > 0 && stage == 1) sdLev[1] -= d * 7;        // grinding uses beans
    d = shot - sdPrevShot;   if (d > 0 && stage == 7) sdLev[0] -= d * 6;        // espresso shot uses water
    d = milkF - sdPrevMilkF; if (d > 0) { if (T->water) sdLev[0] -= d * 10; else sdLev[2] -= d * 12; }   // hot water or milk
    sdPrevGr = gr; sdPrevShot = shot; sdPrevMilkF = milkF;
    if (stage == 10 && sdPrevStage != 10) { sdCoffees++; sdLev[3] -= 5; if (sdCleanLeft > 0) sdCleanLeft--; }   // one cup used
    sdPrevStage = stage;

    // boiler temperature
    float target = 92.f;
    if (stage == 7) target = 90.f;
    if (stage == 9 && !T->water) target = 96.f;                                 // steaming milk
    sdTemp += (target - sdTemp) * .025f;

    // auto-refill when idle
    if (sdRefill >= 0) {
        sdLev[sdRefill] += .7f;
        if (sdLev[sdRefill] >= 100.f) { sdLev[sdRefill] = 100.f; sdRefill = -1; }
    } else if (stage == 0 || stage == 10) {
        int low = -1; float lowest = SD_LOW;
        for (int i = 0; i < 4; i++) if (sdLev[i] < lowest) { lowest = sdLev[i]; low = i; }
        if (low >= 0) sdRefill = low;
    }
    // auto-clean when the counter is used up and the machine is idle
    if (sdCleanT >= 0) { sdCleanT++; if (sdCleanT >= 200) { sdCleanT = -1; sdCleanLeft = 5; } }
    else if (sdRefill < 0 && stage == 0 && sdCleanLeft == 0 && sdTemp > 85) sdCleanT = 0;

    for (int i = 0; i < 4; i++) sdLev[i] = max(0.f, min(100.f, sdLev[i]));

    // status line
    int lowIdx = -1; for (int i = 0; i < 4; i++) if (sdLev[i] < SD_LOW) { lowIdx = i; break; }
    if (sdRefill >= 0)        { sdStatus = string("Refilling ") + SD_UP[sdRefill] + "..."; sdKind = 3; }
    else if (sdCleanT >= 0)   { sdStatus = "Cleaning machine..."; sdKind = 3; }
    else if (sdTemp < 88)     { sdStatus = "Heating up..."; sdKind = 1; }
    else if (stage >= 1 && stage <= 9) { sdStatus = "Brewing..."; sdKind = 1; }
    else if (lowIdx >= 0)     { sdStatus = string("LOW ") + SD_UP[lowIdx]; sdKind = 2; }
    else if (stage == 10)     { sdStatus = "Drink served"; sdKind = 0; }
    else                      { sdStatus = "Ready"; sdKind = 0; }
}

// ---------------- one round gauge (value in the middle, label below)
static void sdGauge(float cx, float cy, float r, float frac, C col, const string& value, const string& label) {
    const float a0 = PI * .75f, a1 = PI * 2.25f;
    frac = max(0.f, min(1.f, frac));
    stroke(arcP(cx, cy, r, a0, a1, 32), 5, rgba(255, 255, 255, .12f));
    if (frac > .01f) stroke(arcP(cx, cy, r, a0, a0 + (a1 - a0) * frac, 32), 5, col);
    float na = a0 + (a1 - a0) * frac;                                   // small needle tick at the end of the arc
    line(cx + cosf(na) * (r - 7), cy + sinf(na) * (r - 7), cx + cosf(na) * (r + 5), cy + sinf(na) * (r + 5), 2, hex(0xf2f3f5));
    text(value, cx, cy + 4, GLUT_BITMAP_HELVETICA_12, hex(0xf2f3f5));
    text(label, cx, cy + r + 20, GLUT_BITMAP_HELVETICA_10, hex(0xaeb4bd));
}

// ---------------- draw

static void sdDraw() {
    // Slightly smaller dashboard, shifted down so it stays clear of the TOP VIEW label.
    glPushMatrix();
    glTranslatef(12.f, 151.f, 0.f);
    glScalef(.85f, .85f, 1.f);
    glTranslatef(-12.f, -118.f, 0.f);

    const C GREY = hex(0xaeb4bd), WHITE = hex(0xf2f3f5);
    float blink = .55f + .45f * sinf(sdA * .25f);

    // card
    rr(SD_X, SD_Y + 4, SD_W, SD_H, 16, S(rgba(0, 0, 0, .35f)));
    rr(SD_X, SD_Y, SD_W, SD_H, 16, GY(SD_Y, SD_Y + SD_H, SS{ {0, hex(0x1c2027)}, {1, hex(0x101216)} }));
    stroke(rrect(SD_X, SD_Y, SD_W, SD_H, 16), 1.5f, rgba(255, 154, 90, .5f), true);
    rr(SD_X, SD_Y, SD_W, 4, 2, S(hex(0xff7a3d)));
    text("SMART DASHBOARD", SD_X + SD_W / 2, 142, GLUT_BITMAP_HELVETICA_12, hex(0xff9a5a));
    rect(SD_X + 10, 150, SD_W - 20, 1, S(rgba(255, 154, 90, .35f)));

    // status row: glowing LED (+ spinner while busy) and text
    C kc = sdKind == 0 ? hex(0x3ddc84) : sdKind == 1 ? hex(0xff9a5a) : sdKind == 2 ? hex(0xff4d4d) : hex(0x4aa3ff);
    C glow = kc;
    glow.a = .5f * (sdKind == 2 ? blink : 1.f);
    C none = kc;
    none.a = 0;

    radial(30, 166, 15, SS{ {0, glow}, {1, none} });
    circle(30, 166, 5, kc);

    if (sdKind == 1 || sdKind == 3) {
        float a = sdA * .15f;
        stroke(arcP(30, 166, 9, a, a + PI * 1.2f, 10), 2, kc);
    }

    C tc = (sdKind == 2) ? C{ kc.r, kc.g, kc.b, blink } : WHITE;
    text(sdStatus, 46, 170, GLUT_BITMAP_HELVETICA_12, tc, false);

    // the four meters
    for (int i = 0; i < 4; i++) {
        float y0 = 184 + i * 38, lev = sdLev[i];
        bool low = lev < SD_LOW, refilling = (sdRefill == i);
        C col = refilling ? hex(0x4aa3ff) : sdLevelColor(lev);

        text(SD_NAME[i], 22, y0 + 11, GLUT_BITMAP_HELVETICA_12, GREY, false);

        char b[16];

        if (i < 3)
            snprintf(b, sizeof b, "%d%%", (int)(lev + .5f));
        else
            snprintf(b, sizeof b, "%d", (int)(lev / 5.f + .5f));

        sdTextR(b, SD_X + SD_W - 12, y0 + 11, GLUT_BITMAP_HELVETICA_12,
            (low && !refilling) ? C{ col.r, col.g, col.b, blink } : WHITE);

        rr(22, y0 + 17, 168, 11, 5.5f, S(rgba(255, 255, 255, .10f)));

        float w = max(8.f, 168.f * lev / 100.f);

        if (lev > .5f) {
            float saved = gA;
            if (low && !refilling) gA = blink;

            rr(22, y0 + 17, w, 11, 5.5f, S(col));
            rr(24, y0 + 18.5f, max(4.f, w - 4), 3.5f, 1.8f,
                S(rgba(255, 255, 255, .25f)));

            gA = saved;
        }

        line(22 + 168 * SD_LOW / 100.f, y0 + 15,
             22 + 168 * SD_LOW / 100.f, y0 + 30,
             1, rgba(255, 255, 255, .25f));
    }

    // gauges: boiler temperature + pressure
    float tf = max(0.f, min(1.f, (sdTemp - 20.f) / 80.f));

    char t1[16], t2[16];

    snprintf(t1, sizeof t1, "%d", (int)(sdTemp + .5f));
    snprintf(t2, sizeof t2, "%.1f", press);

    sdGauge(SD_X + 48, 372, 25, tf,
        lerpC(hex(0x4aa3ff), hex(0xff7a3d), tf),
        string(t1) + "\xB0" "C", "Boiler");

    sdGauge(SD_X + 142, 372, 25, press / 9.f,
        hex(0xff9a5a), t2, "Pressure (bar)");

    // footer
    rect(22, 420, 168, 1, S(rgba(255, 255, 255, .10f)));

    text("Coffees today", 22, 438, GLUT_BITMAP_HELVETICA_12, GREY, false);

    char c1[16];
    snprintf(c1, sizeof c1, "%d", sdCoffees);

    sdTextR(c1, SD_X + SD_W - 12, 438, GLUT_BITMAP_HELVETICA_12, WHITE);

    text("Next auto-clean", 22, 456, GLUT_BITMAP_HELVETICA_12, GREY, false);

    // Next auto-clean text (without std::to_string)
    char nc[32];

    if (sdCleanT >= 0)
        snprintf(nc, sizeof(nc), "running");
    else if (sdCleanLeft == 0)
        snprintf(nc, sizeof(nc), "due");
    else
        snprintf(nc, sizeof(nc), "%d drinks", sdCleanLeft);

    sdTextR(nc, SD_X + SD_W - 12, 456, GLUT_BITMAP_HELVETICA_12, WHITE);

    // Separate manual cleaning button (independent of the main Reset button)
    bool cleanEnabled = (stage == 0 || stage == 10) &&
                        sdRefill < 0 && sdCleanT < 0;
    C cleanBg = cleanEnabled ? hex(0x237a55) : hex(0x454a53);
    rr(22, 470, 168, 24, 8, S(cleanBg));
    rr(25, 472, 162, 8, 4, S(rgba(255, 255, 255, .10f)));
    text(sdCleanT >= 0 ? "CLEANING..." : "CLEAN MACHINE",
         106, 486, GLUT_BITMAP_HELVETICA_12, hex(0xffffff));

    // auto-clean / refill progress bar under the status text
    if (sdCleanT >= 0 || sdRefill >= 0) {
        float prog = sdCleanT >= 0 ? sdCleanT / 200.f : sdLev[sdRefill] / 100.f;

        rr(46, 176, 140, 3, 1.5f, S(rgba(255, 255, 255, .12f)));
        rr(46, 176, max(3.f, 140.f * prog), 3, 1.5f, S(hex(0x4aa3ff)));
    }

    glPopMatrix();
}


// Smart Dashboard mouse control: starts only the dashboard cleaning cycle.
// It does not call reset() or change the coffee-making stage.
static bool sdMouse(int x, int y) {
    float cy = (float)(y - CY);

    // Match the scaled dashboard button hit area.
    if (x < 20 || x > 164 || cy < 450 || cy > 472)
        return false;

    if ((stage == 0 || stage == 10) && sdRefill < 0 && sdCleanT < 0)
        sdCleanT = 0;

    return true;
}

// ============================================================
// Standalone window: only the Smart Dashboard is displayed.
static void display() {
    glClearColor(0.055f, 0.065f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glPushMatrix();
    glTranslatef(0, (float)CY, 0);
    sdDraw();
    glPopMatrix();

    glutSwapBuffers();
}

static void reshape(int w, int h) {
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
}

static void update(int) {
    sdUpdate();
    glutPostRedisplay();
    glutTimerFunc(16, update, 0);
}

static void mouse(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON && state == GLUT_DOWN) {
        sdMouse(x, y);
        glutPostRedisplay();
    }
}

static void keyboard(unsigned char key, int, int) {
    if (key == 27) exit(0);
    if (key == 'c' || key == 'C') {
        if ((stage == 0 || stage == 10) && sdRefill < 0 && sdCleanT < 0)
            sdCleanT = 0;
    }
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_MULTISAMPLE);
    glutInitWindowSize(WIN_W, WIN_H);
    glutCreateWindow("Smart Dashboard Only");

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_MULTISAMPLE);

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutMouseFunc(mouse);
    glutKeyboardFunc(keyboard);
    glutTimerFunc(16, update, 0);

    glutMainLoop();
    return 0;
}
