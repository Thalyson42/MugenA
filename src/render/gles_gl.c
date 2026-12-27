/*
 * The GLES side of the Android GPU renderer (P7 M7.2/M7.3, D-052). See gles_gl.h.
 *
 * GL entry points come from SDL_GL_GetProcAddress and are held in pointers of this file: libmugen.so carries empty stubs
 * for the desktop GL 1.1 names (mugen_gl_stubs.c, D-013) that would capture linked calls. Only GLSL ES 1.00 and ES 2.0
 * features are used (R8 textures need ES 3.0, which the log of M7.1 showed: ES 3.2 on the Mali-G52).
 */
#if defined(MUGEN_PLATFORM_ANDROID)

#define GL_GLES_PROTOTYPES 0
#include <GLES3/gl3.h>
#include <SDL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "render/gles_gl.h"

#define GLES_FUNCS(X) \
    X(PFNGLGETSTRINGPROC, glGetString) \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv) \
    X(PFNGLGETERRORPROC, glGetError) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
    X(PFNGLDELETESHADERPROC, glDeleteShader) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM1FPROC, glUniform1f) \
    X(PFNGLUNIFORM3FPROC, glUniform3f) \
    X(PFNGLUNIFORM4FPROC, glUniform4f) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures) \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D) \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLVIEWPORTPROC, glViewport) \
    X(PFNGLSCISSORPROC, glScissor) \
    X(PFNGLCLEARCOLORPROC, glClearColor) \
    X(PFNGLCLEARPROC, glClear) \
    X(PFNGLENABLEPROC, glEnable) \
    X(PFNGLISENABLEDPROC, glIsEnabled) \
    X(PFNGLDISABLEPROC, glDisable) \
    X(PFNGLBLENDFUNCPROC, glBlendFunc) \
    X(PFNGLBLENDEQUATIONPROC, glBlendEquation) \
    X(PFNGLBLENDCOLORPROC, glBlendColor) \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) \
    X(PFNGLREADPIXELSPROC, glReadPixels) \
    X(PFNGLCOLORMASKPROC, glColorMask)

#define GLES_DECLARE(type, name) static type p_##name;
GLES_FUNCS(GLES_DECLARE)

#define EGL_DRAW_ENUM 0x3059
#define EGL_WIDTH_ENUM 0x3057
#define EGL_HEIGHT_ENUM 0x3056

typedef void *(*EglGetCurrentFn)(int);
typedef void *(*EglGetCurrentDisplayFn)(void);
typedef unsigned int (*EglQuerySurfaceFn)(void *, void *, int, int *);

static EglGetCurrentFn s_eglGetCurrentSurface;
static EglGetCurrentDisplayFn s_eglGetCurrentDisplay;
static EglQuerySurfaceFn s_eglQuerySurface;

typedef struct Prog {
    GLuint id;
    GLint tex, pal, mask, add, mul, invert, colorbal, srcmul, color, view, filter;
} Prog;

enum { PROG_INDEXED, PROG_RGBA, PROG_SOLID, PROG_COUNT };

static Prog s_prog[PROG_COUNT];
static GLuint s_vbo;
static GLuint s_fbo, s_msFbo, s_msColor;
static GLuint s_msTexture;
static int s_msWanted, s_msRequested, s_msW, s_msH, s_msValid, s_msActive;
static GLint s_msLimit;

void GlesGl_SetSamples(int samples) { s_msWanted = samples; }
static int s_ready;
static int s_maxTex = 64;
static char s_error[256];
static char s_info[512];

/* the current target */
static GLuint s_targetTex;      /* 0: the window */
static int s_targetW = 1, s_targetH = 1;
static int s_winW = 1, s_winH = 1;
static int s_vpX, s_vpY, s_vpW = 1, s_vpH = 1;
static int s_frames;
static GLuint s_curProg;
static int s_blendOn;

/* ---- shaders ---- */

