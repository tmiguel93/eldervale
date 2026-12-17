#include "data/game_data.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using nlohmann::json;

namespace en {

static bool readFile(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static std::string trim(std::string s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static std::string unquote(std::string s) {
    s = trim(s);
    if (s.rfind("&\"", 0) == 0) s = s.substr(1);  // StringName: &"id"
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}

std::map<std::string, std::string> parseTresResource(const std::string& text,
                                                      std::map<std::string, std::map<std::string, std::string>>* subs) {
    std::map<std::string, std::string> res;
    std::map<std::string, std::string>* cur = nullptr;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty()) continue;
        if (line[0] == '[') {
            cur = nullptr;
            if (line.rfind("[resource]", 0) == 0) {
                cur = &res;
            } else if (line.rfind("[sub_resource", 0) == 0 && subs) {
                size_t p = line.find("id=\"");
                if (p != std::string::npos) {
                    size_t e = line.find('"', p + 4);
                    cur = &(*subs)[line.substr(p + 4, e - p - 4)];
                }
            }
            continue;
        }
        size_t eq = line.find(" = ");
        if (!cur || eq == std::string::npos) continue;
        (*cur)[line.substr(0, eq)] = line.substr(eq + 3);
    }
    return res;
}

const ClassDef* GameData::findClass(const std::string& id) const {
    for (auto& c : classes) if (c.id == id) return &c;
    return nullptr;
}
const EnemyDef* GameData::findEnemy(const std::string& id) const {
    for (auto& e : enemies) if (e.id == id) return &e;
    return nullptr;
}

bool GameData::load(const std::string& root, GameData& out, std::string* err) {
    auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
    fs::path data = fs::path(root) / "data";
    if (!fs::is_directory(data)) return fail("data/ nao encontrado em " + root);
    out = GameData{};

    // --- classes (JSON) ---
    for (auto& e : fs::directory_iterator(data / "classes")) {
        if (e.path().extension() != ".json") continue;
        std::string txt;
        if (!readFile(e.path(), txt)) return fail("nao leu " + e.path().string());
        json j = json::parse(txt, nullptr, false);
        if (j.is_discarded()) return fail("JSON invalido: " + e.path().string());
        ClassDef c;
        c.id = j.value("id", "");
        c.displayName = j.value("display_name", "");
        if (j.contains("resource")) c.resourceKind = j["resource"].value("kind", "");
        if (j.contains("base_stats"))
            for (auto& [k, v] : j["base_stats"].items()) c.baseStats[k] = v.get<double>();
        if (j.contains("skills"))
            for (auto& [k, v] : j["skills"].items()) c.skills[k] = v.get<std::string>();
        out.classes.push_back(std::move(c));
    }
    std::sort(out.classes.begin(), out.classes.end(), [](auto& a, auto& b) { return a.id < b.id; });

    // --- areas (JSON) ---
    {
        std::string txt;
        if (!readFile(data / "areas" / "greenwood.json", txt)) return fail("areas/greenwood.json ausente");
        json j = json::parse(txt, nullptr, false);
        if (j.is_discarded()) return fail("JSON invalido: greenwood.json");
        for (auto& a : j["areas"]) {
            AreaDef d;
            d.id = a.value("id", "");
            d.displayName = a.value("display_name", "");
            auto c = a.value("center", std::vector<float>{0, 0, 0});
            for (int i = 0; i < 3 && i < int(c.size()); ++i) d.center[i] = c[i];
            d.radius = a.value("radius", 0.0f);
            d.height = a.value("height", 0.0f);
            out.areas.push_back(d);
        }
    }

    // --- icones (JSON) ---
    {
        std::string txt;
        if (readFile(data / "ui" / "icons.json", txt)) {
            json j = json::parse(txt, nullptr, false);
            if (!j.is_discarded()) {
                if (j.contains("skills")) out.skillIconCount = j["skills"].size();
                if (j.contains("items")) out.itemIconCount = j["items"].size();
            }
        }
    }

    // --- inimigos (.tres do Godot, leitura somente) ---
    for (auto& e : fs::directory_iterator(data / "enemies")) {
        if (e.path().extension() != ".tres") continue;
        std::string txt;
        if (!readFile(e.path(), txt)) return fail("nao leu " + e.path().string());
        std::map<std::string, std::map<std::string, std::string>> subs;
        auto r = parseTresResource(txt, &subs);
        if (!r.count("id")) continue;
        EnemyDef d;
        d.id = unquote(r["id"]);
        d.displayName = unquote(r["display_name"]);
        d.visualScene = unquote(r["visual_scene"]);
        if (r.count("xp_reward")) d.xpReward = std::stoi(r["xp_reward"]);
        if (r.count("attack_cooldown")) d.attackCooldown = std::stod(r["attack_cooldown"]);
        if (r.count("visual_height")) d.visualHeight = std::stod(r["visual_height"]);
        if (r.count("stats")) {  // SubResource("Resource_xxx")
            std::string v = r["stats"];
            size_t a = v.find('"'), b = v.rfind('"');
            auto it = subs.find(v.substr(a + 1, b - a - 1));
            if (it != subs.end()) {
                auto num = [&](const char* k) { return it->second.count(k) ? std::stod(it->second[k]) : 0.0; };
                d.maxHealth = num("max_health"); d.attackPower = num("attack_power");
                d.defense = num("defense"); d.moveSpeed = num("move_speed");
            }
        }
        if (r.count("visual_clips")) {
            json cj = json::parse(r["visual_clips"], nullptr, false);
            if (cj.is_object())
                for (auto& [k, v] : cj.items()) d.visualClips[k] = v.get<std::string>();
        }
        out.enemies.push_back(std::move(d));
    }
    std::sort(out.enemies.begin(), out.enemies.end(), [](auto& a, auto& b) { return a.id < b.id; });
    return true;
}

}  // namespace en
