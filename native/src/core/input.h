#pragma once
// Entrada por ACOES remapeaveis (equivalente ao [input] do project.godot) + configuracao em JSON.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace en {

enum class Key : uint16_t {
    None = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    N0, N1, N2, N3, N4, N5, N6, N7, N8, N9,
    Space, Escape, Tab, Enter, Backspace, Shift, Ctrl, Alt,
    Left, Right, Up, Down,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Count
};
enum class MouseButton : uint8_t { Left = 1, Right = 2, Middle = 3 };

const char* keyName(Key k);          // "W", "Space", "F1"...
Key keyFromName(const std::string&); // Key::None se desconhecido
Key keyFromGodotKeycode(int64_t code);  // codigo fisico/keycode do Godot 4 -> Key

struct Binding {
    enum Type : uint8_t { KeyBinding, MouseBinding } type = KeyBinding;
    int code = 0;  // Key ou MouseButton
    bool operator==(const Binding& o) const { return type == o.type && code == o.code; }
    static Binding key(Key k) { return {KeyBinding, int(k)}; }
    static Binding mouse(MouseButton b) { return {MouseBinding, int(b)}; }
    std::string toString() const;  // "key:W", "mouse:1"
    static bool fromString(const std::string& s, Binding& out);
};

class ActionMap {
public:
    void clear() { actions_.clear(); }
    void bind(const std::string& action, Binding b);          // acrescenta (sem duplicar)
    void setBindings(const std::string& action, std::vector<Binding> b);
    // Troca o binding idx da acao; devolve false se a acao/indice nao existe.
    bool rebind(const std::string& action, size_t idx, Binding b);
    bool unbind(const std::string& action, Binding b);
    const std::vector<Binding>* bindings(const std::string& action) const;
    // Outras acoes que ja usam este binding (deteccao de conflito antes de remapear).
    std::vector<std::string> conflicts(const std::string& exceptAction, Binding b) const;
    std::vector<std::string> actionNames() const;
    size_t size() const { return actions_.size(); }

    // JSON: {"version":1,"actions":{"move_forward":["key:W"],"attack":["mouse:1"]}}
    std::string toJson() const;
    bool fromJson(const std::string& text, std::string* err = nullptr);
    bool loadFile(const std::string& path, std::string* err = nullptr);
    bool saveFile(const std::string& path) const;
    // Le o bloco [input] de um project.godot (teclas fisicas + botoes do mouse). Ignora gamepad/eventos desconhecidos.
    bool fromGodotProject(const std::string& projectGodotPath, std::string* err = nullptr);

private:
    std::map<std::string, std::vector<Binding>> actions_;
};

// Estado de entrada por frame. Alimente com setKey/setMouse a partir da janela e chame endFrame() no fim do frame.
class InputState {
public:
    explicit InputState(const ActionMap* map = nullptr) : map_(map) {}
    void setMap(const ActionMap* m) { map_ = m; }
    void setKey(Key k, bool down);
    void setMouse(MouseButton b, bool down);
    bool down(const std::string& action) const;
    bool pressed(const std::string& action) const;   // borda de subida neste frame
    bool released(const std::string& action) const;  // borda de descida neste frame
    // -1..1 entre duas acoes (como Input.get_axis do Godot).
    float axis(const std::string& negative, const std::string& positive) const;
    // Vetor normalizado (com deadzone 0.2 no comprimento) como Input.get_vector.
    void vector(const std::string& left, const std::string& right, const std::string& up, const std::string& down_,
                float& x, float& y) const;
    void endFrame();

private:
    bool bindingDown(const Binding&) const;
    bool bindingWasDown(const Binding&) const;
    const ActionMap* map_;
    bool keys_[size_t(Key::Count)] = {}, prevKeys_[size_t(Key::Count)] = {};
    bool mouse_[8] = {}, prevMouse_[8] = {};
};

}  // namespace en