static const char s_vs[] =
    "attribute vec2 a_pos;\n"
    "attribute vec3 a_tc;\n"
    "uniform vec4 u_view;\n"          /* x scale, x offset, y scale, y offset (to clip space) */
    "varying vec3 v_tc;\n"
    "void main() {\n"
    "  gl_Position = vec4(a_pos.x * u_view.x + u_view.y, a_pos.y * u_view.z + u_view.w, 0.0, 1.0);\n"
    "  v_tc = a_tc;\n"
    "}\n";

static const char s_fs_head[] =
    "precision highp float;\n"
    "varying vec3 v_tc;\n"
    "uniform sampler2D u_tex;\n"
    "uniform sampler2D u_pal;\n"
    "uniform float u_mask;\n"
    "uniform vec3 u_add;\n"
    "uniform vec3 u_mul;\n"
    "uniform float u_invert;\n"
    "uniform float u_colorbal;\n"
    "uniform float u_srcmul;\n"
    "uniform vec4 u_color;\n"
    "uniform vec3 u_filter;\n";

/* PalFX as the software path does it (PalFx_ApplyColor): desaturate, invert, add, multiply. */
static const char s_fs_sprite[] =
    "bool same(vec4 a, vec4 b) { return all(equal(a, b)); }\n"
    "vec4 pixel(vec2 p, vec2 size) { return texture2D(u_tex, (p + 0.5) / size); }\n"
    "vec4 corner(vec4 c, vec4 up, vec4 down, vec4 left, vec4 right, vec2 q) {\n"
    "    vec4 v = q.y < 1.0 ? up : down;\n"
    "    vec4 h = q.x < 1.0 ? left : right;\n"
    "    return !same(up, down) && !same(left, right) && same(v, h) ? h : c;\n"
    "}\n"
    "vec4 scale2(vec2 p, vec2 size) {\n"
    "    p = clamp(p, vec2(0.0), size * 2.0 - 1.0);\n"
    "    vec2 i = floor(p * 0.5);\n"
    "    return corner(pixel(i, size), pixel(i-vec2(0,1), size), pixel(i+vec2(0,1), size),\n"
    "                  pixel(i-vec2(1,0), size), pixel(i+vec2(1,0), size), mod(p, 2.0));\n"
    "}\n"
    "vec4 filtered(vec2 uv, vec3 setting) {\n"
    "    vec2 size = setting.xy;\n"
    "    if (setting.z < 2.0) return texture2D(u_tex, uv);\n"
    "    if (setting.z < 4.0) return scale2(floor(uv * size * 2.0), size);\n"
    "    vec2 p = floor(uv * size * 4.0);\n"
    "    vec2 i = floor(p * 0.5);\n"
    "    return corner(scale2(i, size), scale2(i-vec2(0,1), size), scale2(i+vec2(0,1), size),\n"
    "                  scale2(i-vec2(1,0), size), scale2(i+vec2(1,0), size), mod(p, 2.0));\n"
    "}\n"
    "void main() {\n"
    "  vec2 uv = v_tc.xy / v_tc.z;\n"
    "  vec4 c;\n"
    "#ifdef INDEXED\n"
    "  float idx = floor(texture2D(u_tex, uv).r * 255.0 + 0.5);\n"
    "  if (u_mask > 0.5 && idx < 0.5) discard;\n"
    "  c = vec4(texture2D(u_pal, vec2((idx + 0.5) / 256.0, 0.5)).rgb, 1.0);\n"
    "#else\n"
    "  c = filtered(uv, u_filter);\n"
    "  if (u_mask > 0.5 && c.a <= 0.0) discard;\n"
    "#endif\n"
    "  float grey = dot(c.rgb, vec3(5.0, 7.0, 4.0) / 16.0);\n"
    "  c.rgb = mix(vec3(grey), c.rgb, u_colorbal);\n"
    "  if (u_invert > 0.5) c.rgb = vec3(1.0) - c.rgb;\n"
    "  c.rgb = clamp(clamp(c.rgb + u_add, 0.0, 1.0) * u_mul, 0.0, 1.0);\n"
    "  c.rgb *= u_srcmul;\n"
    "  c.a *= u_srcmul;\n"
    "  gl_FragColor = c;\n"
    "}\n";

