// =====================================================================
//  PAYMENT CHECKOUT - STANDALONE (compiles and runs by itself)
//  Cash / Card / bKash / Nagad checkout in OpenGL (fixed-function) + GLUT/FreeGLUT
//
//  Demo: add items (Latte / Croissant / Cookie), press "Pay", choose a method.
//  Keys: P = pay, D = dark/light theme, ESC = close checkout / quit
//  Code::Blocks linker order: freeglut  opengl32  glu32      (enable -std=c++11)
//  To use inside a bigger program: keep the "payment checkout" section and
//  replace the demo cart with your own order (see openPay()).
// =====================================================================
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
static const int WIN_W = 900, WIN_H = 840, CY = 112;   // canvas = 900x600: coffee machine on the left, snack case on the right

// ============================================================ basic types
struct P { float x, y; };
typedef vector<P> Poly;
struct C { float r, g, b, a; };
struct Stop { float t; C c; };
typedef vector<Stop> SS;

static float gA = 1.0f;   // "globalAlpha"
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


// ============================================================ small UI helpers used by the checkout
struct Btn { float x, y, w, h; };
static void* FT = GLUT_BITMAP_HELVETICA_12;
static bool darkTheme = true;
static int MX = -100, MY = -100;                 // mouse position for hover effects
static bool hit(const Btn& b, int mx, int my) { return mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h; }

struct Theme { C bg, fg, btn, chip, acc; };
static Theme theme() {
    if (darkTheme) return { hex(0x0f1115), hex(0xf2f3f5), hex(0xff6b35), hex(0x1b1f26), hex(0xff9a5a) };
    return { hex(0xf2f3f6), hex(0x14161a), hex(0xe8531f), hex(0xe2e5ea), hex(0xe8531f) };
}

// pill-shaped button with soft shadow, gloss and hover lightening
static void pill(const Btn& b, C fillc, const string& label, void* font, C txt, float alpha = 1.f, bool allowHover = true) {
    bool h = allowHover && alpha > .9f && hit(b, MX, MY);
    float r = b.h / 2;
    float saved = gA; gA = alpha;
    rr(b.x, b.y + 3, b.w, b.h, r, S(rgba(0, 0, 0, darkTheme ? .45f : .18f)));
    C f = h ? lerpC(fillc, C{ 1, 1, 1, fillc.a }, .14f) : fillc;
    rr(b.x, b.y, b.w, b.h, r, S(f));
    rr(b.x + 3, b.y + 2, b.w - 6, b.h / 2 - 2, r, S(rgba(255, 255, 255, .10f)));
    text(label, b.x + b.w / 2, b.y + b.h / 2 + (font == GLUT_BITMAP_HELVETICA_18 ? 6.f : 4.f), font, txt);
    gA = saved;
}


// ============================================================ order + payment state
struct Item { string name; int price; };
static vector<Item> cart;                        // <- replace with your real order
static int payState = 0;                         // 0 closed, 1 choose method, 2 processing, 3 receipt
static int payMethod = 0;                        // 1 cash, 2 card, 3 bKash, 4 Nagad
static int payT = 0, payOpenT = 0, payOrder = 1001, payTotal = 0, payTender = 0;
static vector<pair<string, int> > payLines;      // snapshot of the order shown on the bill
static string itos(int v) { char b[24]; snprintf(b, sizeof b, "%d", v); return b; }
static int cartTotal() { int t = 0; for (size_t i = 0; i < cart.size(); i++) t += cart[i].price; return t; }
static void openPay() {                          // open the checkout window for the current order
    if (payState || cart.empty()) return;
    payLines.clear();
    for (size_t i = 0; i < cart.size(); i++) payLines.push_back({ cart[i].name, cart[i].price });
    payTotal = cartTotal(); payState = 1; payMethod = 0; payT = 0; payOpenT = 0;
}
static void clearPlate() { cart.clear(); }       // called by "New order"
static void reset() {}                           // called by "New order" (put your own reset here)

