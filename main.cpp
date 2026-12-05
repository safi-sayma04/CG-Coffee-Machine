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

static const float PI = 3.14159265358979f;
static const int WIN_W = 900, WIN_H = 840, CY = 112;
static int MX = -100, MY = -100;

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


static void shadow(float x, float y, float rx, float ry, float a) {
    radial(x, y, rx, SS{ {0, rgba(0, 0, 0, a)}, {1, rgba(0, 0, 0, 0)} }, ry / rx);
}

// =====================================================================================================
// SNACK BAR MODULE (Tasfia)
// Self-contained module. All names start with sn / SN_
// Required hooks:
// snackBar();                         in drawCanvas()
// snackUpdate();                      in update()
// if (snackMouse(x, y)) return;        in mouse()
// =====================================================================================================

static const int SN_N = 9;
static const char* SN_NAME[SN_N + 1] = {
    "", "Croissant", "Cookie", "Donut", "Muffin",
    "Sandwich", "Cupcake", "Cake Slice", "Brownie", "Macarons"
};

// Layout
static const float SN_CASE_X = 672, SN_CASE_W = 216;
static const float SN_COLX[3] = { 712, 780, 848 };
static const float SN_ROWY[3] = { 262, 360, 458 };
static const float SN_PX = 735, SN_PY = 552;
static const float SN_SC_CASE = .75f, SN_SC_PLATE = .85f;
static const int SN_OUT_FRAMES = 40;

// State
static vector<int> snOn;
static int snT = 0;

static int snOut = 0, snOutT = 0;
static int snFlashK = 0, snFlashT = 0;

static string snMsg = "Tap snacks to add";

// Plate
static void snPlate() {
    shadow(SN_PX, SN_PY + 10, 82, 11, .5f);
    fill(ell(SN_PX, SN_PY + 3, 72, 14), S(hex(0xc9c9ce)));
    fill(ell(SN_PX, SN_PY, 72, 14), S(hex(0xf6f6f6)));
    fill(ell(SN_PX, SN_PY, 58, 10), S(hex(0xe6e6ea)));

    vector<P> hl;
    for (int i = 0; i <= 12; i++) {
        float a = PI * (1.05f + .4f * i / 12);
        hl.push_back({
            SN_PX + 66 * cosf(a),
            SN_PY + 12.5f * sinf(a)
        });
    }
    stroke(hl, 1.5f, rgba(255, 255, 255, .9f));
}

// Croissant
static void snCroissant() {
    const float X[5] = { -28, -15, 0, 15, 28 };
    const float Y[5] = { -5, -11, -14, -11, -5 };
    const float RX[5] = { 9, 12, 15, 12, 9 };
    const float RY[5] = { 7, 9, 11, 9, 7 };
    const float R[5] = { -.75f, -.4f, 0, .4f, .75f };
    const int order[5] = { 0, 4, 1, 3, 2 };

    for (int k = 0; k < 5; k++) {
        int i = order[k];
        fill(ellT(0, 0, RX[i], RY[i], R[i], X[i], Y[i], 20),
             S(i % 2 ? hex(0xe0a848) : hex(0xd18f33)));
        stroke(arcP(X[i], Y[i], RX[i] * .8f,
                    -PI * .1f, PI * .6f, 8),
               1, rgba(140, 80, 20, .45f));
        fill(ellT(-2, -3, RX[i] * .5f, RY[i] * .28f,
                  R[i], X[i], Y[i], 12),
             S(rgba(255, 226, 150, .55f)));
    }
}

// Cookie
static void snCookie() {
    fill(ell(0, -5, 24, 14), S(hex(0xb57a3a)));
    fill(ell(0, -8, 24, 14), S(hex(0xd9a560)));

    const float cx[9] = { -11, -3, 9, 14, -14, 2, -6, 8, 0 };
    const float cy[9] = { -12, -6, -12, -7, -6, -13, -10, -4, -9 };

    for (int i = 0; i < 9; i++)
        fill(ellT(0, 0, 3.2f, 2.2f, i * .7f,
                  cx[i], cy[i], 10),
             S(hex(0x4a2a14)));
}