static const char s_fs_solid[] =
    "void main() {\n"
    "  gl_FragColor = u_color;\n"
    "}\n";

static void SetError(const char *what, const char *detail)
{
    snprintf(s_error, sizeof(s_error), "%s%s%s", what, detail != NULL ? ": " : "", detail != NULL ? detail : "");
}

/*
 * sdl12-compat answers SDL_GL_GetProcAddress("glBindFramebuffer") and ("glReadPixels") with its own shims for its logical
 * scaling, which call function pointers it never loaded here (a call to address 0: the crash of the first RenderMode = GLES
 * run). The GL entry points are taken from the system library instead, then from EGL.
 */
typedef void *(*EglGetProcFn)(const char *);

static void *s_glLib;
static EglGetProcFn s_eglGetProc;

static void *GetProc(const char *name)
{
    void *p = NULL;

    if (s_glLib != NULL) {
        p = dlsym(s_glLib, name);
    }
    if (p == NULL && s_eglGetProc != NULL) {
        p = s_eglGetProc(name);
    }
    if (p == NULL) {
        p = SDL_GL_GetProcAddress(name);
    }
    return p;
}

static int LoadFunctions(void)
{
    void *egl = dlopen("libEGL.so", RTLD_NOW);

    s_glLib = dlopen("libGLESv3.so", RTLD_NOW);
    if (egl != NULL) {
        s_eglGetProc = (EglGetProcFn)dlsym(egl, "eglGetProcAddress");
    }
#define GLES_LOAD(type, name) \
    p_##name = (type)GetProc(#name); \
    if (p_##name == NULL) { \
        SetError("missing GL entry point", #name); \
        return 0; \
    }
    GLES_FUNCS(GLES_LOAD)
    return 1;
}

static void LoadEgl(void)
{
    void *lib = dlopen("libEGL.so", RTLD_NOW);

    if (lib == NULL) {
        return;
    }
    s_eglGetCurrentSurface = (EglGetCurrentFn)dlsym(lib, "eglGetCurrentSurface");
    s_eglGetCurrentDisplay = (EglGetCurrentDisplayFn)dlsym(lib, "eglGetCurrentDisplay");
    s_eglQuerySurface = (EglQuerySurfaceFn)dlsym(lib, "eglQuerySurface");
}

static GLuint Compile(GLenum type, const char *s1, const char *s2, const char *s3)
{
    GLuint sh = p_glCreateShader(type);
    const char *parts[3];
    GLint ok = 0;
    int n = 0;

    if (s1 != NULL) {
        parts[n++] = s1;
    }
    if (s2 != NULL) {
        parts[n++] = s2;
    }
    if (s3 != NULL) {
        parts[n++] = s3;
    }
    p_glShaderSource(sh, n, parts, NULL);
    p_glCompileShader(sh);
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[200] = { 0 };

        p_glGetShaderInfoLog(sh, sizeof(log) - 1, NULL, log);
        SetError(type == GL_VERTEX_SHADER ? "vertex shader" : "fragment shader", log);
        p_glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static int MakeProgram(Prog *p, const char *define, const char *body)
{
    GLuint vs = Compile(GL_VERTEX_SHADER, s_vs, NULL, NULL);
    GLuint fs;
    GLint ok = 0;

    if (vs == 0) {
        return 0;
    }
    fs = Compile(GL_FRAGMENT_SHADER, define, s_fs_head, body);
    if (fs == 0) {
        p_glDeleteShader(vs);
        return 0;
    }
    p->id = p_glCreateProgram();
    p_glAttachShader(p->id, vs);
    p_glAttachShader(p->id, fs);
    p_glBindAttribLocation(p->id, 0, "a_pos");
    p_glBindAttribLocation(p->id, 1, "a_tc");
    p_glLinkProgram(p->id);
    p_glDeleteShader(vs);
    p_glDeleteShader(fs);
    p_glGetProgramiv(p->id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[200] = { 0 };

        p_glGetProgramInfoLog(p->id, sizeof(log) - 1, NULL, log);
        SetError("program link", log);
        p_glDeleteProgram(p->id);
        p->id = 0;
        return 0;
    }
    p->tex = p_glGetUniformLocation(p->id, "u_tex");
    p->pal = p_glGetUniformLocation(p->id, "u_pal");
    p->mask = p_glGetUniformLocation(p->id, "u_mask");
    p->add = p_glGetUniformLocation(p->id, "u_add");
    p->mul = p_glGetUniformLocation(p->id, "u_mul");
    p->invert = p_glGetUniformLocation(p->id, "u_invert");
    p->colorbal = p_glGetUniformLocation(p->id, "u_colorbal");
    p->srcmul = p_glGetUniformLocation(p->id, "u_srcmul");
    p->color = p_glGetUniformLocation(p->id, "u_color");
    p->filter = p_glGetUniformLocation(p->id, "u_filter");
    p->view = p_glGetUniformLocation(p->id, "u_view");
    return 1;
}

static void UseProgram(const Prog *p)
{
    if (s_curProg != p->id) {
        p_glUseProgram(p->id);
        s_curProg = p->id;
    }
}

static void SetBlendOn(int on)
{
    if (on != s_blendOn) {
        if (on) {
            p_glEnable(GL_BLEND);
        } else {
            p_glDisable(GL_BLEND);
        }
        s_blendOn = on;
    }
}

/* ---- init ---- */

void GlesGl_RefreshWindowSize(void)
{
    int w = 0, h = 0;

    if (s_eglGetCurrentSurface != NULL && s_eglGetCurrentDisplay != NULL && s_eglQuerySurface != NULL) {
        void *dpy = s_eglGetCurrentDisplay();
        void *surf = s_eglGetCurrentSurface(EGL_DRAW_ENUM);

        if (dpy != NULL && surf != NULL) {
            if (!s_eglQuerySurface(dpy, surf, EGL_WIDTH_ENUM, &w) || !s_eglQuerySurface(dpy, surf, EGL_HEIGHT_ENUM, &h)) {
                w = h = 0;
            }
        }
    }
    if (w <= 0 || h <= 0) {
        GLint vp[4] = { 0, 0, 0, 0 };

        p_glGetIntegerv(GL_VIEWPORT, vp);
        w = vp[2];
        h = vp[3];
    }
    if (w > 0 && h > 0) {
        s_winW = w;
        s_winH = h;
    }
}

int GlesGl_Init(void)
{
    const char *version, *renderer, *glsl;
    GLint v = 0;

    s_error[0] = '\0';
    s_ready = 0;
    s_curProg = 0;
    s_blendOn = 0;
    memset(s_prog, 0, sizeof(s_prog));
    if (!LoadFunctions()) {
        return 0;
    }
    LoadEgl();
    if (!MakeProgram(&s_prog[PROG_INDEXED], "#define INDEXED\n", s_fs_sprite) ||
        !MakeProgram(&s_prog[PROG_RGBA], "\n", s_fs_sprite) ||
        !MakeProgram(&s_prog[PROG_SOLID], "\n", s_fs_solid)) {
        return 0;
    }
    p_glGenBuffers(1, &s_vbo);
    p_glGenFramebuffers(1, &s_fbo);
    p_glGetIntegerv(GL_MAX_SAMPLES, &s_msLimit);
    s_msWanted = s_msRequested = s_msValid = s_msActive = 0;
    s_msTexture = 0;
    p_glGetIntegerv(GL_MAX_TEXTURE_SIZE, &v);
    if (v > 0) {
        s_maxTex = v;
    }
    GlesGl_RefreshWindowSize();
    version = (const char *)p_glGetString(GL_VERSION);
    renderer = (const char *)p_glGetString(GL_RENDERER);
    glsl = (const char *)p_glGetString(GL_SHADING_LANGUAGE_VERSION);
    snprintf(s_info, sizeof(s_info), "GL_VERSION '%s' | GL_RENDERER '%s' | GLSL '%s' | window %dx%d | max texture %d",
             version != NULL ? version : "?", renderer != NULL ? renderer : "?", glsl != NULL ? glsl : "?", s_winW, s_winH,
             s_maxTex);
    p_glDisable(GL_DEPTH_TEST);
    p_glDisable(GL_CULL_FACE);
    p_glDisable(GL_DITHER);
    s_frames = 0;
    s_ready = 1;
    return 1;
}

void GlesGl_Deinit(void)
{
    int i;

    if (!s_ready) {
        return;
    }
    for (i = 0; i < PROG_COUNT; i++) {
        if (s_prog[i].id != 0) {
            p_glDeleteProgram(s_prog[i].id);
        }
    }
    memset(s_prog, 0, sizeof(s_prog));
    if (s_vbo != 0) {
        p_glDeleteBuffers(1, &s_vbo);
    }
    if (s_fbo != 0) {
        p_glDeleteFramebuffers(1, &s_fbo);
    }
    if (s_msColor) p_glDeleteRenderbuffers(1, &s_msColor);
    if (s_msFbo) p_glDeleteFramebuffers(1, &s_msFbo);
    s_msFbo = s_msColor = 0;
    s_vbo = s_fbo = 0;
    s_ready = 0;
}

const char *GlesGl_Info(void)
{
    return s_info;
}

const char *GlesGl_Error(void)
{
    return s_error;
}

int GlesGl_MaxTextureSize(void)
{
    return s_maxTex;
}

/* ---- textures ---- */

unsigned int GlesGl_TexNew(void)
{
    GLuint id = 0;

    p_glGenTextures(1, &id);
    return id;
}

void GlesGl_TexDelete(unsigned int id)
{
    if (id != 0) {
        if (id == s_msTexture) {
            if (s_msColor) p_glDeleteRenderbuffers(1, &s_msColor);
            if (s_msFbo) p_glDeleteFramebuffers(1, &s_msFbo);
            s_msFbo = s_msColor = s_msTexture = 0;
            s_msActive = 0;
        }
        GLuint t = id;

        p_glDeleteTextures(1, &t);
    }
}

static void TexParams(int linear)
{
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

int GlesGl_TexImage(unsigned int id, int kind, int w, int h, const void *pixels)
{
    GLenum internal, format;
    GLint align;

    while (p_glGetError() != GL_NO_ERROR) {
    }
    switch (kind) {
    case GLES_TEX_INDEX8:
        internal = GL_R8;
        format = GL_RED;
        align = 1;
        break;
    case GLES_TEX_RGB24:
        internal = GL_RGB8;
        format = GL_RGB;
        align = 1;
        break;
    default:
        internal = GL_RGBA8;
        format = GL_RGBA;
        align = 4;
        break;
    }
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, id);
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    TexParams(0);
    p_glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internal, w, h, 0, format, GL_UNSIGNED_BYTE, pixels);
    return p_glGetError() == GL_NO_ERROR;
}

int GlesGl_PaletteImage(unsigned int id, const void *rgba256)
{
    return GlesGl_TexImage(id, GLES_TEX_RGBA32, 256, 1, rgba256);
}

/* ---- target and view ---- */

static void ApplyView(void)
{
    /* the clip space transform of the current target: window y runs down, a texture target is stored top row first */
    if (s_targetTex == 0) {
        int vw = s_winW, vh = s_winH;
        long long fit;

        /* the largest target-aspect rectangle that fits the window, centred */
        fit = (long long)s_winW * s_targetH / s_targetW;
        if (fit > s_winH) {
            vw = (int)((long long)s_winH * s_targetW / s_targetH);
            vh = s_winH;
        } else {
            vh = (int)fit;
        }
        s_vpX = (s_winW - vw) / 2;
        s_vpY = (s_winH - vh) / 2;
        s_vpW = vw;
        s_vpH = vh;
    } else {
        s_vpX = 0;
        s_vpY = 0;
        s_vpW = s_targetW;
        s_vpH = s_targetH;
    }
    p_glViewport(s_vpX, s_vpY, s_vpW, s_vpH);
}

/* Keep the multisample color buffer across temporary target switches and resolve before sampling. */
static void ResolveSamples(void)
{
    GLboolean scissor = p_glIsEnabled(GL_SCISSOR_TEST);
    p_glDisable(GL_SCISSOR_TEST);
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, s_msFbo);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo);
    p_glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_msTexture, 0);
    p_glBlitFramebuffer(0, 0, s_msW, s_msH, 0, 0, s_msW, s_msH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (scissor) p_glEnable(GL_SCISSOR_TEST);
}

