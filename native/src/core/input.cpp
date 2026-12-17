#include "core/input.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace en {

static const char* kKeyNames[] = {
    "None", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "Space", "Escape", "Tab", "Enter", "Backspace", "Shift", "Ctrl", "Alt",
    "Left", "Right", "Up", "Down",
    "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
static_assert(sizeof(kKeyNames) / sizeof(kKeyNames[0]) == size_t(Key::Count), "tabela de nomes de teclas");

const char* keyName(Key k) { return size_t(k) < size_t(Key::Count) ? kKeyNames[size_t(k)] : "None"; }

Key keyFromName(const std::string& s) {
    for (size_t i = 1; i < size_t(Key::Count); ++i)
        if (s == kKeyNames[i]) return Key(i);
    return Key::None;
}

Key keyFromGodotKeycode(int64_t c) {
    if (c >= 65 && c <= 90) return Key(int(Key::A) + int(c - 65));
    if (c >= 48 && c <= 57) return Key(int(Key::N0) + int(c - 48));
    if (c == 32) return Key::Space;
    switch (c) {
        case 4194305: return Key::Escape;
        case 4194306: return Key::Tab;
        case 4194308: return Key::Backspace;
        case 4194309: case 4194310: return Key::Enter;
        case 4194319: return Key::Left;
        case 4194320: return Key::Up;
        case 4194321: return Key::Right;
        case 4194322: return Key::Down;
        case 4194325: return Key::Shift;
        case 4194326: return Key::Ctrl;
        case 4194328: return Key::Alt;
        default: break;
    }
    if (c >= 4194332 && c <= 4194343) return Key(int(Key::F1) + int(c - 4194332));
    return Key::None;
}

std::string Binding::toString() const {
    if (type == KeyBinding) return std::string("key:") + keyName(Key(code));
    return "mouse:" + std::to_string(code);
}
bool Binding::fromString(const std::string& s, Binding& out) {
    if (s.rfind("key:", 0) == 0) {
        Key k = keyFromName(s.substr(4));
        if (k == Key::None) return false;
        out = Binding::key(k);
        return true;
    }
    if (s.rfind("mouse:", 0) == 0) {
        int b = std::atoi(s.c_str() + 6);
        if (b < 1 || b > 7) return false;
        out = {MouseBinding, b};
        return true;
    }
    return false;
}

void ActionMap::bind(const std::string& a, Binding b) {
    auto& v = actions_[a];
    if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b);
}
void ActionMap::setBindings(const std::string& a, std::vector<Binding> b) { actions_[a] = std::move(b); }
bool ActionMap::rebind(const std::string& a, size_t idx, Binding b) {
    auto it = actions_.find(a);
    if (it == actions_.end() || idx >= it->second.size()) return false;
    it->second[idx] = b;
    return true;
}
bool ActionMap::unbind(const std::string& a, Binding b) {
    auto it = actions_.find(a);
    if (it == actions_.end()) return false;
    auto& v = it->second;
    auto r = std::remove(v.begin(), v.end(), b);
    bool had = r != v.end();
    v.erase(r, v.end());
    return had;
}
const std::vector<Binding>* ActionMap::bindings(const std::string& a) const {
    auto it = actions_.find(a);
    return it == actions_.end() ? nullptr : &it->second;
}
std::vector<std::string> ActionMap::conflicts(const std::string& except, Binding b) const {
    std::vector<std::string> out;
    for (auto& [name, v] : actions_)
        if (name != except && std::find(v.begin(), v.end(), b) != v.end()) out.push_back(name);
    return out;
}
std::vector<std::string> ActionMap::actionNames() const {
    std::vector<std::string> n;
    for (auto& [k, v] : actions_) n.push_back(k);
    return n;
}

std::string ActionMap::toJson() const {
    nlohmann::json j;
    j["version"] = 1;
    nlohmann::json acts = nlohmann::json::object();
    for (auto& [name, v] : actions_) {
        nlohmann::json arr = nlohmann::json::array();
        for (auto& b : v) arr.push_back(b.toString());
        acts[name] = arr;
    }
    j["actions"] = acts;
    return j.dump(2);
}

bool ActionMap::fromJson(const std::string& text, std::string* err) {
    auto j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("actions") || !j["actions"].is_object()) {
        if (err) *err = "JSON de entrada invalido (esperado {\"actions\":{...}})";
        return false;
    }
    std::map<std::string, std::vector<Binding>> tmp;
    for (auto& [name, arr] : j["actions"].items()) {
        if (!arr.is_array()) { if (err) *err = "acao '" + name + "' nao e lista"; return false; }
        for (auto& s : arr) {
            Binding b;
            if (!s.is_string() || !Binding::fromString(s.get<std::string>(), b)) {
                if (err) *err = "binding invalido em '" + name + "'";
                return false;
            }
            auto& v = tmp[name];
            if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b);
        }
        tmp[name];  // acao sem binding continua existindo
    }
    actions_ = std::move(tmp);
    return true;
}

