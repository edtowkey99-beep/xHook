// reshadenba v2 - post-process + in-game menu for NBA2K (GLES3, arm64)
// Config: /sdcard/reshade.cfg   Log: /sdcard/reshade_log.txt
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <vector>
#include "xhook.h"

#define CFG_PATH "/sdcard/reshade.cfg"
#define LOG_PATH1 "/sdcard/reshade_log.txt"
#define LOG_PATH2 "/sdcard/Android/data/com.t2ksports.nba2k20and/files/reshade_log.txt"

static void rs_log(int prio, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    __android_log_print(prio, "reshade", "%s", buf);
    const char *paths[2] = {LOG_PATH1, LOG_PATH2};
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(paths[i], "a");
        if (f) { fprintf(f, "%s\n", buf); fclose(f); }
    }
}
#define LOGI(...) rs_log(ANDROID_LOG_INFO, __VA_ARGS__)
#define LOGE(...) rs_log(ANDROID_LOG_ERROR, __VA_ARGS__)

static double nowSec() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// ---------------------------------------------------------------- settings
struct Settings {
    float enabled = 1, icon = 1;
    float sharpen = 0.30f, contrast = 1.05f, saturation = 1.08f, vibrance = 0.15f;
    float brightness = 0, vignette = 0.10f, warm = 0;
    float realistic = 0, realStr = 1.0f, dlss5 = 0, aa = 0.7f;
};
static Settings S;

struct Key { const char *k; float *p; };
static Key KEYS[] = {
    {"enabled", &S.enabled}, {"icon", &S.icon}, {"sharpen", &S.sharpen},
    {"contrast", &S.contrast}, {"saturation", &S.saturation}, {"vibrance", &S.vibrance},
    {"brightness", &S.brightness}, {"vignette", &S.vignette}, {"warm", &S.warm},
    {"realistic", &S.realistic}, {"realistic_strength", &S.realStr},
    {"dlss5", &S.dlss5}, {"dlss5_aa", &S.aa},
};
static const int NKEYS = sizeof(KEYS) / sizeof(KEYS[0]);

static volatile int g_dirty = 0;
static volatile double g_dirtyT = 0;
static long long g_cfgMtime = 0;

