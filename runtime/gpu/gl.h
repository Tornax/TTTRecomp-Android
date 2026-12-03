#pragma once

// OpenGL 3.3 core context and pointer loading. Everything comes from opengl32.dll at run
// time, so neither -lopengl32 nor system headers are needed.
// One translation unit defines TTT_GL_IMPL before including this file.

#include "platform.h"
#if TTT_HAS_GL
#ifdef _WIN32
#include <windows.h>
typedef HWND TttGlWindow;
#else
#include <SDL.h>
#include <dlfcn.h>
typedef SDL_Window* TttGlWindow;
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <map>
#include "perf.h"
#include <string>

#ifndef GL_VERSION_1_1
typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLubyte;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef void GLvoid;
#endif
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
typedef int64_t GLint64;
typedef uint64_t GLuint64;
typedef struct __GLsync* GLsync;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_LESS 0x0201
#define GL_LEQUAL 0x0203
#define GL_ALWAYS 0x0207
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_STENCIL_TEST 0x0B90
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_VIEWPORT 0x0BA2
#define GL_DEPTH_WRITEMASK 0x0B72
#define GL_COLOR_WRITEMASK 0x0C23
#define GL_STENCIL_WRITEMASK 0x0B98
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_TEXTURE_2D 0x0DE1
#define GL_BYTE 0x1400
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_INT 0x1405
#define GL_FLOAT 0x1406
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_DEPTH_COMPONENT 0x1902
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_NEAREST 0x2600
#define GL_NONE 0
#define GL_LINEAR 0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_REPEAT 0x2901
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_STENCIL_BUFFER_BIT 0x00000400
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_BGRA 0x80E1
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_FUNC_ADD 0x8006
#define GL_MIN 0x8007
#define GL_MAX 0x8008
#define GL_FUNC_SUBTRACT 0x800A
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_DEPTH_STENCIL 0x84F9
#define GL_TEXTURE_2D_MULTISAMPLE 0x9100
#define GL_UNSIGNED_INT_24_8 0x84FA
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9

#define GL_NEVER 0x0200
#define GL_EQUAL 0x0202
#define GL_DEPTH_FUNC 0x0B74
#define GL_GREATER 0x0204
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_NOTEQUAL 0x0205
#define GL_GEQUAL 0x0206
#define GL_SRC_COLOR 0x0300
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_DST_ALPHA 0x0304
#define GL_ONE_MINUS_DST_ALPHA 0x0305
#define GL_DST_COLOR 0x0306
#define GL_ONE_MINUS_DST_COLOR 0x0307
#define GL_CONSTANT_COLOR 0x8001
#define GL_ONE_MINUS_CONSTANT_COLOR 0x8002
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_DEPTH_CLAMP 0x864F
#define GL_ZERO 0
#define GL_ONE 1
#define GL_KEEP 0x1E00
#define GL_REPLACE 0x1E01
#define GL_INCR 0x1E02
#define GL_DECR 0x1E03
#define GL_INVERT 0x150A
#define GL_TEXTURE2 0x84C2
#define GL_TEXTURE3 0x84C3
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#define GL_TEXTURE_LOD_BIAS 0x8501
#define GL_TEXTURE_MAX_LEVEL 0x813D
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define GL_TIMEOUT_IGNORED 0xFFFFFFFFFFFFFFFFull

#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x0001