bool ActionMap::loadFile(const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (err) *err = "nao abriu " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    return fromJson(ss.str(), err);
}
bool ActionMap::saveFile(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << toJson() << "\n";
    return bool(f);
}

static long long numAfter(const std::string& s, const std::string& key, size_t from, size_t to) {
    size_t p = s.find(key, from);
    if (p == std::string::npos || p >= to) return -1;
    return std::atoll(s.c_str() + p + key.size());
}

bool ActionMap::fromGodotProject(const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (err) *err = "nao abriu " + path; return false; }
    std::string line, cur;
    bool inInput = false, inAction = false;
    std::string block;
    std::map<std::string, std::vector<Binding>> tmp;
    auto flush = [&]() {
        // cada evento comeca em "Object(InputEvent"
        size_t pos = 0;
        auto& v = tmp[cur];
        while ((pos = block.find("Object(InputEvent", pos)) != std::string::npos) {
            size_t next = block.find("Object(InputEvent", pos + 10);
            size_t end = next == std::string::npos ? block.size() : next;
            bool isKey = block.compare(pos, 20, "Object(InputEventKey") == 0;
            bool isMouse = block.compare(pos, 27, "Object(InputEventMouseButto") == 0;
            if (isKey) {
                long long pk = numAfter(block, "\"physical_keycode\":", pos, end);
                long long kc = numAfter(block, "\"keycode\":", pos, end);
                Key k = keyFromGodotKeycode(pk > 0 ? pk : kc);
                if (k != Key::None) { Binding b = Binding::key(k); if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b); }
            } else if (isMouse) {
                long long bi = numAfter(block, "\"button_index\":", pos, end);
                if (bi >= 1 && bi <= 3) { Binding b = {Binding::MouseBinding, int(bi)}; if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b); }
            }
            pos = end;
        }
    };
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] == '[') {
            if (inAction) { flush(); inAction = false; }
            inInput = (line == "[input]");
            continue;
        }
        if (!inInput) continue;
        if (!inAction) {
            size_t eq = line.find("={");
            if (eq != std::string::npos && eq > 0 && line.find(' ') == std::string::npos) {
                cur = line.substr(0, eq);
                block.clear();
                inAction = true;
                tmp[cur];
            }
        } else if (!line.empty() && line[0] == '}') {
            flush();
            inAction = false;
        } else {
            block += line;
            block += '\n';
        }
    }
    if (inAction) flush();
    if (tmp.empty()) { if (err) *err = "[input] vazio em " + path; return false; }
    actions_ = std::move(tmp);
    return true;
}

// ---- InputState ----
void InputState::setKey(Key k, bool d) { if (size_t(k) < size_t(Key::Count)) keys_[size_t(k)] = d; }
void InputState::setMouse(MouseButton b, bool d) { if (int(b) < 8) mouse_[int(b)] = d; }
bool InputState::bindingDown(const Binding& b) const {
    return b.type == Binding::KeyBinding ? keys_[size_t(b.code)] : mouse_[b.code & 7];
}
bool InputState::bindingWasDown(const Binding& b) const {
    return b.type == Binding::KeyBinding ? prevKeys_[size_t(b.code)] : prevMouse_[b.code & 7];
}
bool InputState::down(const std::string& a) const {
    const auto* v = map_ ? map_->bindings(a) : nullptr;
    if (!v) return false;
    for (auto& b : *v) if (bindingDown(b)) return true;
    return false;
}
bool InputState::pressed(const std::string& a) const {
    const auto* v = map_ ? map_->bindings(a) : nullptr;
    if (!v) return false;
    bool now = false, before = false;
    for (auto& b : *v) { now |= bindingDown(b); before |= bindingWasDown(b); }
    return now && !before;
}
bool InputState::released(const std::string& a) const {
    const auto* v = map_ ? map_->bindings(a) : nullptr;
    if (!v) return false;
    bool now = false, before = false;
    for (auto& b : *v) { now |= bindingDown(b); before |= bindingWasDown(b); }
    return !now && before;
}
float InputState::axis(const std::string& n, const std::string& p) const { return (down(p) ? 1.0f : 0.0f) - (down(n) ? 1.0f : 0.0f); }
void InputState::vector(const std::string& l, const std::string& r, const std::string& u, const std::string& d, float& x, float& y) const {
    x = axis(l, r);
    y = axis(u, d);
    float len = std::sqrt(x * x + y * y);
    if (len < 0.2f) { x = y = 0; return; }
    if (len > 1.0f) { x /= len; y /= len; }
}
void InputState::endFrame() {
    std::copy(std::begin(keys_), std::end(keys_), std::begin(prevKeys_));
    std::copy(std::begin(mouse_), std::end(mouse_), std::begin(prevMouse_));
}

}  // namespace en