// Donut
static void snDonut() {
    fill(ell(0, -5, 26, 14), S(hex(0xd79a52)));
    fill(ell(0, -8, 26, 14), S(hex(0xe8799b)));
    fill(ell(0, -9, 22, 11), S(hex(0xf08cab)));
    fill(ell(0, -8, 9, 5), S(hex(0xdcdce0)));

    const unsigned pal[4] = {
        0xffffff, 0xffd84a, 0x5ac8fa, 0x7ddc6f
    };

    for (int i = 0; i < 14; i++) {
        float a = i * 0.9f;
        float rad = 12.f + (i % 3) * 4.f;
        fill(ellT(0, 0, 2.4f, .9f, a * 3,
                  cosf(a) * rad,
                  -8 + sinf(a) * rad * .52f, 6),
             S(hex(pal[i % 4])));
    }
}

// Muffin
static void snMuffin() {
    fill(ell(0, -22, 25, 14), S(hex(0xc58a45)));
    fill(ell(-4, -26, 14, 6), S(rgba(255, 220, 160, .35f)));

    const float cx[5] = { -10, 0, 10, -3, 14 };
    const float cy[5] = { -24, -28, -23, -20, -19 };

    for (int i = 0; i < 5; i++)
        fill(ellT(0, 0, 2.6f, 1.8f, i * .8f,
                  cx[i], cy[i], 8),
             S(hex(0x4a2a14)));

    fill(Poly{ {-17, 0}, {17, 0}, {21, -17}, {-21, -17} },
         GX(-21, 21, SS{
             {0, hex(0xb98a4a)},
             {.5f, hex(0xe0b878)},
             {1, hex(0xb98a4a)}
         }));

    for (int x = -12; x <= 12; x += 6)
        line((float)x, 0, x * 1.2f, -17, 1,
             rgba(120, 80, 30, .5f));
}

// Sandwich
static void snSandwich() {
    rr(-28, -8, 56, 8, 3, S(hex(0xe3c28a)));
    rr(-28, -11, 56, 3, 1, S(hex(0xf2cf4a)));
    rr(-28, -15, 56, 4, 2, S(hex(0xd9442f)));

    vector<P> lz;
    for (int i = 0; i <= 12; i++)
        lz.push_back({
            -30.f + i * 5,
            -16.5f + (i % 2 ? 1.5f : -1.5f)
        });

    stroke(lz, 4, hex(0x5aa84a));
    rr(-28, -25, 56, 8, 3, S(hex(0xebcd96)));

    for (int i = 0; i < 6; i++)
        fill(ellT(0, 0, 1.6f, 1.0f, i * .6f,
                  -20.f + i * 8,
                  -21.f + (i % 2) * 2.f, 6),
             S(hex(0xa67c3a)));

    line(0, -27, 0, -44, 1.5f, hex(0xc9a46a));
    fill(Poly{ {0, -44}, {11, -40}, {0, -36} },
         S(hex(0xe0392d)));
}

// Cupcake
static void snCupcake() {
    fill(Poly{ {-14, 0}, {14, 0}, {18, -15}, {-18, -15} },
         GX(-18, 18, SS{
             {0, hex(0x3fa9a0)},
             {.5f, hex(0x6fd0c6)},
             {1, hex(0x3fa9a0)}
         }));

    for (int x = -10; x <= 10; x += 5)
        line((float)x, 0, x * 1.25f, -15, 1,
             rgba(20, 90, 85, .45f));

    fill(ell(0, -17, 20, 8), S(hex(0xf7a6c3)));
    fill(ell(0, -24, 15, 7), S(hex(0xf9b9d0)));
    fill(ell(0, -30, 10, 6), S(hex(0xfbc9dc)));
    fill(ell(-3, -31, 4, 2, 10), S(rgba(255, 255, 255, .5f)));

    circle(0, -37, 4.5f, hex(0xd6203a));
    circle(-1.5f, -38.5f, 1.4f, rgba(255, 255, 255, .6f));
    line(0, -41, 2, -46, 1.2f, hex(0x4a7a2c));
}