static long long cfgMtime() {
    struct stat st;
    if (stat(CFG_PATH, &st) != 0) return 0;
    return (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
}

static void loadConfig() {
    g_cfgMtime = cfgMtime();
    FILE *f = fopen(CFG_PATH, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = line;
        while (*key == ' ' || *key == '\t') key++;
        char *ke = key + strlen(key);
        while (ke > key && (ke[-1] == ' ' || ke[-1] == '\t')) *--ke = 0;
        float v = (float)atof(eq + 1);
        for (int i = 0; i < NKEYS; i++)
            if (!strcmp(key, KEYS[i].k)) { *KEYS[i].p = v; break; }
    }
    fclose(f);
}

static void saveConfig() {
    FILE *f = fopen(CFG_PATH, "w");
    if (!f) { LOGE("cannot write %s", CFG_PATH); return; }
    for (int i = 0; i < NKEYS; i++) fprintf(f, "%s=%.2f\n", KEYS[i].k, *KEYS[i].p);
    fclose(f);
    g_cfgMtime = cfgMtime();
}

static void pollConfig() {
    static double last = 0;
    double t = nowSec();
    if (t - last < 1.0) return;
    last = t;
    if (g_dirty) {
        if (t - g_dirtyT > 0.8) { g_dirty = 0; saveConfig(); }
        return;
    }
    long long m = cfgMtime();
    if (m != 0 && m != g_cfgMtime) { loadConfig(); LOGI("cfg reloaded"); }
}

// ---------------------------------------------------------------- menu model
struct Item { const char *name; float *p; float mn, mx, st; int toggle; };
static Item ITEMS[] = {
    {"REALISTIC", &S.realistic, 0, 1, 1, 1},
    {"DLSS5", &S.dlss5, 0, 1, 1, 1},
    {"WARM", &S.warm, -1, 1, 0.1f, 0},
    {"GLOW", &S.realStr, 0, 2, 0.1f, 0},
    {"SHARPEN", &S.sharpen, 0, 1.5f, 0.05f, 0},
    {"DLSS AA", &S.aa, 0, 1, 0.1f, 0},
    {"CONTRAST", &S.contrast, 0.8f, 1.5f, 0.02f, 0},
    {"SATURATION", &S.saturation, 0, 2, 0.05f, 0},
    {"VIBRANCE", &S.vibrance, 0, 1, 0.05f, 0},
    {"BRIGHTNESS", &S.brightness, -0.2f, 0.2f, 0.01f, 0},
    {"VIGNETTE", &S.vignette, 0, 1, 0.05f, 0},
};
static const int NITEMS = sizeof(ITEMS) / sizeof(ITEMS[0]);

static volatile int g_menu = 0;
static volatile int g_w = 0, g_h = 0;

static void markDirty() { g_dirty = 1; g_dirtyT = nowSec(); }

static void applyPreset(int n) {
    if (n == 0) { // natural
        S.sharpen = .30f; S.contrast = 1.05f; S.saturation = 1.08f; S.vibrance = .15f;
        S.brightness = 0; S.vignette = .10f; S.warm = 0; S.realistic = 0; S.realStr = 1;
        S.dlss5 = 0; S.aa = .7f;
    } else if (n == 1) { // cinema
        S.sharpen = .40f; S.contrast = 1.10f; S.saturation = 1.05f; S.vibrance = .20f;
        S.brightness = 0; S.vignette = .20f; S.warm = .30f; S.realistic = 1; S.realStr = 1;
        S.dlss5 = 1; S.aa = .7f;
    } else { // vivid
        S.sharpen = .50f; S.contrast = 1.15f; S.saturation = 1.35f; S.vibrance = .40f;
        S.brightness = .02f; S.vignette = .10f; S.warm = .10f; S.realistic = 0; S.realStr = 1;
        S.dlss5 = 1; S.aa = .7f;
    }
}

static void applyHit(int id) {
    if (id == 1) { g_menu = !g_menu; return; }
    if (id == 2) { g_menu = 0; return; }
    if (id >= 100 && id < 100 + NITEMS * 2) {
        int i = (id - 100) / 2, plus = (id - 100) & 1;
        Item &it = ITEMS[i];
        if (it.toggle) {
            *it.p = *it.p > 0.5f ? 0.f : 1.f;
        } else {
            float v = *it.p + (plus ? it.st : -it.st);
            v = roundf(v / it.st) * it.st;
            if (v < it.mn) v = it.mn;
            if (v > it.mx) v = it.mx;
            *it.p = v;
        }
        markDirty();
        return;
    }
    if (id >= 300 && id <= 302) { applyPreset(id - 300); markDirty(); return; }
    if (id == 303) { S.enabled = S.enabled > 0.5f ? 0.f : 1.f; markDirty(); return; }
}

// ---------------------------------------------------------------- tiny font
static const char CH[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-+:%/<>";
static const unsigned char GL5[][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x01,0x01,0x01,0x01,0x11,0x11,0x0E},
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00},
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, {0x00,0x01,0x02,0x04,0x08,0x10,0x00},
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, {0x08,0x04,0x02,0x01,0x02,0x04,0x08},
};
static const int NGLYPH = sizeof(CH) - 1;      // 44
static const int NCELL = NGLYPH + 1;           // cell 0 = solid
static const int ATLAS_W = 8 * NCELL;
static const int ATLAS_H = 8;

// ---------------------------------------------------------------- UI builder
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
    void button(int id, float x, float y, float w, float h, const char *label, const float *bg,
                float tscale) {
        if (test) {
            if (tx >= x && tx <= x + w && ty >= y && ty <= y + h) hit = id;
            return;
        }
        static const float white[4] = {1, 1, 1, 1};
        rect(x, y, w, h, bg);
        float tw = textW(label, tscale);
        text(label, x + (w - tw) / 2 + 0.5f * tscale, y + (h - 8 * tscale) / 2, tscale, white);
    }
};

