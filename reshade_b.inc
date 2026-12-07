// reshade_b.inc - bahagi 2 ng reshade.cpp (huwag i-compile mag-isa)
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
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // font atlas
    std::vector<unsigned char> a(ATLAS_W * ATLAS_H, 0);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) a[y * ATLAS_W + x] = 255;
    for (int g = 0; g < NGLYPH; g++)
        for (int row = 0; row < 7; row++)
            for (int c = 0; c < 5; c++)
                if (GL5[g][row] & (1 << (4 - c))) a[row * ATLAS_W + (g + 1) * 8 + c] = 255;
    glGenTextures(1, &r.font);
    glBindTexture(GL_TEXTURE_2D, r.font);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, a.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenVertexArrays(1, &r.uiVao);
    glGenBuffers(1, &r.uiVbo);
    glBindVertexArray(r.uiVao);
    glBindBuffer(GL_ARRAY_BUFFER, r.uiVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 32, (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, (void *)8);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 32, (void *)16);
    r.ok = true;
}

static Res *getRes(EGLContext ctx) {
    for (int i = 0; i < 4; i++) if (g_res[i].ctx == ctx) return &g_res[i];
    for (int i = 0; i < 4; i++)
        if (g_res[i].ctx == EGL_NO_CONTEXT) { g_res[i].ctx = ctx; return &g_res[i]; }
    return nullptr;
}

// ---------------------------------------------------------------- per-frame work
static volatile int g_calls = 0;
static volatile int g_copyErrLogged = 0;

struct GLS {
    GLint prog, vao, abuf, rfbo, dfbo, atex, tex0, samp0, vp[4];
    GLint bsrc, bdst, bsa, bda, beq, beqa, unp;
    GLboolean cm[4];
    GLboolean blend, depth, cull, scis, sten, rd, a2c;
};

static void saveState(GLS &s) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &s.prog);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.abuf);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s.rfbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.dfbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s.atex);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex0);
    glGetIntegerv(GL_SAMPLER_BINDING, &s.samp0);
    glGetIntegerv(GL_VIEWPORT, s.vp);
    glGetIntegerv(GL_BLEND_SRC_RGB, &s.bsrc);
    glGetIntegerv(GL_BLEND_DST_RGB, &s.bdst);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.bsa);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &s.bda);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.beq);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.beqa);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &s.unp);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.cm);
    s.blend = glIsEnabled(GL_BLEND);
    s.depth = glIsEnabled(GL_DEPTH_TEST);
    s.cull = glIsEnabled(GL_CULL_FACE);
    s.scis = glIsEnabled(GL_SCISSOR_TEST);
    s.sten = glIsEnabled(GL_STENCIL_TEST);
    s.rd = glIsEnabled(GL_RASTERIZER_DISCARD);
    s.a2c = glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

static void setEnabled(GLenum cap, GLboolean on) {
    if (on) glEnable(cap); else glDisable(cap);
}

