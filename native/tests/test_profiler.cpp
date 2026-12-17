#include <cmath>
#include <nlohmann/json.hpp>

#include "core/profiler.h"
#include "test_common.h"

using namespace en;

int main() {
    Profiler p;
    double now = 0;
    p.setClock([&] { return now; });
    for (int f = 0; f < 10; ++f) {
        p.beginFrame();
        p.begin("fisica"); now += 2.0; p.end();
        p.begin("render");
        now += 1.0;
        p.begin("sombras"); now += 3.0; p.end();  // aninhado
        now += 1.0;
        p.end();
        p.begin("fisica"); now += 1.0; p.end();   // segunda chamada no mesmo frame soma
        p.count("draw_calls", 40);
        p.count("draw_calls", 2);
        p.count("triangulos", 1000.0 * (f + 1));
        now += 0.5;
        p.endFrame();
    }
    CHECK(p.frames() == 10);
    CHECK(std::fabs(p.avgMs("fisica") - 3.0) < 1e-9);
    CHECK(std::fabs(p.avgMs("render") - 5.0) < 1e-9);   // inclusivo: 1+3+1
    CHECK(std::fabs(p.avgMs("sombras") - 3.0) < 1e-9);
    CHECK(p.calls("fisica") == 20);
    CHECK(p.calls("render") == 10);
    CHECK(std::fabs(p.counterAvg("draw_calls") - 42.0) < 1e-9);
    CHECK(std::fabs(p.counterMax("triangulos") - 10000.0) < 1e-9);
    CHECK(std::fabs(p.counterAvg("triangulos") - 5500.0) < 1e-9);
    CHECK(std::fabs(p.frameAvgMs() - 8.5) < 1e-9);
    CHECK(std::fabs(p.framePercentileMs(0.95) - 8.5) < 1e-9);
    CHECK(p.avgMs("inexistente") == 0.0);

    p.setMeta("renderer", "teste");
    auto j = nlohmann::json::parse(p.toJson(), nullptr, false);
    CHECK(!j.is_discarded());
    CHECK(j["frames"] == 10);
    CHECK(j["systems"].contains("sombras"));
    CHECK(std::fabs(j["systems"]["fisica"]["avg_ms"].get<double>() - 3.0) < 1e-9);
    CHECK(j["counters"]["draw_calls"]["last"].get<double>() == 42.0);
    CHECK(j["meta"]["renderer"] == "teste");
    CHECK(p.writeJson("test_profiler_out.json"));

    // escopo RAII no relogio real: o tempo medido e > 0 e o JSON do global e valido
    Profiler& g = prof();
    g.beginFrame();
    { EN_PROF("raii"); volatile double s = 0; for (int i = 0; i < 200000; ++i) s += i; }
    g.endFrame();
    CHECK(g.calls("raii") == 1);
    CHECK(g.avgMs("raii") > 0.0);
    TEST_MAIN_END("test_profiler");
}
