#pragma once
// Abstracao minima de janela/entrada (GLFW em Windows/Linux completo; Xlib puro como fallback Linux).
namespace en {

enum class WindowKey { W, A, S, D, Space, Escape, Tab, Count };

class Window {
public:
    Window();
    ~Window();
    bool create(int width, int height, const char* title);
    void poll();  // processa eventos
    bool shouldClose() const;
    bool keyDown(WindowKey k) const;
    bool keyPressed(WindowKey k);  // borda de subida desde a ultima consulta
    void* nativeWindow() const;
    void* nativeDisplay() const;  // X11 Display*; nullptr em Windows
    int width() const;
    int height() const;

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace en