static void restoreState(const GLS &s) {
    glUseProgram(s.prog);
    glBindVertexArray(s.vao);
    glBindBuffer(GL_ARRAY_BUFFER, s.abuf);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s.tex0);
    glBindSampler(0, s.samp0);
    glActiveTexture(s.atex);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s.rfbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s.dfbo);
    glViewport(s.vp[0], s.vp[1], s.vp[2], s.vp[3]);
    glBlendFuncSeparate(s.bsrc, s.bdst, s.bsa, s.bda);
    glBlendEquationSeparate(s.beq, s.beqa);
    glPixelStorei(GL_UNPACK_ALIGNMENT, s.unp);
    glColorMask(s.cm[0], s.cm[1], s.cm[2], s.cm[3]);
    setEnabled(GL_BLEND, s.blend);
    setEnabled(GL_DEPTH_TEST, s.depth);
    setEnabled(GL_CULL_FACE, s.cull);
    setEnabled(GL_SCISSOR_TEST, s.scis);
    setEnabled(GL_STENCIL_TEST, s.sten);
    setEnabled(GL_RASTERIZER_DISCARD, s.rd);
    setEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE, s.a2c);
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
    const char *ver = (const char *)glGetString(GL_VERSION);
    if (n <= 3) LOGI("swap #%d size=%dx%d ver=%s", n, w, h, ver ? ver : "?");
    if (!ver || !strstr(ver, "OpenGL ES 3")) return;

    Res *r = getRes(ctx);
    if (!r) return;

    pollConfig();
    g_w = w; g_h = h;

    GLS st;
    while (glGetError() != GL_NO_ERROR) {}
    saveState(st);

    if (!r->ok && r->prog == 0 && r->uiProg == 0) {
        initRes(*r);
        LOGI("init resources ok=%d", (int)r->ok);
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
    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, 0);

    if (S.enabled > 0.5f) {
        glBindTexture(GL_TEXTURE_2D, r->tex);
        if (r->tw != w || r->th != h) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            r->tw = w; r->th = h;
        }
        while (glGetError() != GL_NO_ERROR) {}
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        GLenum err = glGetError();
        if (err == GL_NO_ERROR) {
            glUseProgram(r->prog);
            glUniform1i(r->uTex, 0);
            glUniform2f(r->uPx, 1.0f / w, 1.0f / h);
            glUniform1f(r->uSharpen, S.sharpen);
            glUniform1f(r->uContrast, S.contrast);
            glUniform1f(r->uSat, S.saturation);
            glUniform1f(r->uVib, S.vibrance);
            glUniform1f(r->uBright, S.brightness);
            glUniform1f(r->uVig, S.vignette);
            glUniform1f(r->uWarm, S.warm);
            glUniform1f(r->uReal, S.realistic);
            glUniform1f(r->uRealStr, S.realStr);
            glUniform1f(r->uDlss, S.dlss5);
            glUniform1f(r->uAA, S.aa);
            glBindVertexArray(r->vao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        } else if (!g_copyErrLogged) {
            g_copyErrLogged = 1;
            LOGE("glCopyTexSubImage2D failed err=0x%x (effect skipped)", err);
        }
    }

    // overlay: icon + menu
    if (S.icon > 0.5f || g_menu) {
        std::vector<float> verts;
        verts.reserve(6 * 8 * 800);
        UI u;
        u.v = &verts;
        u.W = (float)w; u.H = (float)h; u.sc = uiScale((float)h);
        buildUI(u);
        if (!verts.empty()) {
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

// ---------------------------------------------------------------- hooks
typedef EGLBoolean (*SwapFn)(EGLDisplay, EGLSurface);
typedef EGLBoolean (*SwapDamageFn)(EGLDisplay, EGLSurface, EGLint *, EGLint);
typedef void *(*GetProcFn)(const char *);

static SwapFn g_o_swap = nullptr;
static SwapDamageFn g_o_dmgK = nullptr, g_o_dmgE = nullptr;
static GetProcFn g_o_getproc = nullptr;

static EGLBoolean my_swap(EGLDisplay d, EGLSurface s) {
    doEffect(d, s);
    return g_o_swap ? g_o_swap(d, s) : eglSwapBuffers(d, s);
}
static EGLBoolean my_swap_dmgK(EGLDisplay d, EGLSurface s, EGLint *rects, EGLint n) {
    doEffect(d, s);
    if (g_o_dmgK) return g_o_dmgK(d, s, rects, n);
    return my_swap(d, s) ;
}
static EGLBoolean my_swap_dmgE(EGLDisplay d, EGLSurface s, EGLint *rects, EGLint n) {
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
    LOGI("installThread: cfg loaded (enabled=%.0f realistic=%.0f dlss5=%.0f)", S.enabled,
         S.realistic, S.dlss5);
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
    LOGI("JNI_OnLoad: libreshadenba v2 loaded");
    pthread_t t;
    pthread_create(&t, nullptr, installThread, nullptr);
    pthread_detach(t);
    return JNI_VERSION_1_6;
}
