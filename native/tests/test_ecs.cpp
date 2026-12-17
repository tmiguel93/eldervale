#include "core/ecs.h"
#include "test_common.h"

using namespace en;
struct Vel { float x = 0, y = 0; };
struct Tag {};

int main() {
    Registry r;
    Entity a = r.create(), b = r.create(), c = r.create();
    CHECK(r.size() == 3);
    r.add<Transform>(a, {1, 2, 3, 0, 1});
    r.add<Transform>(b, {4, 5, 6, 0, 1});
    r.add<Vel>(b, {1, 1});
    r.add<Vel>(c, {2, 2});
    r.add<Tag>(b);
    CHECK(r.has<Transform>(a) && !r.has<Vel>(a));
    CHECK(r.get<Transform>(b)->x == 4);
    CHECK(r.count<Transform>() == 2 && r.count<Vel>() == 2);

    int n = 0;
    r.each<Transform, Vel>([&](Entity e, Transform& t, Vel& v) { ++n; CHECK(e == b); t.x += v.x; });
    CHECK(n == 1);
    CHECK(r.get<Transform>(b)->x == 5);
    n = 0;
    r.each<Transform, Vel, Tag>([&](Entity, Transform&, Vel&, Tag&) { ++n; });
    CHECK(n == 1);

    // destruir remove componentes (swap-remove mantem os demais validos)
    r.destroy(a);
    CHECK(!r.alive(a));
    CHECK(r.count<Transform>() == 1);
    CHECK(r.get<Transform>(b) && r.get<Transform>(b)->y == 5);
    CHECK(r.get<Transform>(a) == nullptr);

    // indice reutilizado com geracao nova: handle antigo morto
    Entity d = r.create();
    CHECK(d.index == a.index && d.gen != a.gen);
    CHECK(!r.alive(a) && r.alive(d));
    CHECK(!r.has<Transform>(a));

    r.remove<Vel>(b);
    CHECK(!r.has<Vel>(b) && r.count<Vel>() == 1);

    // carga: 10000 entidades
    Registry big;
    for (int i = 0; i < 10000; ++i) { Entity e = big.create(); big.add<Transform>(e, {float(i), 0, 0, 0, 1}); if (i % 2) big.add<Vel>(e, {1, 0}); }
    double sum = 0; int cnt = 0;
    big.each<Transform, Vel>([&](Entity, Transform& t, Vel&) { sum += t.x; ++cnt; });
    CHECK(cnt == 5000);
    CHECK(sum == 25000000.0);
    TEST_MAIN_END("test_ecs");
}
