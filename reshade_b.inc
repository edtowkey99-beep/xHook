// reshade_b.inc - bahagi 2 (menu UI at touch). Huwag i-compile mag-isa.

// one function used both for drawing (test=false) and for hit testing (test=true)
struct UI {
    std::vector<float> *v = nullptr;
    bool test = false;
    float tx = 0, ty = 0;
    int hit = 0;
    float W = 0, H = 0, sc = 3;

    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
              const float *c) {
        float d[6][8] = {
            {x0,y0,u0,v0,c[0],c[1],c[2],c[3]}, {x1,y0,u1,v0,c[0],c[1],c[2],c[3]},
            {x0,y1,u0,v1,c[0],c[1],c[2],c[3]}, {x1,y0,u1,v0,c[0],c[1],c[2],c[3]},
            {x1,y1,u1,v1,c[0],c[1],c[2],c[3]}, {x0,y1,u0,v1,c[0],c[1],c[2],c[3]}};
        for (int i = 0; i < 6; i++) for (int j = 0; j < 8; j++) v->push_back(d[i][j]);
    }
    void rect(float x, float y, float w, float h, const float *c) {
        if (test) return;
        float u = 4.0f / ATLAS_W;
        quad(x, y, x + w, y + h, u, 0.5f, u, 0.5f, c);
    }
    float textW(const char *s, float scale) { return (float)strlen(s) * 6 * scale; }
    void text(const char *s, float x, float y, float scale, const float *c) {
        if (test) return;
        for (; *s; s++) {
            char ch = *s;
            if (ch >= 'a' && ch <= 'z') ch -= 32;
            const char *p = ch ? strchr(CH, ch) : nullptr;
            if (p && ch) {
                int cell = (int)(p - CH) + 1;
                quad(x, y, x + 6 * scale, y + 8 * scale,
                     (cell * 8) / (float)ATLAS_W, 0.f, (cell * 8 + 6) / (float)ATLAS_W, 1.f, c);
            }
            x += 6 * scale;
        }
    }
    void zone(int id, float x, float y, float w, float h) {
        if (test && tx >= x && tx <= x + w && ty >= y && ty <= y + h) hit = id;
    }
    void button(int id, float x, float y, float w, float h, const char *label, const float *bg,
                float tscale) {
        if (test) { zone(id, x, y, w, h); return; }
        static const float white[4] = {1, 1, 1, 1};
        rect(x, y, w, h, bg);
        const char *nl = strchr(label, '\n');
        if (!nl) {
            float tw = textW(label, tscale);
            text(label, x + (w - tw) / 2 + 0.5f * tscale, y + (h - 8 * tscale) / 2, tscale, white);
            return;
        }
        // dalawang linya: "Linya 1\nLinya 2"
        char l1[64];
        size_t n = (size_t)(nl - label);
        if (n >= sizeof l1) n = sizeof l1 - 1;
        memcpy(l1, label, n);
        l1[n] = 0;
        const char *l2 = nl + 1;
        float gapY = tscale * 3;
        float ty = y + (h - (8 * tscale * 2 + gapY)) / 2;
        float tw1 = textW(l1, tscale), tw2 = textW(l2, tscale);
        text(l1, x + (w - tw1) / 2 + 0.5f * tscale, ty, tscale, white);
        text(l2, x + (w - tw2) / 2 + 0.5f * tscale, ty + 8 * tscale + gapY, tscale, white);
    }
};

static const float C_PANEL[4] = {0.05f, 0.05f, 0.07f, 0.92f};
static const float C_BTN[4] = {0.22f, 0.24f, 0.30f, 1.0f};
static const float C_ON[4] = {0.10f, 0.55f, 0.28f, 1.0f};
static const float C_OFF[4] = {0.35f, 0.15f, 0.15f, 1.0f};
static const float C_ICON[4] = {0.10f, 0.10f, 0.15f, 0.75f};
static const float C_WHITE[4] = {1, 1, 1, 1};
static const float C_DIM[4] = {0.75f, 0.80f, 0.90f, 1};
static const float C_ACC[4] = {0.95f, 0.65f, 0.15f, 1};
static const float C_TRACK[4] = {0.25f, 0.27f, 0.33f, 1};
static const float C_KNOB[4] = {0.96f, 0.96f, 0.98f, 1};

static float uiScale(float H) {
    float s = floorf(H / 360.f + 0.5f);
    return s < 2 ? 2 : s;
}