// ============================================================ payment checkout (modal: Cash / Card / bKash / Nagad)
static const char* PAY_NAME[4] = { "Cash", "Card", "bKash", "Nagad" };
static const char* PAY_SUB[4] = { "Pay at the counter", "Debit / credit card", "Mobile wallet", "Mobile wallet" };
static const unsigned PAY_COL[4] = { 0x2e9e5b, 0x3b6fe0, 0xe2136e, 0xf26a21 };
static const float PMX = 230, PMY = 96, PMW = 440, PMH = 540;                  // modal card
static Btn payMethodBtn(int i) { return { 250.f + (i % 2) * 210.f, 356.f + (i / 2) * 88.f, 190.f, 74.f }; }
static Btn payCancelBtn = { 350, 560, 200, 40 }, payNewBtn = { 250, 570, 190, 42 }, payCloseBtn = { 460, 570, 190, 42 };
static string tk(int v) { return "Tk " + itos(v); }
static C grayTxt() { return rgba(150, 156, 168); }
static void rtext(const string& s, float rx, float y, void* f, C c) { text(s, rx - tw(f, s), y, f, c, false); }
static void closePay() { payState = 0; }

static void payIcon(int i, float cx, float cy) {
    if (i == 0) {                                   // two banknotes
        rr(cx - 22, cy - 10, 44, 26, 4, S(hex(0x1f7a45)));
        rr(cx - 25, cy - 16, 44, 26, 4, S(hex(0x34c77b)));
        circle(cx - 3, cy - 3, 7, hex(0x1f7a45)); circle(cx - 3, cy - 3, 3, hex(0x34c77b));
    } else if (i == 1) {                            // bank card with magnetic stripe + chip
        rr(cx - 24, cy - 16, 48, 32, 5, GX(cx - 24, cx + 24, SS{ {0, hex(0x2c4fb8)}, {1, hex(0x5b8cff)} }));
        rect(cx - 24, cy - 8, 48, 7, S(hex(0x16224a)));
        rr(cx - 18, cy + 3, 13, 9, 2, S(hex(0xf2c94c)));
    } else {                                        // mobile wallet badge
        circle(cx, cy, 24, hex(PAY_COL[i]));
        text(i == 2 ? "b" : "N", cx, cy + 8, GLUT_BITMAP_TIMES_ROMAN_24, hex(0xffffff));
    }
}

