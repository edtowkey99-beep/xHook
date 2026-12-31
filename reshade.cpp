// reshadenba v3 - bahagi 1 (core, settings, menu model, font)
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
    float enabled = 1, icon = 1, quality = 1;
    float sharpen = 0.30f, contrast = 1.05f, saturation = 1.08f, vibrance = 0.15f;
    float brightness = 0, vignette = 0.10f, warm = 0;
    float realistic = 0, realStr = 1.0f, dlss5 = 0, aa = 0.7f;
    float bloom = 0, dof = 0, dofFocus = 0.5f, motion = 0, haze = 0, refl = 0;
    float skin = 0, skinSm = 0, sweat = 0, tech = 0, curve = 0, gamma = 1, lift = 0, gain = 1;
    float black = 0, white = 1, fxaa = 0, skinView = 0, fpsShow = 1;
    float iconX = 0.30f, iconY = 0.02f;   // posisyon ng icon (fraction ng screen)
    float iconMini = 0;                   // 1 = maliit na icon lang
    float reflHigh = 0;                   // 0 = reflection medium, 1 = high
    float floorWarm = 0.30f;              // init ng ilaw na nakatutok sa sahig
    float depthField = 0.30f;             // ilaw na pool sa sahig (depth on field)
    float fxScale = 0.75f;                // laki ng pagproseso ng FX (0.5-1.0); mas maliit = mas magaan
    float fpsLimit = 0;                   // 0 = walang limit, 30 o 60 = limit ng FPS ng laro
};
static Settings S;