struct Panel { float px, py, pw, ph, tH, bH, areaY, rh, colw; };
static Panel panelGeom(float W, float H) {
    Panel p;
    p.pw = W * 0.84f; p.ph = H * 0.94f;
    p.px = (W - p.pw) / 2; p.py = H * 0.03f;
    p.tH = H * 0.08f; p.bH = H * 0.20f;
    p.areaY = p.py + p.tH;
    p.rh = (p.ph - p.tH - p.bH) / PER_COL;
    p.colw = p.pw / 2;
    return p;
}
static void trackGeom(int i, float W, float H, float sc, float &x, float &w) {
    Panel p = panelGeom(W, H);
    int col = (i - pageFirst()) / PER_COL;
    float cx = p.px + col * p.colw, pad = p.rh * 0.11f;
    x = cx + p.colw * 0.34f;
    float right = cx + p.colw - pad * 1.5f - 5 * 6 * sc - pad * 2;
    w = right - x;
}

static void buildUI(UI &u) {
    float W = u.W, H = u.H, sc = u.sc;
    if (!g_menu) {
        if (S.icon > 0.5f) {
            float fs = sc * 0.8f, pad = sc * 3;
            bool mini = S.iconMini > 0.5f;
            float bw = mini ? sc * 6 : u.textW("BRON2K", fs) + pad * 2;
            float bh = mini ? sc * 6 : 8 * fs + pad * 2;
            if (mini) fs = sc * 0.6f;
            float ix = S.iconX * W, iy = S.iconY * H;
            u.button(1, ix, iy, bw, bh, mini ? "+" : "BRON2K", C_ICON, fs);
            if (S.fpsShow > 0.5f) {
                char fb[16];
                snprintf(fb, sizeof fb, "%d FPS", (int)g_fps);
                float fx = ix + bw + sc * 2;
                u.rect(fx, iy, u.textW(fb, fs) + pad * 2, bh, C_ICON);
                u.text(fb, fx + pad, iy + pad, fs, C_WHITE);
            }
        }
        return;
    }
    Panel p = panelGeom(W, H);
    u.rect(p.px, p.py, p.pw, p.ph, C_PANEL);
    u.text("2K27 FX MENU", p.px + p.tH * 0.3f, p.py + (p.tH - 8 * sc * 1.2f) / 2, sc * 1.2f, C_ACC);
    {
        char fb[16];
        snprintf(fb, sizeof fb, "%d FPS", (int)g_fps);
        u.text(fb, p.px + p.tH * 0.3f + u.textW("2K27 FX MENU", sc * 1.2f) + sc * 10,
               p.py + (p.tH - 8 * sc) / 2, sc, C_DIM);
    }
    u.button(4, p.px + p.pw - p.tH * 4.9f, p.py + p.tH * 0.12f, p.tH * 2.8f, p.tH * 0.76f,
             g_page ? "PAGE 2/2" : "PAGE 1/2", C_BTN, sc * 0.8f);
    u.button(2, p.px + p.pw - p.tH * 1.9f, p.py + p.tH * 0.12f, p.tH * 1.7f, p.tH * 0.76f, "CLOSE",
             C_BTN, sc * 0.8f);

    for (int j = 0; j < pageCount(); j++) {
        int i = pageFirst() + j;
        int col = j / PER_COL, row = j % PER_COL;
        float cx = p.px + col * p.colw, cy = p.areaY + row * p.rh, pad = p.rh * 0.11f;
        Item &it = ITEMS[i];
        u.text(it.name, cx + pad * 1.5f, cy + (p.rh - 8 * sc) / 2, sc, C_WHITE);
        if (it.toggle) {
            bool on = *it.p > 0.5f;
            float bw = p.rh * 1.9f, bh = p.rh * 0.78f;
            u.button(100 + i * 2, cx + p.colw - pad * 1.5f - bw, cy + (p.rh - bh) / 2, bw, bh,
                     on ? "ON" : "OFF", on ? C_ON : C_OFF, sc);
        } else {
            float tx, tw;
            trackGeom(i, W, H, sc, tx, tw);
            float fr = (*it.p - it.mn) / (it.mx - it.mn);
            if (fr < 0) fr = 0;
            if (fr > 1) fr = 1;
            float th = p.rh * 0.12f, kb = p.rh * 0.52f, my = cy + p.rh / 2;
            u.rect(tx, my - th / 2, tw, th, C_TRACK);
            u.rect(tx, my - th / 2, tw * fr, th, C_ACC);
            u.rect(tx + tw * fr - kb * 0.35f, my - kb / 2, kb * 0.7f, kb, C_KNOB);
            u.zone(400 + i, tx - kb, cy, tw + kb * 2, p.rh);
            char vb[16];
            snprintf(vb, sizeof vb, "%.2f", *it.p);
            u.text(vb, cx + p.colw - pad * 1.5f - u.textW(vb, sc), cy + (p.rh - 8 * sc) / 2, sc,
                   C_DIM);
        }
    }
    float gap = p.pw * 0.015f, bw = (p.pw - gap * 5) / 4, bh = p.bH * 0.38f;
    float y1 = p.py + p.ph - p.bH + p.bH * 0.08f, y2 = y1 + bh + p.bH * 0.08f;
    int q = (int)(S.quality + 0.5f);
    static const char *qn[3] = {"Q LOW", "Q MEDIUM", "Q HIGH"};
    for (int k = 0; k < 3; k++)
        u.button(310 + k, p.px + gap + (bw + gap) * k, y1, bw, bh, qn[k], q == k ? C_ON : C_BTN, sc);
    bool en = S.enabled > 0.5f;
    u.button(303, p.px + gap + (bw + gap) * 3, y1, bw, bh, en ? "FX ON" : "FX OFF",
             en ? C_ON : C_OFF, sc);
    u.button(304, p.px + gap + (bw + gap) * 3, y2, bw, bh, "National and local\nbroadcast", C_BTN, sc);
    static const char *pn[3] = {"Realistic and color\nOptimization", "Lightning and Color", "Next-Gen"};
    for (int k = 0; k < 3; k++)
        u.button(300 + k, p.px + gap + (bw + gap) * k, y2, bw, bh, pn[k], C_BTN, sc);
}