// animation shown while the payment is processing (m: 0 cash, 1 card, 2 bKash, 3 Nagad), t = frames
static void payScene(int m, int t) {
    const float cx = 450;
    if (m == 0) {                                   // banknotes drop on a wooden tray, then the change appears
        rr(cx - 130, 404, 260, 52, 14, GY(404, 456, SS{ {0, hex(0x6b4a2b)}, {1, hex(0x3a2614)} }));
        rect(cx - 126, 404, 252, 3, S(rgba(255, 255, 255, .25f)));
        int notes = max(1, min(3, payTender / 500));
        for (int i = 0; i < notes; i++) {
            float f = ease((t - i * 22) / 40.f);
            glPushMatrix(); glTranslatef(cx - 50 + i * 50, lerpf(170, 376 - i * 6, f), 0); glRotatef(-8.f + i * 8.f, 0, 0, 1);
            rr(-55, -26, 110, 52, 5, GX(-55, 55, SS{ {0, hex(0x2e9e5b)}, {.5f, hex(0x5fcf8b)}, {1, hex(0x2e9e5b)} }));
            stroke(rrect(-50, -21, 100, 42, 3), 1.5f, rgba(255, 255, 255, .55f), true);
            circle(0, 0, 15, rgba(255, 255, 255, .35f)); text("500", 0, 6, GLUT_BITMAP_HELVETICA_18, hex(0x14502e));
            glPopMatrix();
        }
        float e1 = ease((t - 60) / 20.f), e2 = ease((t - 100) / 20.f), sv = gA;
        gA = sv * e1; text("Cash received   " + tk(payTender), cx, 270, GLUT_BITMAP_HELVETICA_18, theme().fg);
        gA = sv * e2; text("Change due   " + tk(payTender - payTotal), cx, 300, GLUT_BITMAP_HELVETICA_18, theme().acc);
        for (int i = 0; i < 3; i++) { circle(cx + 70 + i * 22, 392, 9, hex(0xf2c94c)); ring(cx + 70 + i * 22, 392, 9, 1.5f, hex(0xb8902a)); }
        gA = sv;
    } else if (m == 1) {                            // card slides into a POS terminal
        float cardX = lerpf(590, cx, ease(t / 40.f)), top = lerpf(170, 222, ease((t - 40) / 40.f));
        rr(cardX - 44, top, 88, 56, 8, GX(cardX - 44, cardX + 44, SS{ {0, hex(0x2c4fb8)}, {1, hex(0x5b8cff)} }));
        rect(cardX - 44, top + 12, 88, 10, S(hex(0x16224a)));
        rr(cardX - 34, top + 30, 16, 12, 3, S(hex(0xf2c94c)));
        rr(cx - 62, 262, 124, 190, 16, GY(262, 452, SS{ {0, hex(0x3a3f4a)}, {1, hex(0x1c1f26)} }));
        rect(cx - 48, 262, 96, 4, S(hex(0x0a0c10)));
        rr(cx - 52, 278, 104, 54, 6, S(hex(0x0c2a1c)));
        text(tk(payTotal), cx, 302, GLUT_BITMAP_HELVETICA_18, hex(0x7CFF9B));
        string st = t < 40 ? "Insert card" : t < 80 ? "Inserting..." : t < 140 ? string("Authorising") + string((t / 12) % 4, '.') : "APPROVED";
        text(st, cx, 322, GLUT_BITMAP_HELVETICA_10, hex(0x7CFF9B));
        for (int r = 0; r < 4; r++) for (int c = 0; c < 3; c++) circle(cx - 30 + c * 30, 352 + r * 25, 6, hex(0x555b68));
    } else {                                        // phone: enter the PIN (bKash pink / Nagad orange)
        unsigned c1 = PAY_COL[m], c2 = m == 2 ? 0x9c0d4e : 0xb94a10; C wh = hex(0xffffff);
        rr(cx - 68, 190, 136, 262, 24, S(hex(0x0a0b0e)));
        rr(cx - 61, 204, 122, 234, 16, GY(204, 438, SS{ {0, hex(c1)}, {1, hex(c2)} }));
        circle(cx, 240, 18, wh); text(m == 2 ? "b" : "N", cx, 249, GLUT_BITMAP_TIMES_ROMAN_24, hex(c1));
        text(PAY_NAME[m], cx, 282, GLUT_BITMAP_HELVETICA_18, wh);
        text(tk(payTotal), cx, 312, GLUT_BITMAP_HELVETICA_18, wh);
        text("Enter PIN", cx, 346, FT, rgba(255, 255, 255, .85f));
        int dots = min(5, t / 18);
        for (int i = 0; i < 5; i++) circle(cx - 40 + i * 20, 370, 6, i < dots ? wh : rgba(255, 255, 255, .3f));
        if (dots < 5) { float ph = fmodf((float)t, 18.f) / 18, sv = gA; gA = sv * (1 - ph); ring(cx - 40 + dots * 20, 370, 6 + ph * 14, 2, wh); gA = sv; }
        else text(t < 140 ? "Confirming..." : "Sent!", cx, 410, FT, wh);
    }
}