// Cake Slice
static void snCake() {
    rr(-24, -9, 48, 9, 2, S(hex(0xe9c47c)));
    rr(-24, -13, 48, 4, 1, S(hex(0xfff4dc)));
    rr(-24, -22, 48, 9, 2, S(hex(0xe9c47c)));
    rr(-25, -27, 50, 6, 3, S(hex(0xf08cab)));

    fill(ell(0, -32, 7, 6, 20), S(hex(0xd6203a)));
    fill(ell(0, -37, 5, 2.2f, 12), S(hex(0x4a9a3c)));

    for (int i = 0; i < 4; i++)
        rect(-3.f + (i % 2) * 5,
             -34.f + (i / 2) * 4,
             1, 1, S(hex(0xffe08a)));
}

// Brownie
static void snBrownie() {
    rr(-24, -12, 46, 12, 2, S(hex(0x4a2a1a)));
    rr(-20, -25, 46, 13, 2, S(hex(0x5a3322)));
    rr(-20, -25, 46, 3, 1, S(rgba(255, 255, 255, .14f)));

    const float nx[4] = { -12, 0, 10, 18 };
    const float ny[4] = { -19, -17, -20, -18 };

    for (int i = 0; i < 4; i++)
        fill(ellT(0, 0, 3.4f, 2.2f, i * .9f,
                  nx[i], ny[i], 8),
             S(hex(0xc89a5b)));
}

// Macarons
static void snMacaron(float x, float y, unsigned col) {
    fill(ell(x, y + 3, 13, 5.5f, 20), S(hex(col)));
    rr(x - 11.5f, y - 2, 23, 5, 2, S(hex(0xfff2e0)));
    fill(ell(x, y - 2, 13, 6, 20), S(hex(col)));
    fill(ell(x - 3, y - 4, 6, 2, 10),
         S(rgba(255, 255, 255, .4f)));
}

static void snMacarons() {
    snMacaron(-16, -6, 0xf5a3bd);
    snMacaron(16, -6, 0x9fdcc1);
    snMacaron(0, -18, 0xc7a9e6);
}

// Draw selected snack
static void snDrawKind(int k) {
    switch (k) {
        case 1: snCroissant(); break;
        case 2: snCookie(); break;
        case 3: snDonut(); break;
        case 4: snMuffin(); break;
        case 5: snSandwich(); break;
        case 6: snCupcake(); break;
        case 7: snCake(); break;
        case 8: snBrownie(); break;
        case 9: snMacarons(); break;
    }
}

static void snDrawAt(int k, float x, float y, float sc) {
    glPushMatrix();
    glTranslatef(x, y, 0);
    glScalef(sc, sc, 1);
    snDrawKind(k);
    glPopMatrix();
}

// Helpers
static void snSlotPos(int k, float& x, float& y) {
    x = SN_COLX[(k - 1) % 3];
    y = SN_ROWY[(k - 1) / 3] - 2;
}

static void snFlight(int k, float f, float& x, float& y) {
    float sx, sy;
    snSlotPos(k, sx, sy);

    float ex = SN_PX, ey = SN_PY - 1;
    float qx = (sx + ex) / 2 + 10;
    float qy = sy - 40;
    float v = 1 - f;

    x = v * v * sx + 2 * v * f * qx + f * f * ex;
    y = v * v * sy + 2 * v * f * qy + f * f * ey;
}

static bool snHas(int k) {
    for (int i = 0; i < (int)snOn.size(); i++) {
        if (snOn[i] == k) return true;
    }
    return false;
}

// Remove specific snack
static void snRemove(int index) {
    if (index < 0 || index >= (int)snOn.size()) return;

    snOut = snOn[index];
    snOutT = 0;

    snMsg = string(SN_NAME[snOn[index]]) + " removed";

    snOn.erase(snOn.begin() + index);
}

// Add snack
static void snAdd(int k) {
    // Prevent duplicate snack
    for (int i = 0; i < (int)snOn.size(); i++) {
        if (snOn[i] == k) return;
    }

    // Maximum 3 snacks
    if (snOn.size() >= 3) {
        snMsg = "Maximum 3 snacks allowed";
        return;
    }

    snOn.push_back(k);

    snT = 0;
    snFlashK = k;
    snFlashT = 30;

    snMsg = string(SN_NAME[k]) + " added!";
}