static int BindSamples(GLuint tex, int w, int h)
{
    int samples = s_msWanted < s_msLimit ? s_msWanted : s_msLimit;
    if (tex != s_msTexture || w != s_msW || h != s_msH || samples != s_msRequested) {
        s_msTexture = tex;
        s_msW = w;
        s_msH = h;
        s_msRequested = samples;
        s_msValid = 0;
        if (!s_msFbo) p_glGenFramebuffers(1, &s_msFbo);
        if (!s_msColor) p_glGenRenderbuffers(1, &s_msColor);
        if (!s_msColor || !s_msFbo) return 0;
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_msFbo);
        p_glBindRenderbuffer(GL_RENDERBUFFER, s_msColor);
        for (int count = samples; count >= 2; count /= 2) {
            while (p_glGetError() != GL_NO_ERROR) {}
            p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, count, GL_RGBA8, w, h);
            if (p_glGetError() != GL_NO_ERROR) continue;
            p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_msColor);
            if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
                s_msValid = 1;
                break;
            }
        }
    }
    if (s_msValid) p_glBindFramebuffer(GL_FRAMEBUFFER, s_msFbo);
    return s_msValid;
}

void GlesGl_SetTarget(unsigned int tex, int w, int h)
{
    int samples = s_msWanted < s_msLimit ? s_msWanted : s_msLimit;
    if (s_msActive && (tex != s_msTexture || w != s_msW || h != s_msH || samples != s_msRequested))
        ResolveSamples();
    s_msActive = 0;
    if (s_msWanted == 0 && s_msColor && tex == s_msTexture) {
        p_glDeleteRenderbuffers(1, &s_msColor);
        p_glDeleteFramebuffers(1, &s_msFbo);
        s_msColor = s_msFbo = s_msTexture = 0;
    }
    s_targetTex = tex;
    s_targetW = w > 0 ? w : 1;
    s_targetH = h > 0 ? h : 1;
    if (tex == 0) {
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if ((s_frames++ & 7) == 0) {   /* the window can rotate right after the start */
            GlesGl_RefreshWindowSize();
        }
    } else if (s_msWanted >= 2 && s_msLimit >= 2 && BindSamples(tex, s_targetW, s_targetH)) {
        s_msActive = 1;
    } else {
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            SetError("framebuffer incomplete", NULL);
        }
    }
    ApplyView();
    p_glDisable(GL_SCISSOR_TEST);
}