static void drawPay() {
    if (!payState) return;
    Theme th = theme();
    float ap = ease(min(1.f, payOpenT / 12.f));
    gA = ap; rect(0, 0, WIN_W, WIN_H, S(rgba(0, 0, 0, .62f)));
    glPushMatrix();
    float sc = .92f + .08f * ap; glTranslatef(450, PMY + PMH / 2, 0); glScalef(sc, sc, 1); glTranslatef(-450, -(PMY + PMH / 2), 0);
    rr(PMX, PMY + 8, PMW, PMH, 24, S(rgba(0, 0, 0, .5f)));
    rr(PMX, PMY, PMW, PMH, 24, S(darkTheme ? hex(0x171a20) : hex(0xffffff)));
    rr(PMX + 20, PMY, PMW - 40, 4, 2, S(th.acc));

    if (payState == 1) {                            // ---- bill + choose a payment method
        text("CHECKOUT", 450, 138, GLUT_BITMAP_TIMES_ROMAN_24, th.acc);
        { char b[32]; snprintf(b, sizeof b, "Order #%d", payOrder); text(b, 450, 156, GLUT_BITMAP_HELVETICA_10, grayTxt()); }
        float y = 190;
        for (auto& l : payLines) { text(l.first, 262, y, FT, th.fg, false); rtext(tk(l.second), 638, y, FT, th.fg); y += 22; }
        line(262, 272, 638, 272, 1, rgba(150, 156, 168, .5f));
        text("Total", 262, 302, GLUT_BITMAP_HELVETICA_18, th.fg, false);
        rtext(tk(payTotal), 638, 302, GLUT_BITMAP_HELVETICA_18, th.acc);
        text("Pay with", 262, 342, FT, grayTxt(), false);
        for (int i = 0; i < 4; i++) {
            Btn b = payMethodBtn(i); bool h = hit(b, MX, MY);
            rr(b.x, b.y + 3, b.w, b.h, 16, S(rgba(0, 0, 0, .25f)));
            rr(b.x, b.y, b.w, b.h, 16, S(h ? lerpC(th.chip, hex(PAY_COL[i]), .25f) : th.chip));
            if (h) stroke(rrect(b.x, b.y, b.w, b.h, 16), 2, hex(PAY_COL[i]), true);
            payIcon(i, b.x + 38, b.y + b.h / 2);
            text(PAY_NAME[i], b.x + 74, b.y + 32, GLUT_BITMAP_HELVETICA_18, th.fg, false);
            text(PAY_SUB[i], b.x + 74, b.y + 52, GLUT_BITMAP_HELVETICA_10, grayTxt(), false);
        }
        pill(payCancelBtn, th.chip, "Cancel", GLUT_BITMAP_HELVETICA_18, th.fg);
    } else if (payState == 2) {                     // ---- processing animation
        int m = payMethod - 1;
        text("PROCESSING", 450, 138, GLUT_BITMAP_TIMES_ROMAN_24, th.acc);
        text(string("Paying with ") + PAY_NAME[m], 450, 160, FT, grayTxt());
        payScene(m, payT);
        float p = min(1.f, payT / 170.f);
        rr(270, 548, 360, 6, 3, S(rgba(128, 128, 128, .25f))); rr(270, 548, max(6.f, 360 * p), 6, 3, S(th.acc));
        text("Total  " + tk(payTotal), 450, 586, FT, th.fg);
    } else {                                        // ---- success + receipt
        int m = payMethod - 1;
        float s = ease(payT / 20.f), ph = min(1.f, payT / 40.f), sv = gA;
        gA = sv * (1 - ph); ring(450, 186, 34 + 28 * ph, 3, hex(0x2ecc71)); gA = sv;
        circle(450, 186, 34 * s, hex(0x2ecc71));
        float k = ease((payT - 8) / 14.f);
        if (k > 0) {                                // check mark drawn progressively
            P a{ 436, 187 }, b{ 446, 198 }, c{ 466, 174 }; vector<P> pts;
            if (k < .5f) { float u = k * 2; pts = { a, { a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u } }; }
            else { float u = (k - .5f) * 2; pts = { a, b, { b.x + (c.x - b.x) * u, b.y + (c.y - b.y) * u } }; }
            stroke(pts, 6, hex(0xffffff));
        }
        text("Payment successful", 450, 258, GLUT_BITMAP_TIMES_ROMAN_24, th.fg);
        float re = ease((payT - 18) / 20.f); gA = sv * re;
        int rows = (int)payLines.size(), extra = m == 0 ? 2 : 1;
        float ry = 276, rh = 56 + rows * 18 + 14 + 26 + extra * 18 + 12;
        rr(290, ry, 320, rh, 6, S(hex(0xfaf7f0)));
        C ink = hex(0x2b2b2b), gry = rgba(110, 110, 110);
        text("ESPRESSO BAR", 450, ry + 22, GLUT_BITMAP_HELVETICA_12, ink);
        { char ob[32]; snprintf(ob, sizeof ob, "Order #%d", payOrder - 1); text(ob, 450, ry + 38, GLUT_BITMAP_HELVETICA_10, gry); }
        float y = ry + 62;
        for (auto& l : payLines) { text(l.first, 306, y, FT, ink, false); rtext(tk(l.second), 594, y, FT, ink); y += 18; }
        for (float x = 306; x < 594; x += 8) line(x, y - 6, x + 4, y - 6, 1, gry);
        y += 12;
        text("TOTAL", 306, y, FT, ink, false); rtext(tk(payTotal), 594, y, GLUT_BITMAP_HELVETICA_18, ink);
        y += 22;
        text(string("Paid via ") + PAY_NAME[m], 306, y, GLUT_BITMAP_HELVETICA_10, gry, false);
        if (m == 0) { y += 18; text("Cash " + tk(payTender) + "   Change " + tk(payTender - payTotal), 306, y, GLUT_BITMAP_HELVETICA_10, gry, false); }
        gA = sv;
        pill(payNewBtn, th.btn, "New order", GLUT_BITMAP_HELVETICA_18, hex(0xffffff));
        pill(payCloseBtn, th.chip, "Close", GLUT_BITMAP_HELVETICA_18, th.fg);
    }
    glPopMatrix(); gA = 1;
}

