#pragma once
// Perfilador simples: tempo acumulado por sistema (escopos aninhados permitidos), contadores por frame
// (draw calls, triangulos...) e exportacao em JSON. NAO e thread-safe: use so na thread principal.
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace en {

class Profiler {
public:
    Profiler();
    // Relogio injetavel (ms); o padrao e steady_clock. Util para testes deterministicos.
    void setClock(std::function<double()> nowMs) { clock_ = std::move(nowMs); }

    void beginFrame();
    void endFrame();
    void begin(const char* system);
    void end();
    // Contador do frame corrente (soma se chamado varias vezes no mesmo frame).
    void count(const char* name, double value);
    void setMeta(const std::string& key, const std::string& value) { meta_[key] = value; }

    uint64_t frames() const { return frames_; }
    // Medias por frame (so frames ja finalizados). 0 se o sistema nao existe.
    double avgMs(const std::string& system) const;
    double maxMs(const std::string& system) const;
    uint64_t calls(const std::string& system) const;
    double counterAvg(const std::string& name) const;
    double counterMax(const std::string& name) const;
    double frameAvgMs() const;
    double framePercentileMs(double p) const;  // p em [0,1]

    std::string toJson() const;
    bool writeJson(const std::string& path) const;
    void reset();

private:
    struct Sys { double sum = 0, maxFrame = 0, frameAcc = 0; uint64_t calls = 0; };
    struct Ctr { double sum = 0, maxFrame = 0, frameAcc = 0, last = 0; };
    struct Open { std::string name; double t0; };
    std::function<double()> clock_;
    std::map<std::string, Sys> sys_;
    std::map<std::string, Ctr> ctr_;
    std::map<std::string, std::string> meta_;
    std::vector<Open> stack_;
    std::vector<double> frameMs_;
    double frameT0_ = 0;
    uint64_t frames_ = 0;
    bool inFrame_ = false;
};

Profiler& prof();  // instancia global

struct ProfScope {
    explicit ProfScope(const char* n) : p_(prof()) { p_.begin(n); }
    ~ProfScope() { p_.end(); }
    Profiler& p_;
};
#define EN_PROF_CAT2(a, b) a##b
#define EN_PROF_CAT(a, b) EN_PROF_CAT2(a, b)
#define EN_PROF(name) ::en::ProfScope EN_PROF_CAT(en_prof_scope_, __LINE__)(name)

}  // namespace en