static const float C_PANEL[4] = {0.05f, 0.05f, 0.07f, 0.90f};
static const float C_BTN[4] = {0.22f, 0.24f, 0.30f, 1.0f};
static const float C_ON[4] = {0.10f, 0.55f, 0.28f, 1.0f};
static const float C_OFF[4] = {0.35f, 0.15f, 0.15f, 1.0f};
static const float C_ICON[4] = {0.0f, 0.0f, 0.0f, 0.55f};
static const float C_WHITE[4] = {1, 1, 1, 1};
static const float C_DIM[4] = {0.75f, 0.80f, 0.90f, 1};
static const float C_ACC[4] = {0.95f, 0.65f, 0.15f, 1};

static void buildUI(UI &u) {
    float W = u.W, H = u.H, sc = u.sc;
    if (S.icon > 0.5f || g_menu) {
        float is = H * 0.09f;
        u.button(1, W * 0.30f, H * 0.02f, is * 1.3f, is, g_menu ? "X" : "FX", C_ICON, sc);
    }
    if (!g_menu) return;

    float pw = W * 0.80f, ph = H * 0.82f, px = (W - pw) / 2, py = H * 0.12f;
    float tH = H * 0.09f, bH = H * 0.12f;
    u.rect(px, py, pw, ph, C_PANEL);
    u.text("2K27 FX MENU", px + tH * 0.3f, py + (tH - 8 * sc * 1.2f) / 2, sc * 1.2f, C_ACC);
    u.button(2, px + pw - tH * 1.6f, py + tH * 0.12f, tH * 1.45f, tH * 0.76f, "CLOSE", C_BTN,
             sc * 0.8f);

    float areaY = py + tH, areaH = ph - tH - bH, rh = areaH / 6, colw = pw / 2;
    for (int i = 0; i < NITEMS; i++) {
        int col = i < 6 ? 0 : 1, row = i < 6 ? i : i - 6;
        float cx = px + col * colw, cy = areaY + row * rh;
        float bs = rh * 0.78f, pad = rh * 0.11f;
        Item &it = ITEMS[i];
        u.text(it.name, cx + pad * 1.5f, cy + (rh - 8 * sc) / 2, sc, C_WHITE);
        float plusX = cx + colw - pad * 1.5f - bs, minusX = plusX - pad - bs;
        float by = cy + (rh - bs) / 2;
        if (it.toggle) {
            bool on = *it.p > 0.5f;
            u.button(100 + i * 2, minusX, by, bs * 2 + pad, bs, on ? "ON" : "OFF",
                     on ? C_ON : C_OFF, sc);
        } else {
            u.button(100 + i * 2, minusX, by, bs, bs, "-", C_BTN, sc * 1.3f);
            u.button(101 + i * 2, plusX, by, bs, bs, "+", C_BTN, sc * 1.3f);
            char vb[16];
            snprintf(vb, sizeof vb, "%.2f", *it.p);
            u.text(vb, minusX - pad * 1.5f - u.textW(vb, sc), cy + (rh - 8 * sc) / 2, sc, C_DIM);
        }
    }
    float gap = pw * 0.015f, bw = (pw - gap * 5) / 4, by2 = py + ph - bH + bH * 0.15f,
          bh2 = bH * 0.70f;
    u.button(300, px + gap, by2, bw, bh2, "NATURAL", C_BTN, sc);
    u.button(301, px + gap * 2 + bw, by2, bw, bh2, "CINEMA", C_BTN, sc);
    u.button(302, px + gap * 3 + bw * 2, by2, bw, bh2, "VIVID", C_BTN, sc);
    bool en = S.enabled > 0.5f;
    u.button(303, px + gap * 4 + bw * 3, by2, bw, bh2, en ? "FX ON" : "FX OFF", en ? C_ON : C_OFF,
             sc);
}

static float uiScale(float H) {
    float s = floorf(H / 360.f + 0.5f);
    return s < 2 ? 2 : s;
}