// Update hook
// Standalone update: no Coffee Machine steam/puff dependency.
static void snackUpdate() {
    if (snFlashT > 0) snFlashT--;
    if (!snOn.empty()) snT++;
    if (snOut) {
        snOutT++;
        if (snOutT >= SN_OUT_FRAMES) { snOut = 0; snOutT = 0; }
    }
}

// Mouse hook
static bool snackMouse(int x, int y) {
    float cy = (float)(y - CY);

    // Remove a specific snack using its cross button
    for (int i = 0; i < (int)snOn.size(); i++) {
        float sx = SN_PX + (i - 1) * 38;
        float sy = SN_PY - 2;

        float cx = sx + 18;
        float crossY = sy - 43;

        if (x >= cx - 9 && x <= cx + 9 &&
            cy >= crossY - 9 && cy <= crossY + 9) {
            snRemove(i);
            return true;
        }
    }

    // Snacks in display case
    for (int k = 1; k <= SN_N; k++) {
        float sx, sy;
        snSlotPos(k, sx, sy);

        if (x >= sx - 34 && x <= sx + 34 &&
            cy >= sy - 48 && cy <= sy + 28) {
            snAdd(k);
            return true;
        }
    }

    return false;
}


// Main Snack Bar drawing function
static void snackBar() {
    const float L = SN_CASE_X;
    const float W = SN_CASE_W;
    const float IL = L + 6;
    const float IW = W - 12;

    float hy = (float)(MY - CY);

    shadow(L + W / 2, 498, 128, 12, .55f);

    // Sign
    rr(L - 4, 150, W + 8, 44, 8, S(hex(0x2b2f38)));
    rr(L, 154, W, 36, 5, S(hex(0x14171c)));
    rect(L + 8, 188, W - 16, 2, S(hex(0xff7a3d)));

    text("SNACK BAR", L + W / 2, 173,
         GLUT_BITMAP_TIMES_ROMAN_24, hex(0xff9a5a));

    text(snMsg, L + W / 2, 186,
         GLUT_BITMAP_TIMES_ROMAN_10,
         rgba(245, 245, 232, .85f));

    // Display case
    rr(L, 194, W, 280, 8, S(hex(0x2b2f38)));

    rr(IL, 200, IW, 266, 3,
       GY(200, 466, SS{
           {0, hex(0x2a2d34)},
           {1, hex(0x14161a)}
       }));

    rr(IL, 200, IW, 266, 3,
       GX(IL, IL + IW, SS{
           {0, rgba(255, 190, 120, 0)},
           {.5f, rgba(255, 190, 120, .20f)},
           {1, rgba(255, 190, 120, 0)}
       }));

    rr(L - 4, 468, W + 8, 27, 4,
       GY(468, 495, SS{
           {0, hex(0x3b414d)},
           {1, hex(0x12141a)}
       }));

    rect(L - 4, 468, W + 8, 2, S(hex(0xff7a3d)));

    // Shelves and snacks
    for (int r = 0; r < 3; r++) {
        float sy = SN_ROWY[r];

        rr(IL, sy, IW, 8, 2,
           GY(sy, sy + 8, SS{
               {0, hex(0x8a6a48)},
               {1, hex(0x4a3320)}
           }));

        rect(IL, sy + 8, IW, 3, S(rgba(0, 0, 0, .3f)));

        for (int c = 0; c < 3; c++) {
            int k = r * 3 + c + 1;
            float sx = SN_COLX[c];

            bool taken = snHas(k) ||
                (snOut == k && snOutT < SN_OUT_FRAMES);

            bool hover =
                (MX >= sx - 34 && MX <= sx + 34 &&
                 hy >= sy - 50 && hy <= sy + 28);

            bool fl = (snFlashK == k && snFlashT > 0);

            if (hover)
                rr(sx - 34, sy - 50, 68, 78, 10,
                   S(rgba(255, 154, 90, .14f)));

            fill(ell(sx, sy - 1, 30, 5.5f, 24),
                 S(hex(0xe9e6df)));

            if (!taken)
                snDrawAt(k, sx, sy - 2, SN_SC_CASE);

            string nm = SN_NAME[k];
            float tww =
                tw(GLUT_BITMAP_TIMES_ROMAN_10, nm) + 10.f;

            rr(sx - tww / 2, sy + 10, tww, 14, 3,
               S((snHas(k) || fl)
                 ? hex(0xff9a5a)
                 : hex(0xf2f3f5)));

            text(nm, sx, sy + 21,
                 GLUT_BITMAP_TIMES_ROMAN_10,
                 hex(0x14161a));
        }
    }

    // Glass cover
    fill(rrect(IL, 200, IW, 266, 3),
         S(rgba(190, 225, 240, .07f)));

    fill(clipAxis(
        Poly{ {700, 200}, {730, 200},
              {690, 466}, {660, 466} },
        0, IL, true
    ), S(rgba(255, 255, 255, .09f)));

    fill(clipAxis(
        Poly{ {760, 200}, {772, 200},
              {732, 466}, {720, 466} },
        0, IL, true
    ), S(rgba(255, 255, 255, .07f)));

    line(L + W / 2, 200, L + W / 2, 466,
         1.5f, rgba(255, 255, 255, .22f));

    rr(L + W / 2 - 8, 300, 4, 40, 2, S(hex(0xc9ced6)));
    rr(L + W / 2 + 4, 300, 4, 40, 2, S(hex(0xc9ced6)));

    stroke(rrect(IL, 200, IW, 266, 3),
           4, hex(0x2b2f38), true);

    // Plate and multiple snacks
    snPlate();

    for (int i = 0; i < (int)snOn.size(); i++) {
        float sx = SN_PX + (i - 1) * 38;
        float sy = SN_PY - 2;

        // Draw selected snack
        snDrawAt(snOn[i], sx, sy, .58f);

        // Cross button position
        float cx = sx + 18;
        float crossY = sy - 43;

        bool hoverCross =
            (MX >= cx - 9 && MX <= cx + 9 &&
             hy >= crossY - 9 && hy <= crossY + 9);

        // Show cross only on hover
        if (hoverCross) {
            circle(cx, crossY, 8, hex(0xe53935));

            line(cx - 3, crossY - 3,
                 cx + 3, crossY + 3,
                 2, hex(0xffffff));

            line(cx + 3, crossY - 3,
                 cx - 3, crossY + 3,
                 2, hex(0xffffff));
        }
    }

    // Removed snack flies back to the case
    if (snOut) {
        float g = ease(min(
            1.f, (float)snOutT / SN_OUT_FRAMES
        ));

        float x, y;
        snFlight(snOut, 1.f - g, x, y);

        snDrawAt(
            snOut, x, y,
            lerpf(SN_SC_PLATE, SN_SC_CASE, g)
        );
    }
}

