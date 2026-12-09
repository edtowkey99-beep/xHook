// reshade_c.inc - bahagi 3 (shaders, GL resources, bloom). Huwag i-compile mag-isa.

static const char *VS_FULL =
    "#version 300 es\n"
    "out vec2 vUV;\n"
    "void main(){ vec2 p=vec2(float((gl_VertexID<<1)&2), float(gl_VertexID&2));\n"
    " vUV=p; gl_Position=vec4(p*2.-1.,0.,1.); }\n";

// ang main shader ay binubuo ayon sa mga effect na naka-on (F_* defines)
static const char *FS_BODY =
    "precision highp float;\n"
    "uniform sampler2D uTex,uBloomTex,uHist;\n"
    "uniform vec2 uPx;\n"
    "uniform float uSharpen,uContrast,uSat,uVib,uBright,uVig,uWarm,uRealStr,uAA;\n"
    "uniform float uBloom,uDof,uFocus,uHaze,uMotion,uHasHist,uRefl;\n"
    "in vec2 vUV; out vec4 o;\n"
    "const vec2 P[12]=vec2[12](vec2(1.,0.),vec2(-1.,0.),vec2(0.,1.),vec2(0.,-1.),\n"
    " vec2(.7,.7),vec2(-.7,.7),vec2(.7,-.7),vec2(-.7,-.7),vec2(.4,.9),vec2(-.4,-.9),\n"
    " vec2(.9,-.4),vec2(-.9,.4));\n"
    "float luma(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}\n"
    "vec3 aces(vec3 x){return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.,1.);}\n"
    "float floorMask(vec3 c){ float l=luma(c); float cr=(c.r-l)*.713, cb=(c.b-l)*.564;\n"
    " return smoothstep(.40,.55,l)*smoothstep(.02,.06,cr)*(1.-smoothstep(-.03,-.005,cb)); }\n"
    "void main(){\n"
    " vec3 c0=texture(uTex,vUV).rgb;\n"
    " vec3 c=c0;\n"
    " float coc=0.;\n"
    "#ifdef F_DOF\n"
    " coc=uDof*smoothstep(0.,.55,abs(vUV.y-uFocus));\n"
    " vec3 acc=c0; float rad=coc*9.;\n"
    " for(int k=0;k<TAPS;k++) acc+=texture(uTex,vUV+P[k]*uPx*rad).rgb;\n"
    " c=acc/float(TAPS+1);\n"
    "#endif\n"
    "#ifdef F_NEIGH\n"
    " float amt=uSharpen;\n"
    "#ifdef F_LOWNB\n"
    " vec3 nb=(texture(uTex,vUV+uPx*.5).rgb+texture(uTex,vUV-uPx*.5).rgb)*.5;\n"
    "#else\n"
    " vec3 n=texture(uTex,vUV+vec2(0.,uPx.y)).rgb;\n"
    " vec3 s=texture(uTex,vUV-vec2(0.,uPx.y)).rgb;\n"
    " vec3 e=texture(uTex,vUV+vec2(uPx.x,0.)).rgb;\n"
    " vec3 w=texture(uTex,vUV-vec2(uPx.x,0.)).rgb;\n"
    " vec3 nb=(n+s+e+w)*.25;\n"
    "#ifdef F_DLSS\n"
    " float edge=abs(luma(n)-luma(s))+abs(luma(e)-luma(w));\n"
    " vec3 bl=(c0*2.+n+s+e+w)/6.;\n"
    " c=mix(c,bl,smoothstep(.08,.35,edge)*uAA*.6);\n"
    " amt=uSharpen*1.3*(1.-smoothstep(.25,.7,edge));\n"
    "#endif\n"
    "#endif\n"
    " c+=(c0-nb)*amt*(1.-clamp(coc*2.,0.,1.));\n"
    "#endif\n"
    "#ifdef F_BLOOM\n"
    " c+=texture(uBloomTex,vUV).rgb*uBloom*1.5;\n"
    "#endif\n"
    "#ifdef F_REFL\n"
    " float fm=floorMask(c0)*(1.-smoothstep(.45,.85,vUV.y));\n"
    " if(fm>.02){\n"
    "  float lb=luma(c0);\n"
    "  for(int k=1;k<=STEPS;k++){\n"
    "   float dy=float(k)*(.18/float(STEPS));\n"
    "   vec3 sp=texture(uTex,vec2(vUV.x,vUV.y+dy)).rgb;\n"
    "   if(abs(luma(sp)-lb)>.2||length(sp-c0)>.35){\n"
    "    vec2 ru=vec2(vUV.x,vUV.y+2.*dy);\n"
    "    vec3 rc=(texture(uTex,ru).rgb*2.+texture(uTex,ru+vec2(uPx.x*3.,0.)).rgb+texture(uTex,ru-vec2(uPx.x*3.,0.)).rgb)*.25;\n"
    "    float fade=1.-float(k)/float(STEPS+1);\n"
    "    c=mix(c,rc*.9+c0*.1,uRefl*fm*fade*.5);\n"
    "    break;\n"
    "   }\n"
    "  }\n"
    " }\n"
    "#endif\n"
    "#ifdef F_REAL\n"
    " float rs=clamp(uRealStr,0.,1.);\n"
    " c=mix(c,aces(c*1.1),.6*rs);\n"
    " float l0=luma(c);\n"
    " c+=(vec3(-.02,.01,.03)*(1.-l0)+vec3(.03,.01,-.02)*l0)*rs;\n"
    "#endif\n"
    "#ifdef F_WARM\n"
    " c.r*=1.+.10*uWarm; c.g*=1.+.02*uWarm; c.b*=1.-.12*uWarm;\n"
    "#endif\n"
    " c=(c-.5)*uContrast+.5+uBright;\n"
    " float l=luma(c);\n"
    " c=mix(vec3(l),c,uSat);\n"
    " float mx=max(c.r,max(c.g,c.b)), mn=min(c.r,min(c.g,c.b));\n"
    " c=mix(vec3(l),c,1.+uVib*(1.-(mx-mn)));\n"
    "#ifdef F_HAZE\n"
    " float d=.25+.75*smoothstep(.3,1.,vUV.y);\n"
    " c=mix(c,vec3(.66,.70,.78),uHaze*d*.55);\n"
    "#endif\n"
    "#ifdef F_VIG\n"
    " float dv=length(vUV-.5)*1.4142;\n"
    " c*=1.-uVig*smoothstep(.35,1.,dv);\n"
    "#endif\n"
    " c=clamp(c,0.,1.);\n"
    "#ifdef F_MOTION\n"
    " if(uHasHist>.5) c=mix(c,texture(uHist,vUV).rgb,uMotion*.6);\n"
    "#endif\n"
    " o=vec4(c,1.);\n"
    "}\n";

