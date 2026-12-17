// Janela Xlib pura (fallback Linux quando os headers extras do GLFW nao existem).
#include <X11/Xlib.h>
#include <X11/keysym.h>

#include "platform/window.h"

namespace en {

struct Window::Impl {
    Display* dpy = nullptr;
    ::Window win = 0;
    Atom wmDelete = 0;
    bool close = false;
    int w = 0, h = 0;
    bool down[int(WindowKey::Count)] = {};
    bool edge[int(WindowKey::Count)] = {};
};

static int mapKey(KeySym s) {
    switch (s) {
        case XK_w: case XK_W: return int(WindowKey::W);
        case XK_a: case XK_A: return int(WindowKey::A);
        case XK_s: case XK_S: return int(WindowKey::S);
        case XK_d: case XK_D: return int(WindowKey::D);
        case XK_space: return int(WindowKey::Space);
        case XK_Escape: return int(WindowKey::Escape);
        case XK_Tab: return int(WindowKey::Tab);
    }
    return -1;
}

Window::Window() : impl_(new Impl) {}
Window::~Window() {
    if (impl_->dpy) {
        if (impl_->win) XDestroyWindow(impl_->dpy, impl_->win);
        XCloseDisplay(impl_->dpy);
    }
    delete impl_;
}

bool Window::create(int w, int h, const char* title) {
    impl_->dpy = XOpenDisplay(nullptr);
    if (!impl_->dpy) return false;
    int scr = DefaultScreen(impl_->dpy);
    impl_->win = XCreateSimpleWindow(impl_->dpy, RootWindow(impl_->dpy, scr), 0, 0, w, h, 0, 0, BlackPixel(impl_->dpy, scr));
    XStoreName(impl_->dpy, impl_->win, title);
    XSelectInput(impl_->dpy, impl_->win, KeyPressMask | KeyReleaseMask | StructureNotifyMask);
    impl_->wmDelete = XInternAtom(impl_->dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(impl_->dpy, impl_->win, &impl_->wmDelete, 1);
    XMapWindow(impl_->dpy, impl_->win);
    XFlush(impl_->dpy);
    impl_->w = w;
    impl_->h = h;
    // espera o MapNotify para a janela existir antes do bgfx criar o contexto
    for (int i = 0; i < 200; ++i) {
        XEvent ev;
        if (XCheckTypedWindowEvent(impl_->dpy, impl_->win, MapNotify, &ev)) break;
        XSync(impl_->dpy, False);
    }
    return true;
}

void Window::poll() {
    for (auto& e : impl_->edge) e = false;
    while (impl_->dpy && XPending(impl_->dpy)) {
        XEvent ev;
        XNextEvent(impl_->dpy, &ev);
        switch (ev.type) {
            case KeyPress: case KeyRelease: {
                int k = mapKey(XLookupKeysym(&ev.xkey, 0));
                if (k >= 0) {
                    bool d = ev.type == KeyPress;
                    if (d && !impl_->down[k]) impl_->edge[k] = true;
                    impl_->down[k] = d;
                }
            } break;
            case ConfigureNotify: impl_->w = ev.xconfigure.width; impl_->h = ev.xconfigure.height; break;
            case ClientMessage:
                if (Atom(ev.xclient.data.l[0]) == impl_->wmDelete) impl_->close = true;
                break;
        }
    }
}

bool Window::shouldClose() const { return impl_->close; }
bool Window::keyDown(WindowKey k) const { return impl_->down[int(k)]; }
bool Window::keyPressed(WindowKey k) { bool e = impl_->edge[int(k)]; impl_->edge[int(k)] = false; return e; }
void* Window::nativeWindow() const { return reinterpret_cast<void*>(impl_->win); }
void* Window::nativeDisplay() const { return impl_->dpy; }
int Window::width() const { return impl_->w; }
int Window::height() const { return impl_->h; }

}  // namespace en