struct Key { const char *k; float *p; };
static Key KEYS[] = {
    {"enabled", &S.enabled}, {"icon", &S.icon}, {"quality", &S.quality},
    {"sharpen", &S.sharpen}, {"contrast", &S.contrast}, {"saturation", &S.saturation},
    {"vibrance", &S.vibrance}, {"brightness", &S.brightness}, {"vignette", &S.vignette},
    {"warm", &S.warm}, {"realistic", &S.realistic}, {"realistic_strength", &S.realStr},
    {"dlss5", &S.dlss5}, {"dlss5_aa", &S.aa}, {"bloom", &S.bloom}, {"dof", &S.dof},
    {"dof_focus", &S.dofFocus}, {"motion_blur", &S.motion}, {"haze", &S.haze},
    {"floor_reflection", &S.refl}, {"skin_tone", &S.skin}, {"skin_smooth", &S.skinSm},
    {"sweat", &S.sweat}, {"technicolor", &S.tech}, {"curves", &S.curve}, {"gamma", &S.gamma},
    {"shadows", &S.lift}, {"highlights", &S.gain}, {"black_point", &S.black},
    {"white_point", &S.white}, {"fxaa", &S.fxaa}, {"skin_view", &S.skinView},
    {"fps_counter", &S.fpsShow}, {"icon_x", &S.iconX}, {"icon_y", &S.iconY}, {"icon_mini", &S.iconMini}, {"fps_limit", &S.fpsLimit}, {"reflection_high", &S.reflHigh}, {"floor_warm", &S.floorWarm}, {"depth_on_field", &S.depthField}, {"fx_scale", &S.fxScale},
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
// 0-7 = kaliwang column, 8-15 = kanang column
static Item ITEMS[] = {
    {"REALISTIC", &S.realistic, 0, 1, 1, 1},
    {"DLSS5", &S.dlss5, 0, 1, 1, 1},
    {"REAL FOG", &S.haze, 0, 1, 0.05f, 0},
    {"DEPTH ON FIELD", &S.depthField, 0, 1, 0.05f, 0},
    {"FX SCALE", &S.fxScale, 0.5f, 1.0f, 0.05f, 0},
    {"FLOOR WARM", &S.floorWarm, 0, 1, 0.05f, 0},
    {"SHARPEN", &S.sharpen, 0, 1.5f, 0.05f, 0},
    {"REAL STR", &S.realStr, 0, 1, 0.05f, 0},
    {"DLSS AA", &S.aa, 0, 1, 0.05f, 0},
    {"CONTRAST", &S.contrast, 0.8f, 1.5f, 0.02f, 0},
    {"SATURATION", &S.saturation, 0, 2, 0.05f, 0},
    {"VIBRANCE", &S.vibrance, 0, 1, 0.05f, 0},
    {"BRIGHTNESS", &S.brightness, -0.2f, 0.2f, 0.01f, 0},
    {"VIGNETTE", &S.vignette, 0, 1, 0.05f, 0},
    // pahina 2
    {"SKIN TONE", &S.skin, 0, 1, 0.05f, 0},
    {"SKIN SMOOTH", &S.skinSm, 0, 1, 0.05f, 0},
    {"SWEAT", &S.sweat, 0, 1, 0.05f, 0},
    {"TECHNICOLOR", &S.tech, 0, 1, 0.05f, 0},
    {"CURVES", &S.curve, 0, 1, 0.05f, 0},
    {"GAMMA", &S.gamma, 0.6f, 1.6f, 0.02f, 0},
    {"SHADOWS", &S.lift, -0.1f, 0.1f, 0.01f, 0},
    {"HIGHLIGHTS", &S.gain, 0.8f, 1.3f, 0.02f, 0},
    {"BLACK POINT", &S.black, 0, 0.15f, 0.01f, 0},
    {"WHITE POINT", &S.white, 0.85f, 1, 0.01f, 0},
    {"FXAA", &S.fxaa, 0, 1, 1, 1},
    {"SKIN VIEW", &S.skinView, 0, 1, 1, 1},
    {"FPS COUNTER", &S.fpsShow, 0, 1, 1, 1},
    {"ICON MINI", &S.iconMini, 0, 1, 1, 1},
    {"FPS LIMIT", &S.fpsLimit, 0, 60, 30, 0},
};
static const int NITEMS = sizeof(ITEMS) / sizeof(ITEMS[0]);
static const int PER_COL = 9;
static const int PAGE1_N = 14;   // bilang ng item sa unang pahina
static volatile int g_page = 0;
static inline int pageFirst() { return g_page ? PAGE1_N : 0; }
static inline int pageCount() { return g_page ? NITEMS - PAGE1_N : PAGE1_N; }

static volatile int g_menu = 0;
static volatile int g_fps = 0;
static volatile int g_w = 0, g_h = 0;

static void markDirty() { g_dirty = 1; g_dirtyT = nowSec(); }

static void applyPreset(int n) {
    S.bloom = 0; S.dof = 0; S.motion = 0; S.haze = 0; S.dofFocus = 0.5f; S.refl = 0;
    S.skin = 0; S.skinSm = 0; S.sweat = 0; S.tech = 0; S.curve = 0; S.gamma = 1; S.lift = 0;
    S.gain = 1; S.black = 0; S.white = 1; S.fxaa = 0; S.skinView = 0;
    if (n == 0) { // natural
        S.sharpen = .30f; S.contrast = 1.05f; S.saturation = 1.08f; S.vibrance = .15f;
        S.brightness = 0; S.vignette = .10f; S.warm = 0; S.realistic = 0; S.realStr = 1;
        S.dlss5 = 0; S.aa = .7f;
    } else if (n == 1) { // cinema
        S.sharpen = .40f; S.contrast = 1.10f; S.saturation = 1.05f; S.vibrance = .20f;
        S.brightness = 0; S.vignette = .20f; S.warm = .30f; S.realistic = 1; S.realStr = 1;
        S.dlss5 = 1; S.aa = .7f;
        S.bloom = .45f; S.dof = .25f; S.motion = .15f; S.haze = .15f; S.refl = .35f;
        S.skin = .30f; S.skinSm = .20f; S.sweat = .25f; S.curve = .25f;
    } else if (n == 2) { // vivid
        S.sharpen = .50f; S.contrast = 1.15f; S.saturation = 1.35f; S.vibrance = .40f;
        S.brightness = .02f; S.vignette = .10f; S.warm = .10f; S.realistic = 0; S.realStr = 1;
        S.dlss5 = 1; S.aa = .7f;
        S.bloom = .25f; S.tech = .15f;
    } else { // light: pinakamagaan, kulay lang
        S.sharpen = 0; S.contrast = 1.05f; S.saturation = 1.08f; S.vibrance = .15f;
        S.brightness = 0; S.vignette = 0; S.warm = 0; S.realistic = 0; S.realStr = 1;
        S.dlss5 = 0; S.aa = .7f; S.quality = 0;
    }
}

// ids: 1 icon, 2 close, 100+2i toggle, 300-302 preset, 303 fx on/off,
//      310-312 quality, 400+i slider
static void applyHit(int id) {
    if (id == 1) { g_menu = !g_menu; return; }
    if (id == 2) { g_menu = 0; return; }
    if (id == 4) { g_page = !g_page; return; }
    if (id >= 100 && id < 100 + NITEMS * 2) {
        Item &it = ITEMS[(id - 100) / 2];
        if (it.toggle) { *it.p = *it.p > 0.5f ? 0.f : 1.f; markDirty(); }
        return;
    }
    if (id == 304) { applyPreset(3); markDirty(); return; }
    if (id >= 300 && id <= 302) { applyPreset(id - 300); markDirty(); return; }
    if (id == 303) { S.enabled = S.enabled > 0.5f ? 0.f : 1.f; markDirty(); return; }
    if (id >= 310 && id <= 312) { S.quality = (float)(id - 310); markDirty(); return; }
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

#include "reshade_b.inc"