// ---------------------------------------------------------------- touch
typedef int32_t (*GetActFn)(const void *);
typedef float (*GetXYFn)(const void *, size_t);
static GetActFn g_o_act = nullptr;
static GetXYFn g_o_x = nullptr, g_o_y = nullptr;
static const void *volatile g_ev = nullptr;
static volatile int g_act = 0;
static volatile float g_px[8];
static volatile int g_touchCalls = 0;
static volatile float g_maxX = 0, g_maxY = 0;

static void handleTap(float x, float y) {
    static double lastTap = 0;
    double t = nowSec();
    if (t - lastTap < 0.15) return;
    if (g_w <= 0) return;
    UI u;
    u.test = true;
    u.tx = x; u.ty = y;
    u.W = (float)g_w; u.H = (float)g_h; u.sc = uiScale(u.H);
    buildUI(u);
    if (u.hit) { lastTap = t; applyHit(u.hit); }
}

static int32_t my_getAction(const void *ev) {
    int32_t a = g_o_act ? g_o_act(ev) : 0;
    g_ev = ev; g_act = a;
    return a;
}
static float my_getX(const void *ev, size_t i) {
    float x = g_o_x ? g_o_x(ev, i) : 0;
    if (i < 8) g_px[i] = x;
    if (x > g_maxX) g_maxX = x;
    return x;
}
static float my_getY(const void *ev, size_t i) {
    float y = g_o_y ? g_o_y(ev, i) : 0;
    g_touchCalls++;
    if (y > g_maxY) g_maxY = y;
    if (ev == g_ev && i < 8) {
        int a = g_act & 0xff, idx = (g_act >> 8) & 0xff;
        if ((a == 0 && i == 0) || (a == 5 && (int)i == idx)) handleTap(g_px[i], y);
    }
    return y;
}

// ---------------------------------------------------------------- GL resources
static const char *VS_FULL =
    "#version 300 es\n"
    "out vec2 vUV;\n"
    "void main(){ vec2 p=vec2(float((gl_VertexID<<1)&2), float(gl_VertexID&2));\n"
    " vUV=p; gl_Position=vec4(p*2.-1.,0.,1.); }\n";

static const char *FS_FX =
    "#version 300 es\n"
    "precision highp float;\n"
    "uniform sampler2D uTex; uniform vec2 uPx;\n"
    "uniform float uSharpen,uContrast,uSat,uVib,uBright,uVig,uWarm,uReal,uRealStr,uDlss,uAA;\n"
    "in vec2 vUV; out vec4 o;\n"
    "float luma(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}\n"
    "vec3 aces(vec3 x){return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.,1.);}\n"
    "void main(){\n"
    " vec3 c=texture(uTex,vUV).rgb;\n"
    " vec3 n=texture(uTex,vUV+vec2(0.,uPx.y)).rgb;\n"
    " vec3 s=texture(uTex,vUV-vec2(0.,uPx.y)).rgb;\n"
    " vec3 e=texture(uTex,vUV+vec2(uPx.x,0.)).rgb;\n"
    " vec3 w=texture(uTex,vUV-vec2(uPx.x,0.)).rgb;\n"
    " vec3 nb=(n+s+e+w)*.25;\n"
    " float edge=abs(luma(n)-luma(s))+abs(luma(e)-luma(w));\n"
    " float amt=uSharpen;\n"
    " if(uDlss>.5){\n"
    "  vec3 bl=(c*2.+n+s+e+w)/6.;\n"
    "  c=mix(c,bl,smoothstep(.08,.35,edge)*uAA*.6);\n"
    "  amt=uSharpen*1.3*(1.-smoothstep(.25,.7,edge));\n"
    " }\n"
    " c+=(c-nb)*amt;\n"
    " if(uReal>.5){\n"
    "  vec3 g=vec3(0.);\n"
    "  vec2 r=uPx*4.;\n"
    "  g+=max(texture(uTex,vUV+vec2(r.x,r.y)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV+vec2(-r.x,r.y)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV+vec2(r.x,-r.y)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV+vec2(-r.x,-r.y)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV+vec2(2.*r.x,0.)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV-vec2(2.*r.x,0.)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV+vec2(0.,2.*r.y)).rgb-.72,0.);\n"
    "  g+=max(texture(uTex,vUV-vec2(0.,2.*r.y)).rgb-.72,0.);\n"
    "  c+=g*.125*.9*uRealStr;\n"
    "  vec3 f=aces(c*1.1);\n"
    "  c=mix(c,f,.6*clamp(uRealStr,0.,1.));\n"
    "  float l0=luma(c);\n"
    "  c+=(vec3(-.02,.01,.03)*(1.-l0)+vec3(.03,.01,-.02)*l0)*uRealStr;\n"
    " }\n"
    " c.r*=1.+.10*uWarm; c.g*=1.+.02*uWarm; c.b*=1.-.12*uWarm;\n"
    " c=(c-.5)*uContrast+.5+uBright;\n"
    " float l=luma(c);\n"
    " c=mix(vec3(l),c,uSat);\n"
    " float mx=max(c.r,max(c.g,c.b)), mn=min(c.r,min(c.g,c.b));\n"
    " c=mix(vec3(l),c,1.+uVib*(1.-(mx-mn)));\n"
    " float d=length(vUV-.5)*1.4142;\n"
    " c*=1.-uVig*smoothstep(.35,1.,d);\n"
    " o=vec4(clamp(c,0.,1.),1.);\n"
    "}\n";