#define TTT_GL_FUNCS \
    X(void,   glClear,                 (GLbitfield)) \
    X(void,   glClearColor,            (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void,   glClearDepth,            (double)) \
    X(void,   glClearStencil,          (GLint)) \
    X(void,   glViewport,              (GLint, GLint, GLsizei, GLsizei)) \
    X(void,   glScissor,               (GLint, GLint, GLsizei, GLsizei)) \
    X(void,   glEnable,                (GLenum)) \
    X(void,   glDisable,               (GLenum)) \
    X(void,   glBlendFunc,             (GLenum, GLenum)) \
    X(void,   glDepthFunc,             (GLenum)) \
    X(void,   glDepthMask,             (GLboolean)) \
    X(void,   glPolygonOffset,         (GLfloat, GLfloat)) \
    X(void,   glColorMask,             (GLboolean, GLboolean, GLboolean, GLboolean)) \
    X(void,   glCullFace,              (GLenum)) \
    X(void,   glStencilFunc,           (GLenum, GLint, GLuint)) \
    X(void,   glStencilOp,             (GLenum, GLenum, GLenum)) \
    X(void,   glStencilMask,           (GLuint)) \
    X(void,   glGenerateMipmap,        (GLenum)) \
    X(void,   glGetFloatv,             (GLenum, GLfloat*)) \
    X(void,   glTexParameterf,         (GLenum, GLenum, GLfloat)) \
    X(void,   glFrontFace,             (GLenum)) \
    X(void,   glGenTextures,           (GLsizei, GLuint*)) \
    X(void,   glDeleteTextures,        (GLsizei, const GLuint*)) \
    X(void,   glBindTexture,           (GLenum, GLuint)) \
    X(void,   glTexImage2D,            (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void,   glTexSubImage2D,         (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
    X(void,   glTexParameteri,         (GLenum, GLenum, GLint)) \
    X(void,   glCopyTexSubImage2D,     (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
    X(void,   glPixelStorei,           (GLenum, GLint)) \
    X(void,   glReadPixels,            (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
    X(void,   glDrawArrays,            (GLenum, GLint, GLsizei)) \
    X(void,   glDrawElements,          (GLenum, GLsizei, GLenum, const void*)) \
    X(void,   glFinish,                (void)) \
    X(void,   glFlush,                 (void)) \
    X(GLenum, glGetError,              (void)) \
    X(const GLubyte*, glGetString,     (GLenum)) \
    X(void,   glActiveTexture,         (GLenum)) \
    X(void,   glBlendEquation,         (GLenum)) \
    X(void,   glBlendFuncSeparate,     (GLenum, GLenum, GLenum, GLenum)) \
    X(void,   glBlendColor,            (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(GLsync, glFenceSync,             (GLenum, GLbitfield)) \
    X(void,   glWaitSync,              (GLsync, GLbitfield, GLuint64)) \
    X(GLenum, glClientWaitSync,        (GLsync, GLbitfield, GLuint64)) \
    X(void,   glDeleteSync,            (GLsync)) \
    X(GLuint, glCreateShader,          (GLenum)) \
    X(void,   glShaderSource,          (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
    X(void,   glCompileShader,         (GLuint)) \
    X(void,   glGetShaderiv,           (GLuint, GLenum, GLint*)) \
    X(void,   glGetShaderInfoLog,      (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(void,   glDeleteShader,          (GLuint)) \
    X(GLuint, glCreateProgram,         (void)) \
    X(void,   glAttachShader,          (GLuint, GLuint)) \
    X(void,   glLinkProgram,           (GLuint)) \
    X(void,   glGetProgramiv,          (GLuint, GLenum, GLint*)) \
    X(void,   glGetProgramInfoLog,     (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(void,   glUseProgram,            (GLuint)) \
    X(void,   glDeleteProgram,         (GLuint)) \
    X(GLint,  glGetUniformLocation,    (GLuint, const GLchar*)) \
    X(void,   glUniform1i,             (GLint, GLint)) \
    X(void,   glUniform1f,             (GLint, GLfloat)) \
    X(void,   glUniform2f,             (GLint, GLfloat, GLfloat)) \
    X(void,   glUniform4f,             (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void,   glUniform4fv,            (GLint, GLsizei, const GLfloat*)) \
    X(void,   glDrawBuffer,            (GLenum)) \
    X(void,   glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    X(void,   glTexImage2DMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean)) \
    X(void,   glGetIntegerv,           (GLenum, GLint*)) \
    X(void,   glGetBooleanv,           (GLenum, GLboolean*)) \
    X(GLboolean, glIsEnabled,          (GLenum)) \
    X(void,   glReadBuffer,            (GLenum)) \
    X(void,   glUniformMatrix4fv,      (GLint, GLsizei, GLboolean, const GLfloat*)) \
    X(void,   glGenVertexArrays,       (GLsizei, GLuint*)) \
    X(void,   glBindVertexArray,       (GLuint)) \
    X(void,   glDeleteVertexArrays,    (GLsizei, const GLuint*)) \
    X(void,   glGenBuffers,            (GLsizei, GLuint*)) \
    X(void,   glBindBuffer,            (GLenum, GLuint)) \
    X(void,   glBufferData,            (GLenum, GLsizeiptr, const void*, GLenum)) \
    X(void,   glBufferSubData,         (GLenum, GLintptr, GLsizeiptr, const void*)) \
    X(void,   glDeleteBuffers,         (GLsizei, const GLuint*)) \
    X(void,   glEnableVertexAttribArray,  (GLuint)) \
    X(void,   glDisableVertexAttribArray, (GLuint)) \
    X(void,   glVertexAttribPointer,   (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
    X(void,   glGenFramebuffers,       (GLsizei, GLuint*)) \
    X(void,   glBindFramebuffer,       (GLenum, GLuint)) \
    X(void,   glDeleteFramebuffers,    (GLsizei, const GLuint*)) \
    X(void,   glFramebufferTexture2D,  (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(GLenum, glCheckFramebufferStatus,(GLenum)) \
    X(void,   glGenRenderbuffers,      (GLsizei, GLuint*)) \
    X(void,   glDeleteRenderbuffers,   (GLsizei, const GLuint*)) \
    X(void,   glBindRenderbuffer,      (GLenum, GLuint)) \
    X(void,   glRenderbufferStorage,   (GLenum, GLenum, GLsizei, GLsizei)) \
    X(void,   glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    X(void,   glBlitFramebuffer,       (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))

#define X(ret, nombre, args) typedef ret (__stdcall *T_##nombre) args; extern T_##nombre nombre;
TTT_GL_FUNCS
#undef X

bool gl_init(TttGlWindow h);
bool gl_here();
void gl_swap();
bool gl_ready();
GLuint gl_program(const char* vs, const char* fs);
void gl_prewarm(const char* vs, const char* fs);
void* gl_proc(const char* n);
#ifndef _WIN32
void gl_attributes();
bool gl_is_es();
std::string gl_es_src(const char* src);   // a desktop 3.30 source with the ES 3.20 header (gl_es_source)
bool gl_fbfetch();   // ES context with GL_EXT_shader_framebuffer_fetch (a shader reads its own target pixel)
bool gl_activate_main();
bool gl_is_current_main();   // the window's main context is current on this thread (true when it cannot be asked)
SDL_Window* gl_window();
#endif

#ifdef TTT_GL_IMPL

#define X(ret, nombre, args) T_##nombre nombre = nullptr;
TTT_GL_FUNCS
#undef X

#ifdef _WIN32

typedef HGLRC(__stdcall* T_create_attribs)(HDC, HGLRC, const int*);
typedef BOOL(__stdcall* T_swap_interval)(int);
typedef PROC(__stdcall* T_getproc)(LPCSTR);
typedef HGLRC(__stdcall* T_wglCreate)(HDC);
typedef BOOL(__stdcall* T_wglMakeCurrent)(HDC, HGLRC);
typedef BOOL(__stdcall* T_wglDelete)(HGLRC);

static HMODULE gl_dll = nullptr;
static HDC gl_dc = nullptr;
static HGLRC gl_rc = nullptr;
static T_getproc gl_getproc = nullptr;
static bool gl_ok = false;

// every drawing thread needs its own context; objects are shared with the main one
static T_create_attribs gl_create_attr = nullptr;
static T_wglCreate gl_create_basic = nullptr;
static T_wglMakeCurrent gl_activate = nullptr;
static unsigned long gl_main_thread = 0;
static std::mutex gl_mtx;
static thread_local HGLRC gl_rc_thread = nullptr;
#define GL_RESERVA 4
static HGLRC gl_pool[GL_RESERVA] = {nullptr, nullptr, nullptr, nullptr};
static bool gl_pool_warned = false;


static void* gl_find(const char* n) {
    void* p = nullptr;
    if (gl_getproc) p = (void*)gl_getproc(n);
    if (p == nullptr || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1)
        p = (void*)GetProcAddress(gl_dll, n);
    return p;
}

bool gl_ready() { return gl_ok; }
void* gl_proc(const char* n) { return gl_ok ? gl_find(n) : nullptr; }

void gl_swap() { if (gl_ok) SwapBuffers(gl_dc); }

bool gl_init(HWND h) {
    printf("gl: runtime compilado %s %s\n", __DATE__, __TIME__);
    gl_dll = LoadLibraryA("opengl32.dll");
    if (!gl_dll) { printf("gl: no encuentro opengl32.dll\n"); return false; }
    gl_getproc = (T_getproc)GetProcAddress(gl_dll, "wglGetProcAddress");
    T_wglCreate create = (T_wglCreate)GetProcAddress(gl_dll, "wglCreateContext");
    T_wglMakeCurrent activate = (T_wglMakeCurrent)GetProcAddress(gl_dll, "wglMakeCurrent");
    T_wglDelete clear_fb = (T_wglDelete)GetProcAddress(gl_dll, "wglDeleteContext");
    if (!gl_getproc || !create || !activate || !clear_fb) { printf("gl: opengl32.dll incompleta\n"); return false; }

    gl_dc = GetDC(h);
    PIXELFORMATDESCRIPTOR pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    int pf = ChoosePixelFormat(gl_dc, &pfd);
    if (!pf || !SetPixelFormat(gl_dc, pf, &pfd)) { printf("gl: sin formato de pixel\n"); return false; }

    HGLRC old = create(gl_dc);
    if (!old || !activate(gl_dc, old)) { printf("gl: no puedo crear el contexto inicial\n"); return false; }

    T_create_attribs create_attr = (T_create_attribs)gl_getproc("wglCreateContextAttribsARB");
    if (create_attr) {
        const int attr[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 3, WGL_CONTEXT_MINOR_VERSION_ARB, 3,
                            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
        HGLRC created = create_attr(gl_dc, nullptr, attr);
        // shared contexts must be created now, while the main one is not current yet
        if (created) {
            int n = 0;
            for (int i = 0; i < GL_RESERVA; i++) { gl_pool[i] = create_attr(gl_dc, created, attr); if (gl_pool[i]) n++; }
            if (!n) printf("gl: sin contextos compartidos (error %lu)\n", (unsigned long)GetLastError());
            activate(nullptr, nullptr); clear_fb(old); activate(gl_dc, created); gl_rc = created;
        } else gl_rc = old;
    } else gl_rc = old;

    const char* missing = nullptr;
#define X(ret, nombre, args) nombre = (T_##nombre)gl_find(#nombre); if (!nombre && !missing) missing = #nombre;
    TTT_GL_FUNCS
#undef X
    if (missing) { printf("gl: falta %s, vuelvo a GDI\n", missing); return false; }

    T_swap_interval interval = (T_swap_interval)gl_getproc("wglSwapIntervalEXT");
    if (interval) {
        const char* e = getenv("TTT_VSYNC"); int v = e ? atoi(e) : 0;
        typedef const char*(__stdcall* T_wgl_ext)(void);
        T_wgl_ext ext = (T_wgl_ext)gl_getproc("wglGetExtensionsStringEXT");
        const char* tv = getenv("TTT_VSYNC_TEAR");
        const char* es = ext ? ext() : nullptr;
        bool tear = v > 0 && (!tv || !*tv || atoi(tv) != 0) && es && strstr(es, "WGL_EXT_swap_control_tear");
        BOOL ok = interval(tear ? -v : v);
        if (!ok && tear) { tear = false; interval(v); }
        printf("gl: sincronia vertical %d%s\n", v, tear ? ", adaptativa (un cuadro tarde se muestra sin esperar)" : v > 0 ? ", fija" : "");
    } else printf("gl: sincronia vertical sin control (wglSwapIntervalEXT no disponible)\n");

    printf("gl: %s | %s | %s\n", (const char*)glGetString(GL_VENDOR),
           (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));
    gl_create_attr = create_attr; gl_create_basic = create; gl_activate = activate;
    gl_main_thread = GetCurrentThreadId();
    gl_rc_thread = gl_rc;
    gl_ok = true;
    return true;
}

bool gl_here() {
    if (!gl_ok) return false;
    if (gl_rc_thread) return true;
    if (GetCurrentThreadId() == gl_main_thread) { gl_rc_thread = gl_rc; return true; }
    std::lock_guard<std::mutex> g(gl_mtx);
    for (int i = 0; i < GL_RESERVA; i++) {
        if (!gl_pool[i]) continue;
        HGLRC r = gl_pool[i];
        gl_pool[i] = nullptr;
        if (!gl_activate(gl_dc, r)) continue;
        gl_rc_thread = r;
        printf("gl: contexto compartido %d para el hilo %lu\n", i, (unsigned long)GetCurrentThreadId());
        return true;
    }
    if (!gl_pool_warned) { gl_pool_warned = true; printf("gl: no queda contexto compartido libre (error %lu)\n", (unsigned long)GetLastError()); }
    return false;
}

#else  // SDL2: window and contexts from SDL, functions through SDL_GL_GetProcAddress

#define GL_RESERVA 4
static SDL_Window* gl_win = nullptr;
static SDL_GLContext gl_rc = nullptr;
static bool gl_ok = false;
static bool gl_es = false;
static std::thread::id gl_main_thread;
static std::mutex gl_mtx;
static thread_local SDL_GLContext gl_rc_thread = nullptr;
static SDL_GLContext gl_pool[GL_RESERVA] = {nullptr, nullptr, nullptr, nullptr};
static bool gl_pool_warned = false;

// TTT_NATIVE_EGL=1 (Termux, for profiling): the phone's own GLES driver draws offscreen into a pbuffer instead of
// Mesa on the X window. Nothing reaches the screen; frames are paced by a fence two frames back (like a swap chain)
static int ne_w = 0, ne_h = 0;
#ifdef __ANDROID__
static void* ne_egl = nullptr; static void* ne_gles = nullptr; static void* ne_dpy = nullptr; static void* ne_surf = nullptr;
static bool ne_on() { static int v = -1; if (v < 0) { const char* e = getenv("TTT_NATIVE_EGL"); v = e && *e == '1' ? 1 : 0; } return v > 0; }
#else
static bool ne_on() { return false; }
static void* ne_egl = nullptr; static void* ne_gles = nullptr; static void* ne_dpy = nullptr; static void* ne_surf = nullptr;
#endif
static void* gl_find(const char* n) {
    if (ne_on()) {
        void* p = ne_gles ? dlsym(ne_gles, n) : nullptr;
        if (!p && ne_egl) { typedef void* (*T)(const char*); static T gpa = (T)dlsym(ne_egl, "eglGetProcAddress"); if (gpa) p = gpa(n); }
        return p;
    }
    return SDL_GL_GetProcAddress(n);
}

// OpenGL ES stand-ins for the three desktop calls it lacks
typedef void (*T_es_cdf)(GLfloat);
typedef void (*T_es_dbs)(GLsizei, const GLenum*);
typedef void (*T_es_tsm)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean);
static T_es_cdf es_cdf = nullptr; static T_es_dbs es_dbs = nullptr; static T_es_tsm es_tsm = nullptr;
static void es_clear_depth(double d) { es_cdf((GLfloat)d); }
static void es_draw_buffer(GLenum b) { es_dbs(1, &b); }
// every caller allocates a fresh texture name, so immutable storage is equivalent
static void es_tex_ms(GLenum t, GLsizei n, GLenum f, GLsizei w, GLsizei h, GLboolean fx) { if (es_tsm) es_tsm(t, n, f, w, h, fx); }

bool gl_ready() { return gl_ok; }
bool gl_is_es() { return gl_es; }
void* gl_proc(const char* n) { return gl_ok ? gl_find(n) : nullptr; }
static void ne_swap();
void gl_swap() { if (!gl_ok) return; if (ne_on()) ne_swap(); else SDL_GL_SwapWindow(gl_win); }
SDL_Window* gl_window() { return gl_win; }
// make the window's main context current again (after drawing to another window)
bool gl_activate_main() {
    if (!gl_ok) return false;
    if (ne_on()) { typedef unsigned (*T)(void*, void*, void*, void*); static T mc = (T)dlsym(ne_egl, "eglMakeCurrent"); return mc(ne_dpy, ne_surf, ne_surf, gl_rc_thread ? gl_rc_thread : gl_rc) != 0; }
    return SDL_GL_MakeCurrent(gl_win, gl_rc_thread ? gl_rc_thread : gl_rc) == 0;
}

// The window must have been created with SDL_WINDOW_OPENGL and the attributes set by gl_attributes()
void gl_attributes() {
    const char* e = getenv("TTT_GLES");
    gl_es = e && *e == '1';
#ifdef __ANDROID__
    gl_es = !(e && *e == '0');   // Android: ES unless TTT_GLES=0 asks for desktop GL (Mesa in Termux has both)
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, gl_es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gl_es ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}

// EGL straight from the library SDL already loaded (no link dependency): Android's SDL backend treats
// SDL_GL_MakeCurrent(nullptr, ctx) as "release the context" (it makes nothing current and still returns 0)
static void* gl_egl_sym(const char* n) {
    if (ne_on()) return ne_egl ? dlsym(ne_egl, n) : nullptr;
    static void* lib = dlopen("libEGL.so", RTLD_NOW | RTLD_NOLOAD);
    if (!lib) lib = dlopen("libEGL.so.1", RTLD_NOW | RTLD_NOLOAD);
    return lib ? dlsym(lib, n) : nullptr;
}
static void* gl_egl_dpy = nullptr;
// 1 when r is this thread's current EGL context, 0 when not, -1 when there is no EGL to ask (GLX)
static int gl_egl_is_current(SDL_GLContext r) {
    typedef void* (*T)();
    static T f = (T)gl_egl_sym("eglGetCurrentContext");
    return f ? (f() == (void*)r ? 1 : 0) : -1;
}
static bool gl_egl_surfaceless(SDL_GLContext r) {
    typedef unsigned (*T)(void*, void*, void*, void*);
    static T f = (T)gl_egl_sym("eglMakeCurrent");
    return f && gl_egl_dpy && f(gl_egl_dpy, nullptr, nullptr, (void*)r) && gl_egl_is_current(r) == 1;
}
bool gl_is_current_main() { return gl_ok && (ne_on() || gl_egl_is_current(gl_rc_thread ? gl_rc_thread : gl_rc) != 0); }

// TTT_GLDEBUG=1: the driver's own error messages (KHR_debug, core in ES 3.2 and GL 4.3), each distinct one printed once
typedef void (*T_gl_dbg_cb)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar*, const void*);
static void gl_debug_msg(GLenum src, GLenum type, GLuint id, GLenum sev, GLsizei, const GLchar* msg, const void*) {
    static std::mutex mx; static std::map<std::string, int> seen; static int total = 0;
    if (sev == 0x826B) return;   // GL_DEBUG_SEVERITY_NOTIFICATION
    std::lock_guard<std::mutex> g(mx);
    std::string k(msg ? msg : "");
    if (++seen[k] > 1 || total >= 300) return;
    total++;
    printf("gl depuracion: tipo 0x%X gravedad 0x%X id %u: %s\n", type, sev, id, k.c_str());
    fflush(stdout);
}
static void gl_debug_enable() {
    const char* e = getenv("TTT_GLDEBUG");
    if (!(e && *e == '1')) return;
    typedef void (*T_cb)(T_gl_dbg_cb, const void*);
    T_cb f = (T_cb)gl_find(gl_es ? "glDebugMessageCallbackKHR" : "glDebugMessageCallback");
    if (!f) f = (T_cb)gl_find("glDebugMessageCallback");
    if (!f) { printf("gl: sin glDebugMessageCallback\n"); return; }
    glEnable(0x92E0);   // GL_DEBUG_OUTPUT
    glEnable(0x8242);   // GL_DEBUG_OUTPUT_SYNCHRONOUS
    f(gl_debug_msg, nullptr);
}

static bool ne_init(SDL_Window* h) {
    ne_egl = dlopen("/system/lib64/libEGL.so", RTLD_NOW | RTLD_LOCAL);
    ne_gles = dlopen("/system/lib64/libGLESv3.so", RTLD_NOW | RTLD_LOCAL);
    if (!ne_egl || !ne_gles) { printf("gl nativo: dlopen fallo: %s\n", dlerror()); return false; }
    typedef void* (*T_gd)(void*); typedef unsigned (*T_ei)(void*, int*, int*); typedef unsigned (*T_ba)(unsigned);
    typedef unsigned (*T_cc)(void*, const int*, void**, int, int*); typedef void* (*T_ps)(void*, void*, const int*);
    typedef void* (*T_cx)(void*, void*, void*, const int*); typedef unsigned (*T_mc)(void*, void*, void*, void*);
    T_gd gd = (T_gd)dlsym(ne_egl, "eglGetDisplay"); T_ei ei = (T_ei)dlsym(ne_egl, "eglInitialize"); T_ba ba = (T_ba)dlsym(ne_egl, "eglBindAPI");
    T_cc cc = (T_cc)dlsym(ne_egl, "eglChooseConfig"); T_ps ps = (T_ps)dlsym(ne_egl, "eglCreatePbufferSurface");
    T_cx cx = (T_cx)dlsym(ne_egl, "eglCreateContext"); T_mc mc = (T_mc)dlsym(ne_egl, "eglMakeCurrent");
    ne_dpy = gd(nullptr); int ma = 0, mi = 0;
    if (!ne_dpy || !ei(ne_dpy, &ma, &mi)) { printf("gl nativo: eglInitialize fallo\n"); return false; }
    ba(0x30A0);   // EGL_OPENGL_ES_API
    const int ca[] = {0x3033, 0x0001 /*PBUFFER*/, 0x3040, 0x0040 /*ES3*/, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3025, 24, 0x3026, 8, 0x3038};
    void* cf = nullptr; int nc = 0;
    if (!cc(ne_dpy, ca, &cf, 1, &nc) || !nc) { printf("gl nativo: sin configuracion\n"); return false; }
    int w = 0, hh = 0; SDL_GetWindowSize(h, &w, &hh); { const char* e = getenv("TTT_NATIVE_EGL_SIZE"); int a2, b2; if (e && sscanf(e, "%dx%d", &a2, &b2) == 2) { w = a2; hh = b2; } } ne_w = w; ne_h = hh;
    const int sa[] = {0x3057, w, 0x3056, hh, 0x3038};
    ne_surf = ps(ne_dpy, cf, sa);
    const int xa[] = {0x3098, 3, 0x30FB, 2, 0x3038};
    gl_rc = (SDL_GLContext)cx(ne_dpy, cf, nullptr, xa);
    if (!ne_surf || !gl_rc) { printf("gl nativo: sin superficie o contexto\n"); return false; }
    for (int i = 0; i < GL_RESERVA; i++) gl_pool[i] = (SDL_GLContext)cx(ne_dpy, cf, gl_rc, xa);
    if (!mc(ne_dpy, ne_surf, ne_surf, gl_rc)) { printf("gl nativo: no puedo activar el contexto\n"); return false; }
    gl_egl_dpy = ne_dpy;
    printf("gl nativo: driver del telefono fuera de pantalla, %dx%d (EGL %d.%d)\n", w, hh, ma, mi);
    return true;
}
static void ne_swap() {
    typedef unsigned (*T_sb)(void*, void*); static T_sb sb = (T_sb)dlsym(ne_egl, "eglSwapBuffers");
    static GLsync f[3] = {nullptr, nullptr, nullptr}; static int k = 0;
    sb(ne_dpy, ne_surf);
    static int sync = -1; if (sync < 0) { const char* e = getenv("TTT_NATIVE_SYNC"); sync = e && *e == '1'; }
    if (sync) { glFinish(); return; }   // the frame waits for its own GPU work (a swap that blocks until the GPU is done)
    f[k] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); glFlush();
    k = (k + 1) % 3;
    if (f[k]) { glClientWaitSync(f[k], 0x00000001 /*GL_SYNC_FLUSH_COMMANDS_BIT*/, 1000000000ull); glDeleteSync(f[k]); f[k] = nullptr; }   // at most two frames queued
}
static bool gl_has_ext(const char* x) {
    if (!ne_on()) return SDL_GL_ExtensionSupported(x);
    const char* e = (const char*)glGetString(0x1F03 /*GL_EXTENSIONS*/); size_t n = strlen(x);
    for (const char* p = e; p && (p = strstr(p, x)); p += n) if ((p == e || p[-1] == ' ') && (p[n] == ' ' || !p[n])) return true;
    return false;
}
bool gl_fbfetch() {
    static int v = -1;
    if (v < 0) { const char* e = getenv("TTT_FBFETCH"); v = gl_es && !(e && *e == '0') && gl_has_ext("GL_EXT_shader_framebuffer_fetch"); }
    return v > 0;
}

bool gl_init(TttGlWindow h) {
    printf("gl: runtime compilado %s %s (SDL)\n", __DATE__, __TIME__);
    gl_win = h;
    if (ne_on()) { if (!ne_init(h)) return false; goto funcs; }
    // shared contexts must be created while another context of the group is current
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    gl_rc = SDL_GL_CreateContext(h);
    if (!gl_rc) { printf("gl: no puedo crear el contexto: %s\n", SDL_GetError()); return false; }
    {
        typedef void* (*T)();
        T f = (T)gl_egl_sym("eglGetCurrentDisplay");
        if (f) gl_egl_dpy = f();
    }
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    int n; n = 0;
    for (int i = 0; i < GL_RESERVA; i++) {
        SDL_GL_MakeCurrent(h, gl_rc);
        gl_pool[i] = SDL_GL_CreateContext(h);
        if (gl_pool[i]) n++;
    }
    if (!n) printf("gl: sin contextos compartidos (%s)\n", SDL_GetError());
    if (SDL_GL_MakeCurrent(h, gl_rc) != 0) { printf("gl: no puedo activar el contexto: %s\n", SDL_GetError()); return false; }
funcs:
#define X(ret, nombre, args) nombre = (T_##nombre)gl_find(#nombre);
    TTT_GL_FUNCS
#undef X
    {   // what the driver gave decides: Mesa EGL on Termux:X11 answers a desktop request with an ES context
        const char* ver = glGetString ? (const char*)glGetString(GL_VERSION) : nullptr;
        gl_es = ver && strstr(ver, "OpenGL ES") != nullptr;
    }
    if (gl_es) {
        es_cdf = (T_es_cdf)gl_find("glClearDepthf");
        es_dbs = (T_es_dbs)gl_find("glDrawBuffers");
        es_tsm = (T_es_tsm)gl_find("glTexStorage2DMultisample");
        if (es_cdf) glClearDepth = es_clear_depth;
        if (es_dbs) glDrawBuffer = es_draw_buffer;
        glTexImage2DMultisample = es_tex_ms;
        if (!es_tsm) printf("gl: sin glTexStorage2DMultisample (ES 3.1), MSAA desactivado\n");
    }
    const char* missing = nullptr;
#define X(ret, nombre, args) if (!nombre && !missing) missing = #nombre;
    TTT_GL_FUNCS
#undef X
    if (missing) { printf("gl: falta %s\n", missing); return false; }

    const char* e = getenv("TTT_VSYNC"); int v = e ? atoi(e) : 0;
    if (!ne_on() && SDL_GL_SetSwapInterval(v > 0 ? -1 : 0) != 0 && v > 0) SDL_GL_SetSwapInterval(1);
    printf("gl: sincronia vertical %d\n", v);
    printf("gl: %s | %s | %s\n", (const char*)glGetString(GL_VENDOR),
           (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));
    if (gl_es) {   // what an ES driver lacks of the desktop 3.3 the renderer was written for
        static const char* EXT[] = {"GL_EXT_blend_func_extended", "GL_EXT_depth_clamp", "GL_EXT_texture_filter_anisotropic",
                                    "GL_EXT_clip_cull_distance", "GL_EXT_shader_framebuffer_fetch", "GL_OES_surfaceless_context"};
        std::string have, lack;
        for (const char* x : EXT) (gl_has_ext(x) ? have : lack) += std::string(" ") + x;
        printf("gl: extensiones ES, tiene:%s | falta:%s\n", have.empty() ? " -" : have.c_str(), lack.empty() ? " -" : lack.c_str());
    }
    gl_debug_enable();
    gl_main_thread = std::this_thread::get_id();
    gl_rc_thread = gl_rc;
    gl_ok = true;
    return true;
}

bool gl_here() {
    if (!gl_ok) return false;
    if (gl_rc_thread) return true;
    if (std::this_thread::get_id() == gl_main_thread) { gl_rc_thread = gl_rc; return true; }
    std::lock_guard<std::mutex> g(gl_mtx);
    for (int i = 0; i < GL_RESERVA; i++) {
        if (!gl_pool[i]) continue;
        SDL_GLContext r = gl_pool[i];
        gl_pool[i] = nullptr;
        // EGL: the window surface can only be current on one thread, so worker threads go surfaceless
        // (they draw to framebuffer objects); WGL-like drivers that refuse it get the window. SDL's word is checked
        // against EGL because Android's backend "succeeds" without making anything current
        const char* how = "SDL sin superficie";
        bool ok = !ne_on() && SDL_GL_MakeCurrent(nullptr, r) == 0 && gl_egl_is_current(r) != 0;
        if (!ok && (ok = gl_egl_surfaceless(r))) how = "EGL sin superficie";
        if (!ok && !ne_on() && (ok = SDL_GL_MakeCurrent(gl_win, r) == 0)) how = "con la ventana";
        if (!ok) continue;
        gl_rc_thread = r;
        gl_debug_enable();
        printf("gl: contexto compartido %d para un hilo nuevo (%s)\n", i, how);
        return true;
    }
    if (!gl_pool_warned) { gl_pool_warned = true; printf("gl: no queda contexto compartido libre (%s)\n", SDL_GetError()); }
    return false;
}

#endif  // _WIN32 / SDL

// OpenGL ES contexts (Android, Mesa EGL): the desktop 3.30 shaders get an ES 3.20 header with default precisions.
// The sources themselves are written in the common subset (explicit conversions, u suffixes).
#ifndef _WIN32
static std::string gl_es_source(const char* src) {
    std::string s(src);
    size_t p = s.find("#version");
    if (p == std::string::npos) return s;
    size_t e = s.find('\n', p);
    if (e == std::string::npos) e = s.size();
    s.replace(p, e - p, "#version 320 es\n#extension GL_EXT_blend_func_extended : enable\n"
              "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DMS;\n"
              "precision highp usampler2D;\nprecision highp isampler2D;\nprecision highp sampler3D;\nprecision highp sampler2DArray;\n"
              "precision highp samplerCube;\nprecision highp sampler2DShadow;");
    // #extension lines of the source must come before the precision statements above
    size_t hdr = s.find("precision highp float;");
    for (size_t x; hdr != std::string::npos && (x = s.find("\n#extension", hdr)) != std::string::npos;) {
        size_t y = s.find('\n', x + 1);
        std::string line = s.substr(x + 1, (y == std::string::npos ? s.size() : y) - x);
        if (line.back() != '\n') line += '\n';
        s.erase(x + 1, line.size());
        s.insert(hdr, line); hdr += line.size();
    }
    return s;
}
#endif

#ifndef _WIN32
std::string gl_es_src(const char* src) { return gl_es_source(src); }
#endif
static GLuint gl_compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
#ifndef _WIN32
    std::string es_src;
    if (gl_is_es()) { es_src = gl_es_source(src); src = es_src.c_str(); }
#endif
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        printf("gl: error compilando shader: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint gl_build(const char* vs, const char* fs);
// programs compiled ahead (gl_prewarm at the first frame) are handed out once to the pass that asks for the same sources
static std::map<std::string, GLuint> gl_warm;
static std::mutex gl_warm_mx;
GLuint gl_program(const char* vs, const char* fs) {
    {
        std::lock_guard<std::mutex> g(gl_warm_mx);
        auto it = gl_warm.find(std::string(vs) + '\x01' + fs);
        if (it != gl_warm.end()) { GLuint p = it->second; gl_warm.erase(it); return p; }
    }
    return gl_build(vs, fs);
}
void gl_prewarm(const char* vs, const char* fs) {
    GLuint p = gl_build(vs, fs);
    if (!p) return;
    std::lock_guard<std::mutex> g(gl_warm_mx);
    gl_warm[std::string(vs) + '\x01' + fs] = p;
}
static GLuint gl_build(const char* vs, const char* fs) {
    PERF_SUB("compilar programa GL");
    GLuint a = gl_compile(GL_VERTEX_SHADER, vs), b = gl_compile(GL_FRAGMENT_SHADER, fs);
    if (!a || !b) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, a); glAttachShader(p, b);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    glDeleteShader(a); glDeleteShader(b);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        printf("gl: error enlazando programa: %s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

#endif
#endif
