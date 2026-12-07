// NBA2K20 Android - simple ReShade-style post-processing lib
// Hooks eglSwapBuffers (via xHook) and applies a fullscreen shader.
// Config: /sdcard/Android/data/com.t2ksports.nba2k20and/files/reshade.cfg
// Log:    /sdcard/reshade_log.txt

#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <stdarg.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "xhook.h"

#define TAG "NBA_RESHADE"

static void rs_log(int prio, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(prio, TAG, "%s", buf);
    static const char *paths[2] = {
        "/sdcard/reshade_log.txt",
        "/sdcard/Android/data/com.t2ksports.nba2k20and/files/reshade_log.txt"
    };
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(paths[i], "a");
        if (f) { fprintf(f, "%s\n", buf); fclose(f); }
    }
}
#define LOGI(...) rs_log(ANDROID_LOG_INFO, __VA_ARGS__)
#define LOGE(...) rs_log(ANDROID_LOG_ERROR, __VA_ARGS__)

static const char *CFG_PATH =
    "/sdcard/Android/data/com.t2ksports.nba2k20and/files/reshade.cfg";

struct Settings {
    float sharpen    = 0.45f;
    float contrast   = 1.08f;
    float saturation = 1.15f;
    float vibrance   = 0.25f;
    float brightness = 0.00f;
    float vignette   = 0.20f;
    int   enabled    = 1;
    int   realistic  = 0;
    float realStr    = 1.0f;
    int   dlss5      = 0;
    float aa         = 0.7f;
} S;

static void loadConfig() {
    FILE *f = fopen(CFG_PATH, "r");
    if (!f) { LOGI("No cfg file at %s, using defaults", CFG_PATH); return; }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        float v = (float)atof(eq + 1);
        if (!strcmp(line, "sharpen")) S.sharpen = v;
        else if (!strcmp(line, "contrast")) S.contrast = v;
        else if (!strcmp(line, "saturation")) S.saturation = v;
        else if (!strcmp(line, "vibrance")) S.vibrance = v;
        else if (!strcmp(line, "brightness")) S.brightness = v;
        else if (!strcmp(line, "vignette")) S.vignette = v;
        else if (!strcmp(line, "enabled")) S.enabled = (int)v;
        else if (!strcmp(line, "realistic")) S.realistic = (int)v;
        else if (!strcmp(line, "realistic_strength")) S.realStr = v;
        else if (!strcmp(line, "dlss5")) S.dlss5 = (int)v;
        else if (!strcmp(line, "dlss5_aa")) S.aa = v;
    }
    fclose(f);
    LOGI("Config loaded: enabled=%d sat=%.2f vig=%.2f contrast=%.2f real=%d dlss5=%d",
         S.enabled, S.saturation, S.vignette, S.contrast, S.realistic, S.dlss5);
}

static const char *VS =
    "#version 300 es\n"
    "out vec2 uv;\n"
    "void main(){\n"
    "  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
    "  uv = p;\n"
    "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

static const char *FS =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec2 uv;\n"
    "out vec4 outColor;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uPx;\n"
    "uniform float uSharpen, uContrast, uSat, uVib, uBright, uVig;\n"
    "uniform float uReal, uRealStr, uDlss, uAA;\n"
    "vec3 aces(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0); }\n"
    "float luma(vec3 c){ return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "void main(){\n"
    "  vec3 c = texture(uTex, uv).rgb;\n"
    "  vec3 n = texture(uTex, uv + vec2(0.0, uPx.y)).rgb;\n"
    "  vec3 s = texture(uTex, uv - vec2(0.0, uPx.y)).rgb;\n"
    "  vec3 e = texture(uTex, uv + vec2(uPx.x, 0.0)).rgb;\n"
    "  vec3 w = texture(uTex, uv - vec2(uPx.x, 0.0)).rgb;\n"
    "  vec3 blur = (n + s + e + w) * 0.25;\n"
    "  float lC = luma(c), lN = luma(n), lS = luma(s), lE = luma(e), lW = luma(w);\n"
    "  float lMin = min(lC, min(min(lN, lS), min(lE, lW)));\n"
    "  float lMax = max(lC, max(max(lN, lS), max(lE, lW)));\n"
    "  float edge = clamp((lMax - lMin) * 4.0, 0.0, 1.0);\n"
    "  float amt = uSharpen;\n"
    "  if (uDlss > 0.5) {\n"
    "    vec3 d1 = texture(uTex, uv + uPx).rgb;\n"
    "    vec3 d2 = texture(uTex, uv - uPx).rgb;\n"
    "    vec3 d3 = texture(uTex, uv + vec2(uPx.x, -uPx.y)).rgb;\n"
    "    vec3 d4 = texture(uTex, uv + vec2(-uPx.x, uPx.y)).rgb;\n"
    "    vec3 smoothC = (c * 2.0 + n + s + e + w + d1 + d2 + d3 + d4) / 10.0;\n"
    "    c = mix(c, smoothC, edge * uAA);\n"
    "    amt = uSharpen * (0.4 + 1.6 * (1.0 - edge));\n"
    "  }\n"
    "  c += (c - blur) * amt * 2.0;\n"
    "  c += uBright;\n"
    "  c = (c - 0.5) * uContrast + 0.5;\n"
    "  float l = luma(c);\n"
    "  c = mix(vec3(l), c, uSat);\n"
    "  float mx = max(c.r, max(c.g, c.b));\n"
    "  float mn = min(c.r, min(c.g, c.b));\n"
    "  float satNow = mx - mn;\n"
    "  c = mix(vec3(luma(c)), c, 1.0 + uVib * (1.0 - satNow));\n"
    "  vec2 d = uv - 0.5;\n"
    "  float v = 1.0 - dot(d, d) * uVig * 2.0;\n"
    "  c *= clamp(v, 0.0, 1.0);\n"
    "  if (uReal > 0.5) {\n"
    "    vec3 g = texture(uTex, uv + uPx * vec2( 3.0,  3.0)).rgb\n"
    "           + texture(uTex, uv + uPx * vec2(-3.0,  3.0)).rgb\n"
    "           + texture(uTex, uv + uPx * vec2( 3.0, -3.0)).rgb\n"
    "           + texture(uTex, uv + uPx * vec2(-3.0, -3.0)).rgb;\n"
    "    g *= 0.25;\n"
    "    float hi = max(luma(g) - 0.6, 0.0);\n"
    "    c += g * hi * 0.4 * uRealStr;\n"
    "    c = mix(c, aces(c * 1.1), clamp(0.6 * uRealStr, 0.0, 1.0));\n"
    "    float lr = luma(c);\n"
    "    c += mix(vec3(-0.012, 0.0, 0.022), vec3(0.025, 0.012, -0.015), lr) * uRealStr;\n"
    "    c = mix(vec3(luma(c)), c, 1.0 - 0.06 * uRealStr);\n"
    "  }\n"
    "  outColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        LOGE("Shader error: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static EGLContext g_ctx = EGL_NO_CONTEXT;
static GLuint g_prog = 0, g_tex = 0, g_vao = 0;
static GLint u_tex, u_px, u_sharpen, u_contrast, u_sat, u_vib, u_bright, u_vig;
static GLint u_real, u_realstr, u_dlss, u_aa;
static int g_w = 0, g_h = 0;
static bool g_failed = false;
static volatile int g_calls = 0;

static bool initResources() {
    GLuint vs = compile(GL_VERTEX_SHADER, VS);
    GLuint fs = compile(GL_FRAGMENT_SHADER, FS);
    if (!vs || !fs) return false;
    g_prog = glCreateProgram();
    glAttachShader(g_prog, vs);
    glAttachShader(g_prog, fs);
    glLinkProgram(g_prog);
    GLint ok = 0;
    glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) { LOGE("Program link failed"); return false; }
    u_tex = glGetUniformLocation(g_prog, "uTex");
    u_px = glGetUniformLocation(g_prog, "uPx");
    u_sharpen = glGetUniformLocation(g_prog, "uSharpen");
    u_contrast = glGetUniformLocation(g_prog, "uContrast");
    u_sat = glGetUniformLocation(g_prog, "uSat");
    u_vib = glGetUniformLocation(g_prog, "uVib");
    u_bright = glGetUniformLocation(g_prog, "uBright");
    u_vig = glGetUniformLocation(g_prog, "uVig");
    u_real = glGetUniformLocation(g_prog, "uReal");
    u_realstr = glGetUniformLocation(g_prog, "uRealStr");
    u_dlss = glGetUniformLocation(g_prog, "uDlss");
    u_aa = glGetUniformLocation(g_prog, "uAA");
    glGenVertexArrays(1, &g_vao);
    glGenTextures(1, &g_tex);
    g_w = g_h = 0;
    return true;
}

static void resizeTexture(int w, int h) {
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g_w = w; g_h = h;
}

static void applyEffect(int w, int h) {
    GLint prog, vao, fbo, tex2d, actTex, vp[4], arrBuf;
    GLboolean blend, depth, cull, scissor, stencil, dither;
    GLboolean cmask[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &actTex);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrBuf);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2d);
    blend = glIsEnabled(GL_BLEND);
    depth = glIsEnabled(GL_DEPTH_TEST);
    cull = glIsEnabled(GL_CULL_FACE);
    scissor = glIsEnabled(GL_SCISSOR_TEST);
    stencil = glIsEnabled(GL_STENCIL_TEST);
    dither = glIsEnabled(GL_DITHER);
    glGetBooleanv(GL_COLOR_WRITEMASK, cmask);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, w, h);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    if (w != g_w || h != g_h) resizeTexture(w, h);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);

    glUseProgram(g_prog);
    glUniform1i(u_tex, 0);
    glUniform2f(u_px, 1.0f / w, 1.0f / h);
    glUniform1f(u_sharpen, S.sharpen);
    glUniform1f(u_contrast, S.contrast);
    glUniform1f(u_sat, S.saturation);
    glUniform1f(u_vib, S.vibrance);
    glUniform1f(u_bright, S.brightness);
    glUniform1f(u_vig, S.vignette);
    glUniform1f(u_real, S.realistic ? 1.0f : 0.0f);
    glUniform1f(u_realstr, S.realStr);
    glUniform1f(u_dlss, S.dlss5 ? 1.0f : 0.0f);
    glUniform1f(u_aa, S.aa);

    glBindVertexArray(g_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(vao);
    glUseProgram(prog);
    glBindTexture(GL_TEXTURE_2D, tex2d);
    glActiveTexture(actTex);
    glBindBuffer(GL_ARRAY_BUFFER, arrBuf);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glColorMask(cmask[0], cmask[1], cmask[2], cmask[3]);
    if (blend) glEnable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (cull) glEnable(GL_CULL_FACE);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (stencil) glEnable(GL_STENCIL_TEST);
    if (dither) glEnable(GL_DITHER); else glDisable(GL_DITHER);
}

static void doEffect(EGLDisplay dpy, EGLSurface surf) {
    int n = ++g_calls;
    if (!S.enabled || g_failed) return;
    EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) return;
    GLint major = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    if (glGetError() != GL_NO_ERROR) major = 2;
    if (n <= 3) LOGI("swap call #%d ctx=%p GL major=%d", n, (void *)ctx, (int)major);
    if (major < 3) return;
    if (ctx != g_ctx) {
        g_ctx = ctx;
        if (!initResources()) { g_failed = true; LOGE("init failed"); return; }
        const char *ver = (const char *)glGetString(GL_VERSION);
        LOGI("Reshade initialised: %s", ver ? ver : "?");
    }
    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
    if (n <= 3) LOGI("surface %dx%d", (int)w, (int)h);
    if (w > 0 && h > 0) applyEffect(w, h);
}

typedef void (*GenericFn)(void);
typedef EGLBoolean (*SwapFn)(EGLDisplay, EGLSurface);
typedef EGLBoolean (*SwapDamageFn)(EGLDisplay, EGLSurface, EGLint *, EGLint);

static SwapFn orig_swap = nullptr;
static SwapDamageFn orig_swap_damage = nullptr;
static GenericFn (*orig_getproc)(const char *) = nullptr;

static EGLBoolean my_swap(EGLDisplay dpy, EGLSurface surf) {
    doEffect(dpy, surf);
    return orig_swap ? orig_swap(dpy, surf) : EGL_FALSE;
}

static EGLBoolean my_swap_damage(EGLDisplay dpy, EGLSurface surf, EGLint *rects, EGLint nrects) {
    doEffect(dpy, surf);
    if (orig_swap_damage) return orig_swap_damage(dpy, surf, rects, nrects);
    return orig_swap ? orig_swap(dpy, surf) : EGL_FALSE;
}

static GenericFn my_getproc(const char *name) {
    GenericFn real = orig_getproc ? orig_getproc(name) : nullptr;
    if (name && real) {
        if (!strcmp(name, "eglSwapBuffers")) {
            if (!orig_swap) orig_swap = (SwapFn)real;
            return (GenericFn)my_swap;
        }
        if (!strcmp(name, "eglSwapBuffersWithDamageKHR") ||
            !strcmp(name, "eglSwapBuffersWithDamageEXT")) {
            if (!orig_swap_damage) orig_swap_damage = (SwapDamageFn)real;
            return (GenericFn)my_swap_damage;
        }
    }
    return real;
}

static void *installThread(void *) {
    loadConfig();
    xhook_register(".*\\.so$", "eglSwapBuffers", (void *)my_swap, (void **)&orig_swap);
    xhook_register(".*\\.so$", "eglSwapBuffersWithDamageKHR",
                   (void *)my_swap_damage, (void **)&orig_swap_damage);
    xhook_register(".*\\.so$", "eglSwapBuffersWithDamageEXT",
                   (void *)my_swap_damage, (void **)&orig_swap_damage);
    xhook_register(".*\\.so$", "eglGetProcAddress", (void *)my_getproc, (void **)&orig_getproc);
    xhook_ignore(".*libreshadenba\\.so$", nullptr);
    xhook_ignore("^/system/.*", nullptr);
    xhook_ignore("^/system_ext/.*", nullptr);
    xhook_ignore("^/vendor/.*", nullptr);
    xhook_ignore("^/product/.*", nullptr);
    xhook_ignore("^/apex/.*", nullptr);
    LOGI("hooks registered, refreshing for ~2 minutes");
    // The game loads its libs after us, so keep refreshing.
    for (int i = 0; i < 240; i++) {
        xhook_refresh(0);
        if (i == 5 || i == 40 || i == 120 || i == 239)
            LOGI("hook check #%d: swap calls so far=%d", i, (int)g_calls);
        usleep(500000);
    }
    LOGI("hook refresh finished");
    return nullptr;
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *) {
    LOGI("JNI_OnLoad: libreshadenba loaded");
    pthread_t t;
    pthread_create(&t, nullptr, installThread, nullptr);
    pthread_detach(t);
    return JNI_VERSION_1_6;
}