void GlesGl_Scissor(int x1, int y1, int x2, int y2, int whole_target)
{
    float sx, sy;
    int px, py, pw, ph;

    if (whole_target) {
        p_glDisable(GL_SCISSOR_TEST);
        return;
    }
    sx = (float)s_vpW / (float)s_targetW;
    sy = (float)s_vpH / (float)s_targetH;
    px = s_vpX + (int)(x1 * sx);
    pw = (int)((x2 - x1) * sx + 0.5f);
    ph = (int)((y2 - y1) * sy + 0.5f);
    if (s_targetTex == 0) {
        py = s_vpY + (int)((s_targetH - y2) * sy);       /* window y runs down */
    } else {
        py = s_vpY + (int)(y1 * sy);
    }
    if (pw < 0) {
        pw = 0;
    }
    if (ph < 0) {
        ph = 0;
    }
    p_glEnable(GL_SCISSOR_TEST);
    p_glScissor(px, py, pw, ph);
}

void GlesGl_Clear(float r, float g, float b)
{
    p_glDisable(GL_SCISSOR_TEST);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    p_glClearColor(r, g, b, 0.0f);       /* alpha 0 as the desktop renderer: a cleared buffer is transparent when drawn */
    p_glClear(GL_COLOR_BUFFER_BIT);
}