// ---------------------------------------------------------------- touch
typedef int32_t (*GetActFn)(const void *);
typedef float (*GetXYFn)(const void *, size_t);
typedef float (*GetAxisFn)(const void *, int32_t, size_t);
static GetActFn g_o_act = nullptr;
static GetXYFn g_o_x = nullptr, g_o_y = nullptr, g_o_rawx = nullptr, g_o_rawy = nullptr;
static GetAxisFn g_o_axis = nullptr;
static const void *volatile g_ev = nullptr;
static volatile int g_act = 0;
static volatile float g_tx[8], g_ty[8];
static volatile int g_hx = 0, g_hy = 0;
static volatile int g_cnt[6];
static volatile int g_touchCalls = 0;
static volatile float g_maxX = 0, g_maxY = 0;
static volatile double g_lastSample = 0;
static volatile int g_drag = -1, g_dragPtr = 0;
static volatile int g_iconDrag = 0, g_iconPtr = 0, g_iconMoved = 0;
static volatile float g_iconX0, g_iconY0, g_iconOffX, g_iconOffY;

// i-drag ang icon; kung halos walang galaw, tap lang = bubukas/magsasara ng menu
static void moveIcon(float x, float y) {
    if (g_w <= 0) return;
    if (!g_iconMoved) {
        if (fabsf(x - g_iconX0) + fabsf(y - g_iconY0) < 14.f) return;
        g_iconMoved = 1;
    }
    float nx = (x - g_iconOffX) / (float)g_w;
    float ny = (y - g_iconOffY) / (float)g_h;
    if (nx < 0) nx = 0;
    if (nx > 0.9f) nx = 0.9f;
    if (ny < 0) ny = 0;
    if (ny > 0.95f) ny = 0.95f;
    S.iconX = nx;
    S.iconY = ny;
}

static void endIconDrag() {
    if (!g_iconMoved) applyHit(1);
    else markDirty();
    g_iconDrag = 0;
}

static void setSliderFromX(int i, float x) {
    if (g_w <= 0 || i < 0 || i >= NITEMS) return;
    float tx, tw;
    trackGeom(i, (float)g_w, (float)g_h, uiScale((float)g_h), tx, tw);
    float f = (x - tx) / tw;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    Item &it = ITEMS[i];
    float v = it.mn + f * (it.mx - it.mn);
    v = roundf(v / it.st) * it.st;
    if (v < it.mn) v = it.mn;
    if (v > it.mx) v = it.mx;
    *it.p = v;
    markDirty();
}

static void handleDown(float x, float y, int ptr) {
    static double lastTap = 0;
    double t = nowSec();
    if (g_w <= 0) return;
    g_drag = -1;
    UI u;
    u.test = true;
    u.tx = x; u.ty = y;
    u.W = (float)g_w; u.H = (float)g_h; u.sc = uiScale(u.H);
    buildUI(u);
    if (!u.hit) return;
    if (u.hit == 1) {
        g_iconDrag = 1; g_iconPtr = ptr; g_iconMoved = 0;
        g_iconX0 = x; g_iconY0 = y;
        g_iconOffX = x - S.iconX * (float)g_w;
        g_iconOffY = y - S.iconY * (float)g_h;
        return;
    }
    if (u.hit >= 400 && u.hit < 400 + NITEMS) {
        g_drag = u.hit - 400; g_dragPtr = ptr;
        setSliderFromX(g_drag, x);
        return;
    }
    if (t - lastTap < 0.15) return;
    lastTap = t;
    applyHit(u.hit);
}

