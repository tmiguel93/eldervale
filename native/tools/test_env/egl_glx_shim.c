/* SOMENTE para a VM de teste sem libEGL (Linux headless com Xvfb + Mesa swrast).
 * bgfx (Linux) cria o contexto OpenGL via EGL; esta VM so tem GLX (libGLX_mesa).
 * Este shim implementa as ~25 funcoes EGL que o bgfx importa, em cima de GLX, apenas o
 * suficiente para abrir uma janela X11 existente e renderizar OpenGL 4.3 core.
 * NAO e distribuido com o jogo: em maquinas reais (Windows/Linux com GPU) usa-se o EGL/WGL do driver.
 * Compilar: gcc -shared -fPIC -O1 -o libEGL.so.1 egl_glx_shim.c -lX11 -lGL
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void* GLXContext; typedef void* GLXFBConfig; typedef unsigned long GLXDrawable;
extern GLXFBConfig* glXChooseFBConfig(Display*, int, const int*, int*);
extern XVisualInfo* glXGetVisualFromFBConfig(Display*, GLXFBConfig);
extern int glXGetFBConfigAttrib(Display*, GLXFBConfig, int, int*);
extern int glXMakeCurrent(Display*, GLXDrawable, GLXContext);
extern void glXSwapBuffers(Display*, GLXDrawable);
extern void glXDestroyContext(Display*, GLXContext);
extern void (*glXGetProcAddressARB(const unsigned char*))(void);
extern GLXContext glXGetCurrentContext(void);
extern GLXDrawable glXGetCurrentDrawable(void);
extern Display* glXGetCurrentDisplay(void);
typedef GLXContext (*CreateCtxFn)(Display*, GLXFBConfig, GLXContext, int, const int*);
typedef void (*SwapIntFn)(Display*, GLXDrawable, int);

#define GLX_X_RENDERABLE 0x8012
#define GLX_DRAWABLE_TYPE 0x8010
#define GLX_WINDOW_BIT 1
#define GLX_RENDER_TYPE 0x8011
#define GLX_RGBA_BIT 1
#define GLX_DOUBLEBUFFER 5
#define GLX_VISUAL_ID 0x800B
#define GLX_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define GLX_CONTEXT_MINOR_VERSION_ARB 0x2092
#define GLX_CONTEXT_PROFILE_MASK_ARB 0x9126
#define GLX_CONTEXT_CORE_PROFILE_BIT_ARB 1

#define EGL_TRUE 1
static int g_err = 0x3000;
static Display* g_dpy;
static GLXFBConfig g_cfg;
static int g_cfgDummy;
static int g_ctxDummy;

void* eglGetDisplay(void* d) { g_dpy = d ? (Display*)d : XOpenDisplay(NULL); return g_dpy; }
void* eglGetPlatformDisplay(unsigned p, void* d, const intptr_t* a) { (void)p; (void)a; return eglGetDisplay(d); }
unsigned eglInitialize(void* d, int* maj, int* min) { if (maj) *maj = 1; if (min) *min = 5; return d ? 1 : 0; }
unsigned eglTerminate(void* d) { (void)d; return 1; }
int eglGetError(void) { int e = g_err; g_err = 0x3000; return e; }
unsigned eglBindAPI(unsigned api) { return api == 0x30A2; }
unsigned eglReleaseThread(void) { return 1; }
const char* eglQueryString(void* d, int n) {
    (void)d;
    switch (n) {
        case 0x3053: return "Eldervale-GLX-shim";                 /* VENDOR */
        case 0x3054: return "1.5 GLX-shim";                       /* VERSION */
        case 0x3055: return "EGL_KHR_create_context";             /* EXTENSIONS */
        case 0x308D: return "OpenGL";                             /* CLIENT_APIS */
    }
    return "";
}
static GLXFBConfig pick(void) {
    if (g_cfg) return g_cfg;
    int scr = DefaultScreen(g_dpy), n = 0;
    VisualID want = XVisualIDFromVisual(DefaultVisual(g_dpy, scr));
    int attr[] = {GLX_X_RENDERABLE, 1, GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT, GLX_DOUBLEBUFFER, 1, 0};
    GLXFBConfig* c = glXChooseFBConfig(g_dpy, scr, attr, &n);
    for (int i = 0; i < n && !g_cfg; ++i) {
        int vid = 0;
        glXGetFBConfigAttrib(g_dpy, c[i], GLX_VISUAL_ID, &vid);
        if ((VisualID)vid == want) g_cfg = c[i];
    }
    if (!g_cfg && n > 0) g_cfg = c[0];
    return g_cfg;
}
unsigned eglGetConfigs(void* d, void** cfgs, int size, int* num) {
    (void)d; if (cfgs && size > 0) cfgs[0] = &g_cfgDummy; if (num) *num = 1; return 1;
}
unsigned eglChooseConfig(void* d, const int* attr, void** cfgs, int size, int* num) {
    (void)d; (void)attr; if (!pick()) { if (num) *num = 0; return 1; }
    if (cfgs && size > 0) cfgs[0] = &g_cfgDummy; if (num) *num = 1; return 1;
}
unsigned eglGetConfigAttrib(void* d, void* c, int a, int* v) {
    (void)d; (void)c;
    switch (a) {
        case 0x3040: *v = 0x0008; break;  /* RENDERABLE_TYPE: EGL_OPENGL_BIT */
        case 0x3033: *v = 0x0004 | 0x0001; break; /* SURFACE_TYPE */
        case 0x3024: case 0x3023: case 0x3022: *v = 8; break;
        case 0x3021: *v = 8; break;
        case 0x3025: *v = 24; break;
        case 0x3026: *v = 8; break;
        default: *v = 0;
    }
    return 1;
}
void* eglCreateWindowSurface(void* d, void* c, unsigned long win, const int* a) { (void)d; (void)c; (void)a; return (void*)win; }
void* eglCreatePbufferSurface(void* d, void* c, const int* a) { (void)d; (void)c; (void)a; g_err = 0x3003; return NULL; }
unsigned eglDestroySurface(void* d, void* s) { (void)d; (void)s; return 1; }
void* eglCreateContext(void* d, void* c, void* share, const int* a) {
    (void)c; (void)share;
    int maj = 4, min = 3, prof = 0;
    for (; a && *a != 0x3038; a += 2) {
        if (a[0] == 0x3098) maj = a[1];
        else if (a[0] == 0x30FB) min = a[1];
        else if (a[0] == 0x30FD) prof = a[1];
    }
    CreateCtxFn f = (CreateCtxFn)glXGetProcAddressARB((const unsigned char*)"glXCreateContextAttribsARB");
    if (!f || !pick()) { g_err = 0x3009; return NULL; }
    int at[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, maj, GLX_CONTEXT_MINOR_VERSION_ARB, min,
                GLX_CONTEXT_PROFILE_MASK_ARB, prof ? GLX_CONTEXT_CORE_PROFILE_BIT_ARB : 0, 0};
    void* ctx = f((Display*)d, g_cfg, NULL, 1, at);
    if (!ctx) g_err = 0x3009;
    (void)g_ctxDummy;
    return ctx;
}
unsigned eglDestroyContext(void* d, void* c) { glXDestroyContext((Display*)d, c); return 1; }
unsigned eglMakeCurrent(void* d, void* draw, void* read, void* ctx) {
    (void)read; return glXMakeCurrent((Display*)d, (GLXDrawable)draw, ctx) ? 1 : 0;
}
unsigned eglSwapBuffers(void* d, void* s) { glXSwapBuffers((Display*)d, (GLXDrawable)s); return 1; }
unsigned eglSwapInterval(void* d, int i) {
    SwapIntFn f = (SwapIntFn)glXGetProcAddressARB((const unsigned char*)"glXSwapIntervalEXT");
    if (f) f((Display*)d, glXGetCurrentDrawable(), i);
    return 1;
}
void* eglGetCurrentContext(void) { return glXGetCurrentContext(); }
void* eglGetCurrentDisplay(void) { return glXGetCurrentDisplay(); }
void* eglGetCurrentSurface(int w) { (void)w; return (void*)glXGetCurrentDrawable(); }
unsigned eglQueryContext(void* d, void* c, int a, int* v) { (void)d; (void)c; (void)a; if (v) *v = 0; return 1; }
void* eglGetProcAddress(const char* n) { return (void*)glXGetProcAddressARB((const unsigned char*)n); }