static const char *VS_UI =
    "#version 300 es\n"
    "layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;\n"
    "uniform vec2 uScr; out vec2 vUV; out vec4 vCol;\n"
    "void main(){ vUV=aUV; vCol=aCol;\n"
    " gl_Position=vec4(aPos.x/uScr.x*2.-1., 1.-aPos.y/uScr.y*2., 0., 1.); }\n";

static const char *FS_UI =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D uFont; in vec2 vUV; in vec4 vCol; out vec4 o;\n"
    "void main(){ float t=texture(uFont,vUV).r; o=vec4(vCol.rgb,vCol.a*t); }\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        LOGE("shader compile error: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint makeProg(const char *vs, const char *fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        LOGE("link error: %s", log);
        return 0;
    }
    return p;
}

struct Res {
    EGLContext ctx = EGL_NO_CONTEXT;
    bool ok = false;
    GLuint prog = 0, vao = 0, tex = 0, uiProg = 0, uiVao = 0, uiVbo = 0, font = 0;
    int tw = 0, th = 0;
    GLint uTex, uPx, uSharpen, uContrast, uSat, uVib, uBright, uVig, uWarm, uReal, uRealStr,
        uDlss, uAA, uScr, uFont;
};
static Res g_res[4];

static void initRes(Res &r) {
    r.prog = makeProg(VS_FULL, FS_FX);
    r.uiProg = makeProg(VS_UI, FS_UI);
    if (!r.prog || !r.uiProg) { r.ok = false; return; }
    GLuint p = r.prog;
    r.uTex = glGetUniformLocation(p, "uTex");
    r.uPx = glGetUniformLocation(p, "uPx");
    r.uSharpen = glGetUniformLocation(p, "uSharpen");
    r.uContrast = glGetUniformLocation(p, "uContrast");
    r.uSat = glGetUniformLocation(p, "uSat");
    r.uVib = glGetUniformLocation(p, "uVib");
    r.uBright = glGetUniformLocation(p, "uBright");
    r.uVig = glGetUniformLocation(p, "uVig");
    r.uWarm = glGetUniformLocation(p, "uWarm");
    r.uReal = glGetUniformLocation(p, "uReal");
    r.uRealStr = glGetUniformLocation(p, "uRealStr");
    r.uDlss = glGetUniformLocation(p, "uDlss");
    r.uAA = glGetUniformLocation(p, "uAA");
    r.uScr = glGetUniformLocation(r.uiProg, "uScr");
    r.uFont = glGetUniformLocation(r.uiProg, "uFont");

    glGenVertexArrays(1, &r.vao);

    glGenTextures(1, &r.tex);
    glBindTexture(GL_TEXTURE_2D, r.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParamet
