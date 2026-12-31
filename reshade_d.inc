// reshade_d.inc - bahagi 4 (per-frame effect, hooks, JNI). Huwag i-compile mag-isa.

static volatile int g_calls = 0;
static volatile int g_copyErrLogged = 0;

// gamitin ang parehong format ng framebuffer para walang conversion sa pagkopya
static void fbFormat(GLenum &ifmt, GLenum &fmt, GLenum &type) {
    GLint rb = 8, ab = 0;
    glGetIntegerv(GL_RED_BITS, &rb);
    glGetIntegerv(GL_ALPHA_BITS, &ab);
    if (rb > 0 && rb <= 5) { ifmt = GL_RGB565; fmt = GL_RGB; type = GL_UNSIGNED_SHORT_5_6_5; }
    else if (ab > 0 || rb == 0) { ifmt = GL_RGBA8; fmt = GL_RGBA; type = GL_UNSIGNED_BYTE; }
    else { ifmt = GL_RGB8; fmt = GL_RGB; type = GL_UNSIGNED_BYTE; }
}

static void doEffect(EGLDisplay dpy, EGLSurface surf) {
    int n = __sync_add_and_fetch(&g_calls, 1);
    EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) return;
    if (eglGetCurrentSurface(EGL_DRAW) != surf) return;
    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
    if (w < 64 || h < 64) return;
    Res *r = getRes(ctx);
    if (!r) return;
    if (!r->verDone) {   // tingnan ang bersyon isang beses lang bawat context
        const char *ver = (const char *)glGetString(GL_VERSION);
        r->verOk = ver && strstr(ver, "OpenGL ES 3");
        r->verDone = true;
        LOGI("swap size=%dx%d ver=%s ok=%d", w, h, ver ? ver : "?", (int)r->verOk);
    }
    if (!r->verOk) return;

    pollConfig();
    g_w = w; g_h = h;
    // tanggal muna: bloom, DOF blur at motion blur (naka-off kahit ano pa ang nasa cfg)
    S.bloom = 0; S.dof = 0; S.motion = 0; S.refl = 0;
    {   // FPS counter
        static int fr = 0;
        static double t0 = 0;
        double tn = nowSec();
        if (t0 == 0) t0 = tn;
        fr++;
        if (tn - t0 >= 0.5) { g_fps = (int)(fr / (tn - t0) + 0.5); fr = 0; t0 = tn; }
    }

    bool fxOn = S.enabled > 0.5f;
    bool uiOn = S.icon > 0.5f || g_menu;
    if (!fxOn && !uiOn) return;   // walang gagawin = walang gastos

    GLS st;
    saveState(st);

    if (!r->inited) {
        initRes(*r);
        LOGI("init resources ok=%d bloomBad=%d", (int)r->ok, (int)g_bloomBad);
    }
    if (!r->ok) { restoreState(st); return; }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_RASTERIZER_DISCARD);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    for (int u = 2; u >= 0; u--) {
        glActiveTexture(GL_TEXTURE0 + u);
        glBindSampler(u, 0);
    }

    int q = (int)(S.quality + 0.5f);
    if (q < 0) q = 0;
    if (q > 2) q = 2;

    if (fxOn) {
        // kung mas maliit sa 100% ang FX SCALE, babaan muna ang laki ng kopya (mas magaan sa GPU)
        int ew = w, eh = h;
        bool scaled = S.fxScale < 0.99f;
        if (scaled) {
            ew = (int)(w * S.fxScale + 0.5f); if (ew < 16) ew = 16;
            eh = (int)(h * S.fxScale + 0.5f); if (eh < 16) eh = 16;
        }
        glBindTexture(GL_TEXTURE_2D, r->tex);
        if (r->tw != ew || r->th != eh) {
            fbFormat(r->ifmt, r->fmt, r->type);   // format kinukuha lang kapag nagbago ang laki
            glTexImage2D(GL_TEXTURE_2D, 0, r->ifmt, ew, eh, 0, r->fmt, r->type, nullptr);
            r->tw = ew; r->th = eh;
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, r->sfbo);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r->tex, 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        }
        while (glGetError() != GL_NO_ERROR) {}
        GLenum err;
        if (scaled) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, r->sfbo);
            glBlitFramebuffer(0, 0, w, h, 0, 0, ew, eh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            err = glGetError();
        } else {
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
            err = glGetError();
        }
        if (err == GL_NO_ERROR) {
            bool bloomOn = false;
            if (S.bloom > 0.01f) {
                static int bframe = 0;   // sa LOW/MEDIUM, bawat ikalawang frame lang ang bloom
                bool doB = (q >= 2) || ((bframe++ & 1) == 0) || r->bw == 0;
                bloomOn = doB ? runBloom(r, ew, eh, q) : (!g_bloomBad && r->bw > 0);
            }
            bool motionOn = S.motion > 0.01f && !scaled;
            if (motionOn && (r->hw != ew || r->hh != eh)) {
                glActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, r->hist);
                glTexImage2D(GL_TEXTURE_2D, 0, r->ifmt, w, h, 0, r->fmt, r->type, nullptr);
                r->hw = ew; r->hh = eh;
                r->hasHist = false;
                glActiveTexture(GL_TEXTURE0);
            }
            if (!motionOn) r->hasHist = false;

            glViewport(0, 0, w, h);   // runBloom nagpalit ng viewport
            unsigned key = makeKey(q, bloomOn, motionOn);
            if (key != r->key) buildVariant(*r, key);

            if (r->prog) {
                glUseProgram(r->prog);
                glUniform1i(r->loc[U_TEX], 0);
                glUniform2f(r->loc[U_PX], 1.0f / ew, 1.0f / eh);
                glUniform1f(r->loc[U_SHARPEN], S.sharpen);
                glUniform1f(r->loc[U_CONTRAST], S.contrast);
                glUniform1f(r->loc[U_SAT], S.saturation);
                glUniform1f(r->loc[U_VIB], S.vibrance);
                glUniform1f(r->loc[U_BRIGHT], S.brightness);
                glUniform1f(r->loc[U_VIG], S.vignette);
                glUniform1f(r->loc[U_WARM], S.warm);
                glUniform1f(r->loc[U_REALSTR], S.realStr);
                glUniform1f(r->loc[U_AA], S.aa);
                glUniform1f(r->loc[U_DOF], S.dof);
                glUniform1f(r->loc[U_FOCUS], S.dofFocus);
                glUniform1f(r->loc[U_HAZE], S.haze);
                glUniform1f(r->loc[U_REFL], S.refl);
                glUniform1f(r->loc[U_SKIN], S.skin);
                glUniform1f(r->loc[U_SKINSM], S.skinSm);
                glUniform1f(r->loc[U_SWEAT], S.sweat);
                glUniform1f(r->loc[U_TECH], S.tech);
                glUniform1f(r->loc[U_CURVE], S.curve);
                glUniform1f(r->loc[U_GAMMA], S.gamma);
                glUniform1f(r->loc[U_LIFT], S.lift);
                glUniform1f(r->loc[U_GAIN], S.gain);
                glUniform1f(r->loc[U_BLACK], S.black);
                glUniform1f(r->loc[U_WHITE], S.white);
                glUniform1f(r->loc[U_FWARM], S.floorWarm);
                glUniform1f(r->loc[U_DEPTHF], S.depthField);
                if (bloomOn) {
                    glUniform1i(r->loc[U_BLOOMTEX], 1);
                    glUniform1f(r->loc[U_BLOOM], S.bloom);
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D, r->bt[0]);
                }
                if (motionOn) {
                    glUniform1i(r->loc[U_HIST], 2);
                    glUniform1f(r->loc[U_MOTION], S.motion);
                    glUniform1f(r->loc[U_HASHIST], r->hasHist ? 1.f : 0.f);
                    glActiveTexture(GL_TEXTURE2);
                    glBindTexture(GL_TEXTURE_2D, r->hist);
                }
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, r->tex);
                glBindVertexArray(r->vao);
                {   // buong screen ang susulatan, kaya hindi na kailangang i-load ang lumang laman
                    GLenum att = GL_COLOR;
                    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &att);
                }
                glDrawArrays(GL_TRIANGLES, 0, 3);

                if (motionOn) {
                    glActiveTexture(GL_TEXTURE2);
                    while (glGetError() != GL_NO_ERROR) {}
                    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
                    r->hasHist = (glGetError() == GL_NO_ERROR);
                    glActiveTexture(GL_TEXTURE0);
                }
            }
        } else if (!g_copyErrLogged) {
            g_copyErrLogged = 1;
            LOGE("glCopyTexSubImage2D failed err=0x%x (effect skipped)", err);
        }
    }

    // overlay: icon + menu
    if (uiOn) {
        std::vector<float> verts;
        verts.reserve(g_menu ? 6 * 8 * 1200 : 6 * 8 * 16);
        UI u;
        u.v = &verts;
        u.W = (float)w; u.H = (float)h; u.sc = uiScale((float)h);
        buildUI(u);
        if (!verts.empty()) {
            glActiveTexture(GL_TEXTURE0);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glBlendEquation(GL_FUNC_ADD);
            glUseProgram(r->uiProg);
            glUniform2f(r->uScr, (float)w, (float)h);
            glUniform1i(r->uFont, 0);
            glBindTexture(GL_TEXTURE_2D, r->font);
            glBindVertexArray(r->uiVao);
            glBindBuffer(GL_ARRAY_BUFFER, r->uiVbo);
            glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts.size() / 8));
        }
    }

    restoreState(st);
}

// ---------------------------------------------------------------- frame limiter
// pinipigilan ang laro na lumampas sa FPS LIMIT (0 = walang limit)
static void paceFrame() {
    static double next = 0;
    int lim = (int)(S.fpsLimit + 0.5f);
    if (lim <= 0) { next = 0; return; }
    double period = 1.0 / lim;
    double t = nowSec();
    if (next == 0) next = t;
    double wait = next - t;
    if (wait > 0) usleep((useconds_t)(wait * 1e6));
    next += period;
    double now = nowSec();
    if (next < now - period) next = now;   // kung nahuhuli, huwag mag-ipon ng atraso
}

// ---------------------------------------------------------------- hooks
typedef EGLBoolean (*SwapFn)(EGLDisplay, EGLSurface);
typedef EGLBoolean (*SwapDamageFn)(EGLDisplay, EGLSurface, EGLint *, EGLint);
typedef void *(*GetProcFn)(const char *);

static SwapFn g_o_swap = nullptr;
static SwapDamageFn g_o_dmgK = nullptr, g_o_dmgE = nullptr;
static GetProcFn g_o_getproc = nullptr;

static EGLBoolean my_swap(EGLDisplay d, EGLSurface s) {
    paceFrame();
    doEffect(d, s);
    return g_o_swap ? g_o_swap(d, s) : eglSwapBuffers(d, s);
}
static EGLBoolean my_swap_dmgK(EGLDisplay d, EGLSurface s, EGLint *rects, EGLint n) {
    paceFrame();
    doEffect(d, s);
    if (g_o_dmgK) return g_o_dmgK(d, s, rects, n);
    return g_o_swap ? g_o_swap(d, s) : eglSwapBuffers(d, s);
}
static EGLBoolean my_swap_dmgE(EGLDisplay d, EGLSurface s, EGLint *rects, EGLint n) {
    paceFrame();
    doEffect(d, s);
    if (g_o_dmgE) return g_o_dmgE(d, s, rects, n);
    return g_o_swap ? g_o_swap(d, s) : eglSwapBuffers(d, s);
}
static void *my_getproc(const char *name) {
    void *f = g_o_getproc ? g_o_getproc(name) : nullptr;
    if (!name || !f) return f;
    if (!strcmp(name, "eglSwapBuffers")) { if (!g_o_swap) g_o_swap = (SwapFn)f; return (void *)my_swap; }
    if (!strcmp(name, "eglSwapBuffersWithDamageKHR")) { if (!g_o_dmgK) g_o_dmgK = (SwapDamageFn)f; return (void *)my_swap_dmgK; }
    if (!strcmp(name, "eglSwapBuffersWithDamageEXT")) { if (!g_o_dmgE) g_o_dmgE = (SwapDamageFn)f; return (void *)my_swap_dmgE; }
    return f;
}

static void *installThread(void *) {
    loadConfig();
    LOGI("v3 installThread: cfg loaded (quality=%.0f bloom=%.2f dof=%.2f motion=%.2f haze=%.2f)",
         S.quality, S.bloom, S.dof, S.motion, S.haze);
    xhook_register(".*\\.so$", "eglSwapBuffers", (void *)my_swap, (void **)&g_o_swap);
    xhook_register(".*\\.so$", "eglSwapBuffersWithDamageKHR", (void *)my_swap_dmgK, (void **)&g_o_dmgK);
    xhook_register(".*\\.so$", "eglSwapBuffersWithDamageEXT", (void *)my_swap_dmgE, (void **)&g_o_dmgE);
    xhook_register(".*\\.so$", "eglGetProcAddress", (void *)my_getproc, (void **)&g_o_getproc);
    xhook_register(".*\\.so$", "AMotionEvent_getAction", (void *)my_getAction, (void **)&g_o_act);
    xhook_register(".*\\.so$", "AMotionEvent_getX", (void *)my_getX, (void **)&g_o_x);
    xhook_register(".*\\.so$", "AMotionEvent_getY", (void *)my_getY, (void **)&g_o_y);
    xhook_ignore(".*libreshadenba.*", NULL);
    xhook_ignore("^/system/.*", NULL);
    xhook_ignore("^/system_ext/.*", NULL);
    xhook_ignore("^/vendor/.*", NULL);
    xhook_ignore("^/product/.*", NULL);
    xhook_ignore("^/apex/.*", NULL);
    for (int i = 0; i < 240; i++) {
        xhook_refresh(0);
        if (i == 5 || i == 40 || i == 120 || i == 239)
            LOGI("hook check #%d: swaps=%d touchCalls=%d maxTouch=%.0fx%.0f surface=%dx%d", i,
                 g_calls, g_touchCalls, g_maxX, g_maxY, g_w, g_h);
        usleep(500000);
    }
    return nullptr;
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *, void *) {
    LOGI("JNI_OnLoad: libreshadenba v3 loaded");
    pthread_t t;
    pthread_create(&t, nullptr, installThread, nullptr);
    pthread_detach(t);
    return JNI_VERSION_1_6;
}