// Standalone GLUT callbacks
static void display() {
    glClearColor(0.10f, 0.11f, 0.13f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glPushMatrix(); glTranslatef(0, (float)CY, 0);
    snackBar();
    glPopMatrix();
    glutSwapBuffers();
}
static void reshape(int w, int h) {
    if (w != WIN_W || h != WIN_H) { glutReshapeWindow(WIN_W, WIN_H); return; }
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrtho(0, WIN_W, WIN_H, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
}
static void tick(int) { snackUpdate(); glutPostRedisplay(); glutTimerFunc(16, tick, 0); }
static void motion(int x, int y) { MX = x; MY = y; glutPostRedisplay(); }
static void mouse(int button, int state, int x, int y) {
    MX = x; MY = y;
    if (button == GLUT_LEFT_BUTTON && state == GLUT_DOWN) snackMouse(x, y);
    glutPostRedisplay();
}
static void keyboard(unsigned char k, int, int) {
    if (k == 27) exit(0);
    if (k == 'r' || k == 'R') {
        snOn.clear(); snT = 0; snOut = 0; snOutT = 0;
        snFlashK = 0; snFlashT = 0; snMsg = "Tap snacks to add";
        glutPostRedisplay();
    }
}
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_MULTISAMPLE);
    glutInitWindowSize(WIN_W, WIN_H);
    glutCreateWindow("Snack Bar");
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_MULTISAMPLE);
    glutDisplayFunc(display); glutReshapeFunc(reshape);
    glutMouseFunc(mouse); glutKeyboardFunc(keyboard);
    glutPassiveMotionFunc(motion); glutMotionFunc(motion);
    glutTimerFunc(16, tick, 0);
    glutMainLoop();
    return 0;
}