static void onCoord(const void *ev, size_t i, bool isY, float v) {
    if (i >= 8) return;
    g_touchCalls++;
    if (isY) { g_ty[i] = v; g_hy |= (1 << i); if (v > g_maxY) g_maxY = v; }
    else { g_tx[i] = v; g_hx |= (1 << i); if (v > g_maxX) g_maxX = v; }
    if (!(((g_hx & g_hy) >> i) & 1)) return;
    g_hx &= ~(1 << i);
    g_hy &= ~(1 << i);
    double t = nowSec();
    if (g_cnt[0] > 0) {
        if (ev == g_ev) {
            int a = g_act & 0xff, idx = (g_act >> 8) & 0xff;
            if ((a == 0 && i == 0) || (a == 5 && (int)i == idx)) handleDown(g_tx[i], g_ty[i], (int)i);
            else if (a == 2 && g_drag >= 0 && (int)i == g_dragPtr) setSliderFromX(g_drag, g_tx[i]);
            else if (a == 2 && g_iconDrag && (int)i == g_iconPtr) moveIcon(g_tx[i], g_ty[i]);
        }
    } else {
        if (t - g_lastSample > 0.12) handleDown(g_tx[i], g_ty[i], (int)i);
        else if (g_drag >= 0 && (int)i == g_dragPtr) setSliderFromX(g_drag, g_tx[i]);
    }
    g_lastSample = t;
}

static int32_t my_getAction(const void *ev) {
    int32_t a = g_o_act ? g_o_act(ev) : 0;
    g_cnt[0]++;
    g_ev = ev; g_act = a;
    int m = a & 0xff;
    if (m == 0 || m == 1 || m == 3) g_drag = -1;
    if (m == 6 && ((a >> 8) & 0xff) == g_dragPtr) g_drag = -1;
    if (g_iconDrag && (m == 1 || (m == 6 && ((a >> 8) & 0xff) == g_iconPtr))) endIconDrag();
    return a;
}
static float my_getX(const void *ev, size_t i) {
    float v = g_o_x ? g_o_x(ev, i) : 0;
    g_cnt[1]++;
    onCoord(ev, i, false, v);
    return v;
}
static float my_getY(const void *ev, size_t i) {
    float v = g_o_y ? g_o_y(ev, i) : 0;
    g_cnt[2]++;
    onCoord(ev, i, true, v);
    return v;
}
static float my_getRawX(const void *ev, size_t i) {
    float v = g_o_rawx ? g_o_rawx(ev, i) : 0;
    g_cnt[4]++;
    onCoord(ev, i, false, v);
    return v;
}
static float my_getRawY(const void *ev, size_t i) {
    float v = g_o_rawy ? g_o_rawy(ev, i) : 0;
    g_cnt[5]++;
    onCoord(ev, i, true, v);
    return v;
}
static float my_getAxis(const void *ev, int32_t axis, size_t i) {
    float v = g_o_axis ? g_o_axis(ev, axis, i) : 0;
    g_cnt[3]++;
    if (axis == 0) onCoord(ev, i, false, v);
    else if (axis == 1) onCoord(ev, i, true, v);
    return v;
}

static void *touchLogThread(void *) {
    int marks[3] = {30, 90, 180};
    int last = 0;
    for (int k = 0; k < 3; k++) {
        sleep(marks[k] - last);
        last = marks[k];
        LOGI("touch cnt: act=%d x=%d y=%d axis=%d rawx=%d rawy=%d maxTouch=%.0fx%.0f",
             g_cnt[0], g_cnt[1], g_cnt[2], g_cnt[3], g_cnt[4], g_cnt[5], g_maxX, g_maxY);
    }
    return nullptr;
}

__attribute__((constructor)) static void touchInit() {
    xhook_register(".*\\.so$", "AMotionEvent_getAxisValue", (void *)my_getAxis, (void **)&g_o_axis);
    xhook_register(".*\\.so$", "AMotionEvent_getRawX", (void *)my_getRawX, (void **)&g_o_rawx);
    xhook_register(".*\\.so$", "AMotionEvent_getRawY", (void *)my_getRawY, (void **)&g_o_rawy);
    pthread_t t;
    pthread_create(&t, nullptr, touchLogThread, nullptr);
    pthread_detach(t);
}

#include "reshade_c.inc"
