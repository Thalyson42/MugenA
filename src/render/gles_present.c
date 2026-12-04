/*
 * GLES presentation of the software screen buffer (Android, P7 M7.1, D-052): uploads the RGB565 buffer as a texture and draws
 * it as one quad, centred with black bars. Replaces the 16 -> 32 bpp conversion and upload that sdl12-compat does in
 * SDL_UpdateRect (D-031), and does the letterbox the compat library cannot do for GLES (it parses GL_VERSION as "%d.%d" and
 * "OpenGL ES 3.2" fails, so its OpenGL logical scaling stays off).
 *
 * The GL entry points are looked up with SDL_GL_GetProcAddress and held in pointers of this file, NOT linked: libmugen.so
 * carries empty stubs for the desktop GL 1.1 names (mugen_gl_stubs.c, D-013) that would otherwise capture glClear & co.
 * Only GLSL ES 1.00 and ES 2.0 features are used, so it works on an ES 2.0 or an ES 3.x context (the SDL2 default on Android).
 * The window size comes from EGL (libEGL.so by dlopen); without it, from GL_VIEWPORT.
 */
#if defined(MUGEN_PLATFORM_ANDROID)

#define GL_GLES_PROTOTYPES 0
#include <GLES3/gl3.h>
#include <SDL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "render/gles_present.h"

#define GLES_FUNCS(X) \
    X(PFNGLGETSTRINGPROC, glGetString) \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv) \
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
    X(PFNGLISPROGRAMPROC, glIsProgram) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures) \
    X(PFNGLISTEXTUREPROC, glIsTexture) \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D) \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLVIEWPORTPROC, glViewport) \
    X(PFNGLCLEARCOLORPROC, glClearColor) \
    X(PFNGLCLEARPROC, glClear) \
    X(PFNGLDISABLEPROC, glDisable) \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays)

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

static GLuint s_program;
static GLuint s_texture;
static GLuint s_buffer;
static int s_texW, s_texH;
static int s_winW, s_winH;
static int s_frames;
static char s_error[256];
static char s_info[512];

static const char s_vs[] =
    "attribute vec2 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "  gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "  v_uv = a_uv;\n"
    "}\n";

static const char s_fs[] =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "void main() {\n"
    "  gl_FragColor = vec4(texture2D(u_tex, v_uv).rgb, 1.0);\n"
    "}\n";

/* A full-window quad as a triangle strip: x, y, u, v (v = 0 is the top row of the buffer). */
static const float s_quad[16] = {
    -1.0f, -1.0f, 0.0f, 1.0f,
     1.0f, -1.0f, 1.0f, 1.0f,
    -1.0f,  1.0f, 0.0f, 0.0f,
     1.0f,  1.0f, 1.0f, 0.0f,
};

static void SetError(const char *what, const char *detail)
{
    snprintf(s_error, sizeof(s_error), "%s%s%s", what, detail != NULL ? ": " : "", detail != NULL ? detail : "");
}

