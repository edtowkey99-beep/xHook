// reshade_c.inc - bahagi 3 (GL resources, bloom, state). Huwag i-compile mag-isa.

#include "reshade_s.inc"
#include <string>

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

enum { U_TEX, U_BLOOMTEX, U_HIST, U_PX, U_SHARPEN, U_CONTRAST, U_SAT, U_VIB, U_BRIGHT, U_VIG,
       U_WARM, U_REAL, U_REALSTR, U_DLSS, U_AA, U_BLOOM, U_DOF, U_FOCUS, U_HAZE, U_MOTION,
       U_HASHIST, U_Q, U_REFL, U_SKIN, U_SKINSM, U_SWEAT, U_TECH, U_CURVE,
       U_GAMMA, U_LIFT, U_GAIN, U_BLACK, U_WHITE, U_FWARM, U_DEPTHF, NU };
static const char *UN[NU] = {"uTex", "uBloomTex", "uHist", "uPx", "uSharpen", "uContrast", "uSat",
    "uVib", "uBright", "uVig", "uWarm", "uReal", "uRealStr", "uDlss", "uAA", "uBloom", "uDof",
    "uFocus", "uHaze", "uMotion", "uHasHist", "uQ", "uRefl", "uSkin", "uSkinSm", "uSweat", "uTech",
    "uCurve", "uGamma", "uLift", "uGain", "uBlack", "uWhite", "uFWarm", "uDepthF"};

struct Res {
    EGLContext ctx = EGL_NO_CONTEXT;
    bool ok = false, hasHist = false, inited = false;
    GLuint sfbo = 0;   // FBO para sa blit ng maliit na kopya ng screen
    bool verDone = false, verOk = false;
    GLenum ifmt = GL_RGB8, fmt = GL_RGB, type = GL_UNSIGNED_BYTE;
    unsigned key = 0xFFFFFFFFu;
    GLuint prog = 0, pBright = 0, pBlur = 0, uiProg = 0;
    GLuint vao = 0, uiVao = 0, uiVbo = 0, tex = 0, hist = 0, font = 0;
    GLuint bt[2] = {0, 0}, fbo[2] = {0, 0};
    int tw = 0, th = 0, hw = 0, hh = 0, bw = 0, bh = 0;
    GLint loc[NU];
    GLint uScr = -1, uFont = -1, uStep = -1, uDir = -1;
};
static Res g_res[4];
static volatile int g_bloomBad = 0;