void GlesGl_ClearWindow(void)
{
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glDisable(GL_SCISSOR_TEST);
    p_glViewport(0, 0, s_winW, s_winH);
    p_glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    p_glClear(GL_COLOR_BUFFER_BIT);
    ApplyView();
}

static void SetView(const Prog *p)
{
    /* x: 0..w -> -1..1; y: window 0..h -> 1..-1, texture target 0..h -> -1..1 */
    float xs = 2.0f / (float)s_targetW;
    float ys = 2.0f / (float)s_targetH;

    if (s_targetTex == 0) {
        p_glUniform4f(p->view, xs, -1.0f, -ys, 1.0f);
    } else {
        p_glUniform4f(p->view, xs, -1.0f, ys, -1.0f);
    }
}

/* ---- drawing ---- */

static void StreamVertices(const float *data, int floats, int stride_floats)
{
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(floats * sizeof(float)), data, GL_STREAM_DRAW);
    p_glEnableVertexAttribArray(0);
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride_floats * (GLsizei)sizeof(float), (const void *)0);
    p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride_floats * (GLsizei)sizeof(float),
                            (const void *)(2 * sizeof(float)));
}

void GlesGl_DrawSprite(const GlesSprite *s)
{
    const Prog *p = &s_prog[s->pal != 0 ? PROG_INDEXED : PROG_RGBA];
    float data[4 * 5];
    int i;

    UseProgram(p);
    SetView(p);
    p_glUniform1i(p->tex, 0);
    p_glUniform1i(p->pal, 1);
    p_glUniform1f(p->mask, s->mask ? 1.0f : 0.0f);
    p_glUniform3f(p->add, s->add[0], s->add[1], s->add[2]);
    p_glUniform3f(p->mul, s->mul[0], s->mul[1], s->mul[2]);
    p_glUniform1f(p->invert, s->invert ? 1.0f : 0.0f);
    p_glUniform1f(p->colorbal, s->colorbal);
    p_glUniform1f(p->srcmul, s->srcmul);
    p_glUniform3f(p->filter, s->source_w, s->source_h, s->pixel_filter);

    p_glActiveTexture(GL_TEXTURE1);
    if (s->pal != 0) {
        p_glBindTexture(GL_TEXTURE_2D, s->pal);
    }
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, s->tex);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, s->repeat_s ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s->linear ? GL_LINEAR : GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s->linear ? GL_LINEAR : GL_NEAREST);

    switch (s->blend) {
    case GLES_BLEND_MASK:
    case GLES_BLEND_ALPHA:
        SetBlendOn(1);
        p_glBlendEquation(GL_FUNC_ADD);
        p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case GLES_BLEND_CONST:
    case GLES_BLEND_CONST_SUB:
        SetBlendOn(1);
        p_glBlendColor(1.0f, 1.0f, 1.0f, s->blend_dst);
        p_glBlendFunc(GL_ONE, GL_CONSTANT_ALPHA);
        p_glBlendEquation(s->blend == GLES_BLEND_CONST ? GL_FUNC_ADD : GL_FUNC_REVERSE_SUBTRACT);
        break;
    default:
        SetBlendOn(0);
        break;
    }

    for (i = 0; i < 4; i++) {
        data[i * 5 + 0] = s->v[i * 2];
        data[i * 5 + 1] = s->v[i * 2 + 1];
        data[i * 5 + 2] = s->tc[i * 3];
        data[i * 5 + 3] = s->tc[i * 3 + 1];
        data[i * 5 + 4] = s->tc[i * 3 + 2];
    }
    StreamVertices(data, 20, 5);
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void GlesGl_Blit(unsigned int tex, float x, float y, float w, float h, int source_w, int source_h, int filter)
{
    GlesSprite s;

    memset(&s, 0, sizeof(s));
    s.tex = tex;
    s.pixel_filter = filter;
    s.source_w = source_w;
    s.source_h = source_h;
    s.v[0] = x;     s.v[1] = y;
    s.v[2] = x + w; s.v[3] = y;
    s.v[4] = x;     s.v[5] = y + h;
    s.v[6] = x + w; s.v[7] = y + h;
    s.tc[0] = 0.0f; s.tc[1] = 0.0f; s.tc[2] = 1.0f;
    s.tc[3] = 1.0f; s.tc[4] = 0.0f; s.tc[5] = 1.0f;
    s.tc[6] = 0.0f; s.tc[7] = 1.0f; s.tc[8] = 1.0f;
    s.tc[9] = 1.0f; s.tc[10] = 1.0f; s.tc[11] = 1.0f;
    s.mul[0] = s.mul[1] = s.mul[2] = 1.0f;
    s.colorbal = 1.0f;
    s.srcmul = 1.0f;
    s.blend = GLES_BLEND_NONE;
    p_glDisable(GL_SCISSOR_TEST);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);     /* the window keeps alpha 1 */
    GlesGl_DrawSprite(&s);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void GlesGl_DrawSolid(int prim, const float *xy, int n, float r, float g, float b, int kind, float src, float dst)
{
    const Prog *p = &s_prog[PROG_SOLID];
    float data[8 * 5];
    GLenum mode;
    int i;

    if (n > 8) {
        n = 8;
    }
    UseProgram(p);
    SetView(p);
    p_glUniform4f(p->color, r, g, b, 1.0f);
    SetBlendOn(1);
    if (kind == GLES_SOLID_INVERT) {
        p_glBlendEquation(GL_FUNC_ADD);
        p_glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ZERO);
    } else {
        p_glBlendColor(src, src, src, dst);
        p_glBlendFunc(GL_CONSTANT_COLOR, GL_CONSTANT_ALPHA);
        p_glBlendEquation(kind == GLES_SOLID_CONST_SUB ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
    }
    for (i = 0; i < n; i++) {
        data[i * 5 + 0] = xy[i * 2];
        data[i * 5 + 1] = xy[i * 2 + 1];
        data[i * 5 + 2] = 0.0f;
        data[i * 5 + 3] = 0.0f;
        data[i * 5 + 4] = 1.0f;
    }
    StreamVertices(data, n * 5, 5);
    switch (prim) {
    case GLES_PRIM_LINES:
        mode = GL_LINES;
        break;
    case GLES_PRIM_LINE_LOOP:
        mode = GL_LINE_LOOP;
        break;
    default:
        mode = GL_TRIANGLE_STRIP;
        break;
    }
    p_glDrawArrays(mode, 0, n);
}

int GlesGl_ReadTarget(int w, int h, unsigned char *out)
{
    if (s_targetTex == 0) {
        return 0;
    }
    p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
    if (s_msActive) {
        ResolveSamples();
        p_glBindFramebuffer(GL_READ_FRAMEBUFFER, s_fbo);
    }
    p_glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out);
    if (s_msActive) p_glBindFramebuffer(GL_FRAMEBUFFER, s_msFbo);
    return p_glGetError() == GL_NO_ERROR;
}

const GlesGpuApi g_glesGpuApi = {
    GlesGl_Init, GlesGl_Deinit, GlesGl_Info, GlesGl_Error, GlesGl_MaxTextureSize, GlesGl_TexNew, GlesGl_TexDelete,
    GlesGl_TexImage, GlesGl_PaletteImage, GlesGl_SetTarget, GlesGl_Scissor, GlesGl_Clear, GlesGl_ClearWindow,
    GlesGl_RefreshWindowSize, GlesGl_DrawSprite, GlesGl_DrawSolid, GlesGl_Blit, GlesGl_ReadTarget, NULL, GlesGl_SetSamples
};

#else
typedef int mugen_gles_gl_empty_unit;
#endif /* MUGEN_PLATFORM_ANDROID */