static int LoadFunctions(void)
{
#define GLES_LOAD(type, name) \
    p_##name = (type)SDL_GL_GetProcAddress(#name); \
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

/* The size in pixels of the window surface the current context draws to. */
static void QueryWindowSize(void)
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

static GLuint CompileShader(GLenum type, const char *source)
{
    GLuint shader = p_glCreateShader(type);
    GLint ok = 0;

    p_glShaderSource(shader, 1, &source, NULL);
    p_glCompileShader(shader);
    p_glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[200] = { 0 };

        p_glGetShaderInfoLog(shader, sizeof(log) - 1, NULL, log);
        SetError(type == GL_VERTEX_SHADER ? "vertex shader" : "fragment shader", log);
        p_glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static void ReleaseObjects(void)
{
    if (s_program != 0 && p_glIsProgram != NULL) {
        p_glDeleteProgram(s_program);
    }
    if (s_texture != 0 && p_glDeleteTextures != NULL) {
        p_glDeleteTextures(1, &s_texture);
    }
    if (s_buffer != 0 && p_glDeleteBuffers != NULL) {
        p_glDeleteBuffers(1, &s_buffer);
    }
    s_program = 0;
    s_texture = 0;
    s_buffer = 0;
    s_texW = s_texH = 0;
}

static int CreateObjects(void)
{
    GLuint vs, fs;
    GLint ok = 0;

    vs = CompileShader(GL_VERTEX_SHADER, s_vs);
    if (vs == 0) {
        return 0;
    }
    fs = CompileShader(GL_FRAGMENT_SHADER, s_fs);
    if (fs == 0) {
        p_glDeleteShader(vs);
        return 0;
    }
    s_program = p_glCreateProgram();
    p_glAttachShader(s_program, vs);
    p_glAttachShader(s_program, fs);
    p_glBindAttribLocation(s_program, 0, "a_pos");
    p_glBindAttribLocation(s_program, 1, "a_uv");
    p_glLinkProgram(s_program);
    p_glDeleteShader(vs);
    p_glDeleteShader(fs);
    p_glGetProgramiv(s_program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[200] = { 0 };

        p_glGetProgramInfoLog(s_program, sizeof(log) - 1, NULL, log);
        SetError("program link", log);
        ReleaseObjects();
        return 0;
    }
    p_glGenBuffers(1, &s_buffer);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_buffer);
    p_glBufferData(GL_ARRAY_BUFFER, sizeof(s_quad), s_quad, GL_STATIC_DRAW);
    p_glGenTextures(1, &s_texture);
    p_glBindTexture(GL_TEXTURE_2D, s_texture);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    s_texW = s_texH = 0;
    return 1;
}

int GlesPresent_Init(void)
{
    const char *version, *renderer, *glsl;

    s_error[0] = '\0';
    if (!LoadFunctions()) {
        return 0;
    }
    LoadEgl();
    ReleaseObjects();
    if (!CreateObjects()) {
        return 0;
    }
    QueryWindowSize();
    version = (const char *)p_glGetString(GL_VERSION);
    renderer = (const char *)p_glGetString(GL_RENDERER);
    glsl = (const char *)p_glGetString(GL_SHADING_LANGUAGE_VERSION);
    snprintf(s_info, sizeof(s_info), "GL_VERSION '%s' | GL_RENDERER '%s' | GLSL '%s' | window %dx%d (%s)",
             version != NULL ? version : "?", renderer != NULL ? renderer : "?", glsl != NULL ? glsl : "?", s_winW, s_winH,
             s_eglQuerySurface != NULL ? "EGL" : "GL_VIEWPORT");
    s_frames = 0;
    return 1;
}

void GlesPresent_Deinit(void)
{
    ReleaseObjects();
}

int GlesPresent_Frame(const void *pixels, int pitch, int w, int h)
{
    int x, y, vw, vh;

    if (p_glIsProgram == NULL || w <= 0 || h <= 0) {
        return 0;
    }
    if (!p_glIsProgram(s_program) || !p_glIsTexture(s_texture)) {
        /* the context was lost (or a new one made current): everything is made again */
        s_error[0] = '\0';
        s_program = 0;
        s_texture = 0;
        s_buffer = 0;
        if (!CreateObjects()) {
            return 0;
        }
        s_frames = 0;
    }
    if ((s_frames & 63) == 0) {
        QueryWindowSize();
    }
    s_frames++;

    p_glBindTexture(GL_TEXTURE_2D, s_texture);
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    if (w != s_texW || h != s_texH) {
        p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, NULL);
        s_texW = w;
        s_texH = h;
    }
    if (pixels != NULL) {
        if (pitch == w * 2) {
            p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pixels);
        } else {
            for (y = 0; y < h; y++) {
                p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y, w, 1, GL_RGB, GL_UNSIGNED_SHORT_5_6_5,
                                  (const unsigned char *)pixels + (size_t)y * (size_t)pitch);
            }
        }
    }

    /* the largest w x h that fits the window, centred */
    vw = s_winW;
    vh = (int)((long long)s_winW * h / w);
    if (vh > s_winH) {
        vh = s_winH;
        vw = (int)((long long)s_winH * w / h);
    }
    x = (s_winW - vw) / 2;
    y = (s_winH - vh) / 2;

    p_glDisable(GL_SCISSOR_TEST);
    p_glDisable(GL_DEPTH_TEST);
    p_glDisable(GL_BLEND);
    p_glViewport(0, 0, s_winW, s_winH);
    p_glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    p_glClear(GL_COLOR_BUFFER_BIT);
    p_glViewport(x, y, vw, vh);

    p_glUseProgram(s_program);
    p_glActiveTexture(GL_TEXTURE0);
    p_glUniform1i(p_glGetUniformLocation(s_program, "u_tex"), 0);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_buffer);
    p_glEnableVertexAttribArray(0);
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (const void *)0);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (const void *)(2 * sizeof(float)));
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    return 1;
}

const char *GlesPresent_Info(void)
{
    return s_info;
}

const char *GlesPresent_Error(void)
{
    return s_error;
}

#else
typedef int mugen_gles_present_empty_unit;
#endif /* MUGEN_PLATFORM_ANDROID */