static void texParams(GLuint t, GLint filter) {
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static void initRes(Res &r) {
    r.pBright = makeProg(VS_FULL, FS_BRIGHT);
    r.pBlur = makeProg(VS_FULL, FS_BLUR);
    r.uiProg = makeProg(VS_UI, FS_UI);
    r.inited = true;
    if (!r.uiProg) { r.ok = false; return; }
    if (!r.pBright || !r.pBlur) g_bloomBad = 1;
    for (int i = 0; i < NU; i++) r.loc[i] = -1;
    r.uScr = glGetUniformLocation(r.uiProg, "uScr");
    r.uFont = glGetUniformLocation(r.uiProg, "uFont");
    if (r.pBright) r.uStep = glGetUniformLocation(r.pBright, "uStep");
    if (r.pBlur) r.uDir = glGetUniformLocation(r.pBlur, "uDir");

    glGenVertexArrays(1, &r.vao);
    glGenTextures(1, &r.tex);
    texParams(r.tex, GL_LINEAR);
    glGenTextures(1, &r.hist);
    texParams(r.hist, GL_LINEAR);
    glGenTextures(2, r.bt);
    texParams(r.bt[0], GL_LINEAR);
    texParams(r.bt[1], GL_LINEAR);
    glGenFramebuffers(2, r.fbo);
    glGenFramebuffers(1, &r.sfbo);

    // font atlas
    std::vector<unsigned char> a(ATLAS_W * ATLAS_H, 0);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) a[y * ATLAS_W + x] = 255;
    for (int g = 0; g < NGLYPH; g++)
        for (int row = 0; row < 7; row++)
            for (int c = 0; c < 5; c++)
                if (GL5[g][row] & (1 << (4 - c))) a[row * ATLAS_W + (g + 1) * 8 + c] = 255;
    glGenTextures(1, &r.font);
    texParams(r.font, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, a.data());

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

// bumuo ng shader na may mga effect lang na naka-on
static unsigned makeKey(int q, bool bloomOn, bool motionOn) {
    unsigned k = (unsigned)(q & 3);
    if (S.dof > 0.01f) k |= 1u << 2;
    bool skinOn = S.skin > 0.01f || S.skinSm > 0.01f || S.sweat > 0.01f || S.skinView > 0.5f;
    if (S.sharpen > 0.01f || S.dlss5 > 0.5f || S.fxaa > 0.5f || skinOn) k |= 1u << 3;
    if ((S.dlss5 > 0.5f || S.fxaa > 0.5f) && q >= 1) k |= 1u << 4;
    if (S.realistic > 0.5f) k |= 1u << 5;
    if (fabsf(S.warm) > 0.005f) k |= 1u << 6;
    if (S.haze > 0.01f) k |= 1u << 7;
    if (S.vignette > 0.005f) k |= 1u << 8;
    if (bloomOn) k |= 1u << 9;
    if (motionOn) k |= 1u << 10;
    if (S.refl > 0.01f) k |= 1u << 11;
    if (S.reflHigh > 0.5f && S.refl > 0.01f) k |= 1u << 15;
    if (S.floorWarm > 0.01f) k |= 1u << 16;
    if (S.depthField > 0.01f) k |= 1u << 17;
    if (skinOn) k |= 1u << 12;
    if (S.tech > 0.01f || S.curve > 0.01f || fabsf(S.gamma - 1.f) > 0.01f || fabsf(S.lift) > 0.002f ||
        fabsf(S.gain - 1.f) > 0.01f || S.black > 0.002f || S.white < 0.998f) k |= 1u << 13;
    if (S.skinView > 0.5f) k |= 1u << 14;
    return k;
}

static void buildVariant(Res &r, unsigned key) {
    int q = (int)(key & 3);
    std::string d;
    if (key & (1u << 2)) { d += "#define F_DOF\n#define TAPS "; d += (q == 0 ? "4" : (q == 1 ? "8" : "12")); d += "\n"; }
    if (key & (1u << 3)) { d += "#define F_NEIGH\n"; if (q == 0) d += "#define F_LOWNB\n"; }
    if (key & (1u << 4)) d += "#define F_DLSS\n";
    if (key & (1u << 5)) d += "#define F_REAL\n";
    if (key & (1u << 6)) d += "#define F_WARM\n";
    if (key & (1u << 7)) d += "#define F_HAZE\n";
    if (key & (1u << 8)) d += "#define F_VIG\n";
    if (key & (1u << 9)) d += "#define F_BLOOM\n";
    if (key & (1u << 10)) d += "#define F_MOTION\n";
    if (key & (1u << 11)) { d += "#define F_REFL\n#define STEPS "; d += ((key & (1u << 15)) ? "10" : "6"); d += "\n"; }
    if (key & (1u << 12)) d += "#define F_SKIN\n";
    if (key & (1u << 13)) d += "#define F_SWEET\n";
    if (key & (1u << 14)) d += "#define F_SKINVIEW\n";
    if (key & (1u << 16)) d += "#define F_FWARM\n";
    if (key & (1u << 17)) d += "#define F_DEPTHF\n";
    std::string src = std::string("#version 300 es\n") + d + FS_BODY;
    if (r.prog) glDeleteProgram(r.prog);
    r.prog = makeProg(VS_FULL, src.c_str());
    r.key = key;
    for (int i = 0; i < NU; i++) r.loc[i] = r.prog ? glGetUniformLocation(r.prog, UN[i]) : -1;
    LOGI("shader variant key=0x%x ok=%d", key, (int)(r.prog != 0));
}

static Res *getRes(EGLContext ctx) {
    for (int i = 0; i < 4; i++) if (g_res[i].ctx == ctx) return &g_res[i];
    for (int i = 0; i < 4; i++)
        if (g_res[i].ctx == EGL_NO_CONTEXT) { g_res[i].ctx = ctx; return &g_res[i]; }
    return nullptr;
}

// bloom: bright-pass + blur sa maliit na texture. quality: 0=1/8 walang blur, 1=1/4, 2=1/2 x2
static bool runBloom(Res *r, int w, int h, int q) {
    if (g_bloomBad) return false;
    int div = q == 0 ? 8 : (q == 1 ? 4 : 2);
    int bw = w / div, bh = h / div;
    if (bw < 1) bw = 1;
    if (bh < 1) bh = 1;
    if (r->bw != bw || r->bh != bh) {
        for (int k = 0; k < 2; k++) {
            glBindTexture(GL_TEXTURE_2D, r->bt[k]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glBindFramebuffer(GL_FRAMEBUFFER, r->fbo[k]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r->bt[k], 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                g_bloomBad = 1;
                LOGE("bloom framebuffer incomplete (bloom disabled)");
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                return false;
            }
        }
        r->bw = bw; r->bh = bh;
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->tex);
    glBindVertexArray(r->vao);
    glBindFramebuffer(GL_FRAMEBUFFER, r->fbo[0]);
    glViewport(0, 0, bw, bh);
    glUseProgram(r->pBright);
    glUniform2f(r->uStep, div * 0.5f / w, div * 0.5f / h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (q >= 1) {
        glUseProgram(r->pBlur);
        int it = q >= 2 ? 2 : 1;
        for (int k = 0; k < it; k++) {
            glBindFramebuffer(GL_FRAMEBUFFER, r->fbo[1]);
            glBindTexture(GL_TEXTURE_2D, r->bt[0]);
            glUniform2f(r->uDir, 1.5f / bw, 0.f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glBindFramebuffer(GL_FRAMEBUFFER, r->fbo[0]);
            glBindTexture(GL_TEXTURE_2D, r->bt[1]);
            glUniform2f(r->uDir, 0.f, 1.5f / bh);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glBindTexture(GL_TEXTURE_2D, r->tex);
    return true;
}

// ---------------------------------------------------------------- GL state save/restore
struct GLS {
    GLint prog, vao, abuf, rfbo, dfbo, atex, tex0, tex1, tex2, samp0, samp1, samp2, vp[4];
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
    glActiveTexture(GL_TEXTURE2);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex2);
    glGetIntegerv(GL_SAMPLER_BINDING, &s.samp2);
    glActiveTexture(GL_TEXTURE1);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex1);
    glGetIntegerv(GL_SAMPLER_BINDING, &s.samp1);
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
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, s.tex2);
    glBindSampler(2, s.samp2);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, s.tex1);
    glBindSampler(1, s.samp1);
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

#include "reshade_d.inc"