static const char *FS_BRIGHT =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D uTex; uniform vec2 uStep; in vec2 vUV; out vec4 o;\n"
    "void main(){\n"
    " vec3 c=texture(uTex,vUV+uStep).rgb+texture(uTex,vUV-uStep).rgb\n"
    "  +texture(uTex,vUV+vec2(uStep.x,-uStep.y)).rgb+texture(uTex,vUV+vec2(-uStep.x,uStep.y)).rgb;\n"
    " c*=.25;\n"
    " float l=max(c.r,max(c.g,c.b));\n"
    " float k=max(l-.6,0.)/max(l,.001);\n"
    " o=vec4(c*k*1.6,1.);\n"
    "}\n";

static const char *FS_BLUR =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform sampler2D uTex; uniform vec2 uDir; in vec2 vUV; out vec4 o;\n"
    "void main(){\n"
    " vec3 c=texture(uTex,vUV).rgb*.227027;\n"
    " c+=(texture(uTex,vUV+uDir).rgb+texture(uTex,vUV-uDir).rgb)*.1945946;\n"
    " c+=(texture(uTex,vUV+2.*uDir).rgb+texture(uTex,vUV-2.*uDir).rgb)*.1216216;\n"
    " c+=(texture(uTex,vUV+3.*uDir).rgb+texture(uTex,vUV-3.*uDir).rgb)*.054054;\n"
    " c+=(texture(uTex,vUV+4.*uDir).rgb+texture(uTex,vUV-4.*uDir).rgb)*.016216;\n"
    " o=vec4(c,1.);\n"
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
       U_HASHIST, U_Q, U_REFL, NU };
static const char *UN[NU] = {"uTex", "uBloomTex", "uHist", "uPx", "uSharpen", "uContrast", "uSat",
    "uVib", "uBright", "uVig", "uWarm", "uReal", "uRealStr", "uDlss", "uAA", "uBloom", "uDof",
    "uFocus", "uHaze", "uMotion", "uHasHist", "uQ", "uRefl"};

struct Res {
    EGLContext ctx = EGL_NO_CONTEXT;
    bool ok = false, hasHist = false, inited = false;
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
    if (S.sharpen > 0.01f || S.dlss5 > 0.5f) k |= 1u << 3;
    if (S.dlss5 > 0.5f && q >= 1) k |= 1u << 4;
    if (S.realistic > 0.5f) k |= 1u << 5;
    if (fabsf(S.warm) > 0.005f) k |= 1u << 6;
    if (S.haze > 0.01f) k |= 1u << 7;
    if (S.vignette > 0.005f) k |= 1u << 8;
    if (bloomOn) k |= 1u << 9;
    if (motionOn) k |= 1u << 10;
    if (S.refl > 0.01f) k |= 1u << 11;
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
    if (key & (1u << 11)) { d += "#define F_REFL\n#define STEPS "; d += (q == 0 ? "6" : (q == 1 ? "10" : "16")); d += "\n"; }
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