static void payClick(int x, int y) {
    if (payState == 1) {
        for (int i = 0; i < 4; i++) if (hit(payMethodBtn(i), x, y)) {
            payMethod = i + 1; payTender = (payTotal / 500 + 1) * 500;     // cash: next 500 Tk note(s)
            payState = 2; payT = 0; return;
        }
        if (hit(payCancelBtn, x, y)) closePay();
    } else if (payState == 3) {
        if (hit(payNewBtn, x, y)) { closePay(); clearPlate(); reset(); }   // start a fresh order
        else if (hit(payCloseBtn, x, y)) closePay();
    }
}


// ============================================================ demo page
static const char* MENU_NAME[3] = { "Latte", "Croissant", "Cookie" };
static const int MENU_PRICE[3] = { 180, 120, 60 };
static Btn addBtn[3] = { { 110, 130, 200, 44 }, { 350, 130, 200, 44 }, { 590, 130, 200, 44 } };
static Btn demoPay = { 350, 640, 200, 48 };

static void display() {
    Theme th = theme();
    glClearColor(th.bg.r, th.bg.g, th.bg.b, 1); glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    text("PAYMENT CHECKOUT DEMO", 450, 60, GLUT_BITMAP_TIMES_ROMAN_24, th.acc);
    text("Add items, then press Pay (max 4 items)", 450, 90, FT, th.fg);
    for (int i = 0; i < 3; i++) pill(addBtn[i], th.chip, string("+ ") + MENU_NAME[i] + "  " + itos(MENU_PRICE[i]) + " Tk", FT, th.fg);
    rr(250, 220, 400, 340, 20, S(th.chip));
    rr(250, 220, 400, 3, 2, S(rgba(255, 154, 90, .55f)));
    text("YOUR ORDER", 450, 252, GLUT_BITMAP_HELVETICA_18, th.fg);
    float y = 290;
    for (size_t i = 0; i < cart.size(); i++) { text(cart[i].name, 280, y, FT, th.fg, false); rtext(tk(cart[i].price), 620, y, FT, th.fg); y += 28; }
    if (cart.empty()) text("(empty)", 450, 300, FT, grayTxt());
    line(280, 430, 620, 430, 1, rgba(150, 156, 168, .5f));
    text("Total", 280, 470, GLUT_BITMAP_HELVETICA_18, th.fg, false);
    rtext(tk(cartTotal()), 620, 470, GLUT_BITMAP_HELVETICA_18, th.acc);
    pill(demoPay, th.btn, cart.empty() ? "Pay now" : "Pay  " + tk(cartTotal()), GLUT_BITMAP_HELVETICA_18, hex(0xffffff), cart.empty() ? .45f : 1.f);
    drawPay();                                   // checkout window on top
    glutSwapBuffers();
}
static void reshape(int w, int h) {
    if (w != WIN_W || h != WIN_H) { glutReshapeWindow(WIN_W, WIN_H); return; }
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, WIN_W, WIN_H, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
}
static void tick(int) {
    if (payState) {                              // checkout timers
        payOpenT++; payT++;
        if (payState == 2 && payT >= 170) { payState = 3; payT = 0; payOrder++; }   // payment finished -> receipt
    }
    glutPostRedisplay(); glutTimerFunc(16, tick, 0);
}
static void motion(int x, int y) { MX = x; MY = y; }
static void mouse(int button, int state, int x, int y) {
    MX = x; MY = y;
    if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN) return;
    if (payState) { payClick(x, y); return; }
    for (int i = 0; i < 3; i++) if (hit(addBtn[i], x, y) && cart.size() < 4) cart.push_back({ MENU_NAME[i], MENU_PRICE[i] });
    if (hit(demoPay, x, y)) openPay();
}
static void keyboard(unsigned char k, int, int) {
    if (payState) { if (k == 27 && payState != 2) closePay(); return; }
    if (k == 27) exit(0);
    if (k == 'p' || k == 'P') openPay();
    else if (k == 'd' || k == 'D') darkTheme = !darkTheme;
}
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(WIN_W, WIN_H);
    glutCreateWindow("Payment Checkout - Standalone");
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glutDisplayFunc(display); glutReshapeFunc(reshape); glutMouseFunc(mouse); glutKeyboardFunc(keyboard);
    glutPassiveMotionFunc(motion); glutMotionFunc(motion);
    glutTimerFunc(16, tick, 0);
    glutMainLoop();
    return 0;
}
