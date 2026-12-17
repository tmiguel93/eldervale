#pragma once
// Carrega os dados de conteudo EXISTENTES do projeto Godot (data/): nao ha copia.
// JSON: classes, areas, ui/icons. .tres (formato texto do Godot): inimigos.
#include <map>
#include <string>
#include <vector>

namespace en {

struct ClassDef {
    std::string id, displayName, resourceKind;
    std::map<std::string, double> baseStats;
    std::map<std::string, std::string> skills;
};

struct EnemyDef {
    std::string id, displayName, visualScene;
    double maxHealth = 0, attackPower = 0, defense = 0, moveSpeed = 0;
    double attackCooldown = 0, visualHeight = 0;
    int xpReward = 0;
    std::map<std::string, std::string> visualClips;
};

struct AreaDef {
    std::string id, displayName;
    float center[3] = {0, 0, 0};
    float radius = 0, height = 0;
};

struct GameData {
    std::vector<ClassDef> classes;
    std::vector<EnemyDef> enemies;
    std::vector<AreaDef> areas;
    size_t skillIconCount = 0, itemIconCount = 0;

    const ClassDef* findClass(const std::string& id) const;
    const EnemyDef* findEnemy(const std::string& id) const;

    // root = raiz do repo (contem data/). Retorna false e preenche err em falha.
    static bool load(const std::string& root, GameData& out, std::string* err);
};

// Parser minimo de .tres (secao [resource] + [sub_resource]); chave -> texto bruto.
// Exposto para teste.
std::map<std::string, std::string> parseTresResource(const std::string& text,
                                                      std::map<std::string, std::map<std::string, std::string>>* subs);

}  // namespace en
