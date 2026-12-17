#include "core/profiler.h"

#include <algorithm>
#include <chrono>
#include <fstream>

#include <nlohmann/json.hpp>

namespace en {

static double steadyMs() {
    using C = std::chrono::steady_clock;
    return std::chrono::duration<double, std::milli>(C::now().time_since_epoch()).count();
}

Profiler::Profiler() : clock_(steadyMs) {}

Profiler& prof() {
    static Profiler p;
    return p;
}

void Profiler::beginFrame() {
    frameT0_ = clock_();
    inFrame_ = true;
    stack_.clear();
    for (auto& [k, s] : sys_) s.frameAcc = 0;
    for (auto& [k, c] : ctr_) c.frameAcc = 0;
}

void Profiler::endFrame() {
    if (!inFrame_) return;
    inFrame_ = false;
    frameMs_.push_back(clock_() - frameT0_);
    ++frames_;
    for (auto& [k, s] : sys_) { s.sum += s.frameAcc; s.maxFrame = std::max(s.maxFrame, s.frameAcc); }
    for (auto& [k, c] : ctr_) { c.sum += c.frameAcc; c.maxFrame = std::max(c.maxFrame, c.frameAcc); c.last = c.frameAcc; }
}

void Profiler::begin(const char* system) { stack_.push_back({system, clock_()}); }

void Profiler::end() {
    if (stack_.empty()) return;
    Open o = std::move(stack_.back());
    stack_.pop_back();
    Sys& s = sys_[o.name];
    s.frameAcc += clock_() - o.t0;
    ++s.calls;
}

void Profiler::count(const char* name, double v) { ctr_[name].frameAcc += v; }

double Profiler::avgMs(const std::string& n) const {
    auto it = sys_.find(n);
    return (it == sys_.end() || frames_ == 0) ? 0.0 : it->second.sum / double(frames_);
}
double Profiler::maxMs(const std::string& n) const { auto it = sys_.find(n); return it == sys_.end() ? 0.0 : it->second.maxFrame; }
uint64_t Profiler::calls(const std::string& n) const { auto it = sys_.find(n); return it == sys_.end() ? 0 : it->second.calls; }
double Profiler::counterAvg(const std::string& n) const {
    auto it = ctr_.find(n);
    return (it == ctr_.end() || frames_ == 0) ? 0.0 : it->second.sum / double(frames_);
}
double Profiler::counterMax(const std::string& n) const { auto it = ctr_.find(n); return it == ctr_.end() ? 0.0 : it->second.maxFrame; }
double Profiler::frameAvgMs() const {
    if (frameMs_.empty()) return 0;
    double s = 0;
    for (double v : frameMs_) s += v;
    return s / double(frameMs_.size());
}
double Profiler::framePercentileMs(double p) const {
    if (frameMs_.empty()) return 0;
    std::vector<double> v = frameMs_;
    std::sort(v.begin(), v.end());
    size_t i = size_t(std::clamp(p, 0.0, 1.0) * double(v.size() - 1) + 0.5);
    return v[i];
}

std::string Profiler::toJson() const {
    nlohmann::json j;
    j["frames"] = frames_;
    j["frame_ms"] = {{"avg", frameAvgMs()}, {"p50", framePercentileMs(0.5)}, {"p95", framePercentileMs(0.95)},
                     {"max", framePercentileMs(1.0)}};
    nlohmann::json systems = nlohmann::json::object(), counters = nlohmann::json::object();
    for (auto& [k, s] : sys_)
        systems[k] = {{"avg_ms", frames_ ? s.sum / double(frames_) : 0.0}, {"max_ms", s.maxFrame}, {"calls", s.calls}};
    for (auto& [k, c] : ctr_)
        counters[k] = {{"avg", frames_ ? c.sum / double(frames_) : 0.0}, {"max", c.maxFrame}, {"last", c.last}};
    j["systems"] = systems;
    j["counters"] = counters;
    j["meta"] = meta_;
    return j.dump(2);
}

bool Profiler::writeJson(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << toJson() << "\n";
    return bool(f);
}

void Profiler::reset() {
    sys_.clear(); ctr_.clear(); stack_.clear(); frameMs_.clear();
    frames_ = 0; inFrame_ = false;
}

}  // namespace en
