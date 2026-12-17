// Janela GLFW (Windows e Linux com headers X11 completos). NAO compilado na VM de CI headless
// (faltam headers Xrandr/Xinerama/Xcursor/XInput); ver native/README.md.
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#else
#define GLFW_EXPOSE_NATIVE_X11
#endif
#include <GLFW/glfw3native.h>

#include "platform/window.h"

namespace en {

struct Window::Impl {
    GLFWwindow* win = nullptr;
    bool prev[int(WindowKey::Count)] = {};
};

static int glfwKey(WindowKey k) {
    switch (k) {
        case WindowKey::W: return GLFW_KEY_W;
        case WindowKey::A: return GLFW_KEY_A;
        case WindowKey::S: return GLFW_KEY_S;
        case WindowKey::D: return GLFW_KEY_D;
        case WindowKey::Space: return GLFW_KEY_SPACE;
        case WindowKey::Escape: return GLFW_KEY_ESCAPE;
        case WindowKey::Tab: return GLFW_KEY_TAB;
        default: return GLFW_KEY_UNKNOWN;
    }
}

Window::Window() : impl_(new Impl) {}
Window::~Window() {
    if (impl_->win) glfwDestroyWindow(impl_->win);
    glfwTerminate();
    delete impl_;
}
bool Window::create(int w, int h, const char* title) {
    if (!glfwInit()) return false;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);  // o bgfx cria o contexto
    impl_->win = glfwCreateWindow(w, h, title, nullptr, nullptr);
    return impl_->win != nullptr;
}
void Window::poll() { glfwPollEvents(); }
bool Window::shouldClose() const { return glfwWindowShouldClose(impl_->win); }
bool Window::keyDown(WindowKey k) const { return glfwGetKey(impl_->win, glfwKey(k)) == GLFW_PRESS; }
bool Window::keyPressed(WindowKey k) {
    bool d = keyDown(k), e = d && !impl_->prev[int(k)];
    impl_->prev[int(k)] = d;
    return e;
}
void* Window::nativeWindow() const {
#if defined(_WIN32)
    return glfwGetWin32Window(impl_->win);
#else
    return reinterpret_cast<void*>(glfwGetX11Window(impl_->win));
#endif
}
void* Window::nativeDisplay() const {
#if defined(_WIN32)
    return nullptr;
#else
    return glfwGetX11Display();
#endif
}
int Window::width() const { int w, h; glfwGetFramebufferSize(impl_->win, &w, &h); return w; }
int Window::height() const { int w, h; glfwGetFramebufferSize(impl_->win, &w, &h); return h; }

}  // namespace en
