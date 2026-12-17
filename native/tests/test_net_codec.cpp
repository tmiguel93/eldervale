// Testes do protocolo v2 (sem rede): round-trip de mensagens, validacao, snapshot compacto E5.7 e assembler.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

#include "net/protocol.h"
#include "test_common.h"

using namespace en::net;

static std::vector<Entity> makeEntities(int n, uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> pos(-60.f, 60.f), yaw(-3.14f, 3.14f);
    std::vector<Entity> v;
    static const char* types[] = {"warrior", "melee_grunt", "ranged_archer", "boss_troll", "potion_health"};
    static const char* atks[] = {"slam", "cleave", "roar_big"};
    for (int i = 0; i < n; ++i) {
        Entity e;
        e.id = uint32_t(1 + i * 7);
        e.kind = uint8_t(i % 5 == 0 ? kKindPlayer : (i % 7 == 0 ? kKindPickup : kKindEnemy));
        e.type = types[e.kind == kKindPlayer ? 0 : (e.kind == kKindPickup ? 4 : 1 + i % 3)];
        e.state = uint8_t(i % 5);
        e.x = pos(rng); e.y = float(i % 3) * 0.5f; e.z = pos(rng);
        e.yaw = yaw(rng);
        e.maxHp = 100.f + float(i);
        e.hp = (i % 3 == 0) ? e.maxHp : float(1 + i % 90);
        if (e.kind == kKindEnemy && i % 2 == 0) { e.phase = i % 4; e.atk = atks[i % 3]; }
        if (e.kind == kKindPickup) e.qty = 1 + i % 50;
        v.push_back(e);
    }
    return v;
}

int main() {
    // ---------------- mensagens ----------------
    {
        Hello h; h.build = "0.4.2"; h.name = "Aria"; h.ticket = "abc.def_ghi-123";
        auto b = encode(h);
        Hello o;
        CHECK(decode(b.data(), b.size(), o));
        CHECK(o.version == 2 && o.build == "0.4.2" && o.name == "Aria" && o.ticket == h.ticket);
        CHECK(!decode(b.data(), b.size() - 1, o));                       // truncado
        auto c = b; c.push_back(0); CHECK(!decode(c.data(), c.size(), o)); // byte sobrando
        Welcome w{7, 30, 123456u};
        auto wb = encode(w); Welcome wo;
        CHECK(decode(wb.data(), wb.size(), wo) && wo.playerId == 7 && wo.tickRate == 30 && wo.sessionSeed == 123456u);
        RejectMsg r{1, "versao"}; auto rb = encode(r); RejectMsg ro;
        CHECK(decode(rb.data(), rb.size(), ro) && ro.code == 1 && ro.message == "versao");
        Input in{42, 0.5f, -0.25f, 1.5f, 9, 777}; auto ib = encode(in); Input io;
        CHECK(decode(ib.data(), ib.size(), io) && io.seq == 42 && io.moveX == 0.5f && io.moveY == -0.25f && io.yaw == 1.5f && io.actions == 9 && io.clientTick == 777);
        CHECK(!decode(ib.data(), ib.size() - 2, io));
        uint32_t caps; auto cb = encodeCaps(1); CHECK(decodeCaps(cb.data(), cb.size(), caps) && caps == 1);
        Event ev; ev.eventId = 5; ev.kind = 3; ev.data = {1, 2, 3, 4}; auto eb = encode(ev); Event eo;
        CHECK(decode(eb.data(), eb.size(), eo) && eo.eventId == 5 && eo.kind == 3 && eo.data == ev.data);
        uint32_t ms; auto pb = encodePing(99); CHECK(decodeTimeMsg(pb.data(), pb.size(), Msg::kPing, ms) && ms == 99);
        CHECK(!decodeTimeMsg(pb.data(), pb.size(), Msg::kPong, ms));     // tipo trocado
        CHECK(!decode(ib.data(), ib.size(), h));                          // tipo errado
    }
    // ---------------- validacao ----------------
    {
        Hello h; h.name = "Aria_1 x"; CHECK(validateHello(h).code == 0);
        h.version = 1; CHECK(validateHello(h).code == kRejectVersion);
        h.version = 3; CHECK(validateHello(h).code == kRejectVersion);
        h.version = 2; h.name = ""; CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.name = "   "; CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.name = std::string(25, 'a'); CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.name = std::string(24, 'a'); CHECK(validateHello(h).code == 0);
        h.name = "bad<name>"; CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.name = "ok"; h.build = std::string(33, 'b'); CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.build = std::string(32, 'b'); CHECK(validateHello(h).code == 0);
        h.ticket = std::string(1024, 'a'); CHECK(validateHello(h).code == 0);
        h.ticket = std::string(1025, 'a'); CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.ticket = "a b"; CHECK(validateHello(h).code == kRejectInvalidPayload);
        h.ticket = "a/b"; CHECK(validateHello(h).code == kRejectInvalidPayload);
        CHECK(validateCaps(0) && validateCaps(0xFFFF) && !validateCaps(0x10000));

        Input in{5, 3.f, 4.f, 7.5f, 1, 0};
        auto c = validateInput(in, 4);
        CHECK(c.code == 0 && std::fabs(std::sqrt(c.moveX * c.moveX + c.moveY * c.moveY) - 1.0f) < 1e-4f);
        CHECK(c.yaw >= -3.14159274f && c.yaw < 3.14159274f && std::fabs(c.yaw - (7.5f - 6.2831853f)) < 1e-4f);
        in = {5, 0.5f, 0.5f, 0, 1, 0}; c = validateInput(in, 4);
        CHECK(c.code == 0 && c.moveX == 0.5f);                            // dentro da tolerancia: intacto
        CHECK(validateInput(in, 5).stale && validateInput(in, 9).stale);
        in.actions = 16; CHECK(validateInput(in, 0).code == kRejectInvalidPayload);
        in.actions = 1; in.moveX = NAN; CHECK(validateInput(in, 0).code == kRejectInvalidPayload);
        in.moveX = 0; in.yaw = INFINITY; CHECK(validateInput(in, 0).code == kRejectInvalidPayload);
        in.yaw = 1001.f; CHECK(validateInput(in, 0).code == kRejectInvalidPayload);
    }
    // ---------------- snapshot compacto ----------------
    {
        auto ents = makeEntities(200, 7);
        auto er = encodeSnapshot(ents);
        CHECK(er.skipped == 0 && er.encoded == 200);
        CHECK(er.parts.size() >= 3 && er.parts.size() <= size_t(kMaxSnapshotParts));
        size_t maxBlob = 0, total = 0;
        for (auto& p : er.parts) { maxBlob = std::max(maxBlob, p.size()); total += p.size(); }
        std::printf("  200 entidades: %zu partes, maior blob %zu B, %.1f B/entidade\n", er.parts.size(), maxBlob, double(total) / 200);
        CHECK(maxBlob <= size_t(kMaxPartBytes));
        // round-trip com as tolerancias documentadas (1 cm; yaw 4,8e-5 rad)
        std::vector<Entity> back;
        for (auto& p : er.parts) {
            auto d = decodeSnapshotPart(p.data(), p.size());
            CHECK_MSG(d.ok, "%s", d.error.c_str());
            back.insert(back.end(), d.entities.begin(), d.entities.end());
        }
        CHECK(back.size() == 200);
        int bad = 0;
        for (auto& e : ents) {
            const Entity* g = nullptr;
            for (auto& b : back) if (b.id == e.id) g = &b;
            if (!g) { ++bad; continue; }
            double dx = g->x - e.x, dy = g->y - e.y, dz = g->z - e.z;
            double dyaw = std::fabs(std::remainder(double(g->yaw) - e.yaw, 6.283185307179586));
            if (std::sqrt(dx * dx + dy * dy + dz * dz) > 0.0087 + 1e-4 || dyaw > 5e-5 || g->kind != e.kind || g->type != e.type ||
                g->state != e.state || std::fabs(g->maxHp - std::round(e.maxHp)) > 0.01 || std::fabs(g->hp - std::round(e.hp)) > 0.01 ||
                g->phase != e.phase || g->atk != e.atk || g->qty != e.qty) ++bad;
        }
        CHECK_MSG(bad == 0, "%d entidades divergentes", bad);
        // hp > 0 nunca vira 0; posicao larga (> 327 m da base) e float exato
        Entity a; a.id = 1; a.type = "warrior"; a.hp = 0.2f; a.maxHp = 50; a.x = 0; a.z = 0;
        Entity b = a; b.id = 2; b.x = 5000.f; b.z = -4000.5f; b.hp = 0.f;
        auto r2 = encodeSnapshot({a, b});
        auto d2 = decodeSnapshotPart(r2.parts[0].data(), r2.parts[0].size());
        CHECK(d2.ok && d2.entities.size() == 2);
        CHECK(d2.entities[0].hp == 1.0f);       // 0,2 -> 1 (vivo preservado)
        CHECK(d2.entities[1].hp == 0.0f);
        CHECK(d2.entities[1].x == 5000.f && d2.entities[1].z == -4000.5f);
        // invalidas sao puladas
        Entity nan = a; nan.id = 3; nan.x = NAN; Entity nonascii = a; nonascii.id = 4; nonascii.type = "a b";
        Entity pk = a; pk.id = 5; pk.kind = kKindPickup; pk.qty = 0;
        auto r3 = encodeSnapshot({a, nan, nonascii, pk});
        CHECK(r3.skipped == 3 && r3.encoded == 1);
        // lista vazia -> 1 parte vazia valida
        auto r4 = encodeSnapshot({});
        CHECK(r4.parts.size() == 1);
        auto d4 = decodeSnapshotPart(r4.parts[0].data(), r4.parts[0].size());
        CHECK(d4.ok && d4.entities.empty());
        // decodificacao estrita: qualquer truncamento e byte sobrando falham
        auto& blob = er.parts[0];
        int accepted = 0;
        for (size_t n = 0; n < blob.size(); ++n) if (decodeSnapshotPart(blob.data(), n).ok) ++accepted;
        CHECK_MSG(accepted == 0, "%d truncamentos aceitos", accepted);
        auto extra = blob; extra.push_back(0); CHECK(!decodeSnapshotPart(extra.data(), extra.size()).ok);
        auto fmt = blob; fmt[0] = 2; CHECK(!decodeSnapshotPart(fmt.data(), fmt.size()).ok);
        // fuzz: bytes aleatorios nunca travam e (na pratica) nao decodificam
        std::mt19937 rng(99);
        int fuzzOk = 0;
        for (int i = 0; i < 2000; ++i) {
            std::vector<uint8_t> junk(1 + rng() % 200);
            for (auto& c : junk) c = uint8_t(rng());
            junk[0] = 1;
            if (decodeSnapshotPart(junk.data(), junk.size()).ok) ++fuzzOk;
        }
        std::printf("  fuzz: %d/2000 blobs aleatorios aceitos (devem ser raros)\n", fuzzOk);
        CHECK(fuzzOk < 20);
        // flags reservadas / kind invalido / id repetido
        Entity one = a;
        auto p1 = encodeSnapshot({one}).parts[0];
        // localiza o byte de flags: 1 + 1 + (1+7) + 12 + 1 = indice 23 ("warrior" = 7 B)
        size_t fi = 1 + 1 + 1 + 7 + 12 + 1;
        auto rf = p1; rf[fi] |= 0x20; CHECK(!decodeSnapshotPart(rf.data(), rf.size()).ok);
        auto rk = p1; rk[fi] = uint8_t((rk[fi] & ~3) | 0); CHECK(!decodeSnapshotPart(rk.data(), rk.size()).ok);
        Entity dup = a;
        auto pd = encodeSnapshot({a, dup}).parts[0];
        CHECK(!decodeSnapshotPart(pd.data(), pd.size()).ok);
    }
    // ---------------- MTU dos pacotes ----------------
    {
        auto ents = makeEntities(256, 3);
        auto er = encodeSnapshot(ents);
        size_t maxPkt = 0;
        for (size_t i = 0; i < er.parts.size(); ++i) {
            SnapshotPart sp{10, 5, uint8_t(i), uint8_t(er.parts.size()), er.parts[i]};
            auto pkt = encode(sp);
            maxPkt = std::max(maxPkt, pkt.size());
            SnapshotPart back;
            CHECK(decode(pkt.data(), pkt.size(), back) && back.blob == er.parts[i] && back.part == i);
        }
        std::printf("  maior pacote de snapshot: %zu B (MTU de payload %d)\n", maxPkt, kMtuPayload);
        CHECK(maxPkt <= size_t(kMtuPayload) && maxPkt <= 1211);
        SnapshotPart big{1, 1, 0, 1, std::vector<uint8_t>(kMtuPayload, 1)};
        auto bp = encode(big); SnapshotPart o;
        CHECK(!decode(bp.data(), bp.size(), o));                          // acima do MTU: recusado
        SnapshotPart badIdx{1, 1, 3, 2, {1, 0}};
        auto bi = encode(badIdx); CHECK(!decode(bi.data(), bi.size(), o)); // part >= parts
    }
    // ---------------- assembler ----------------
    {
        auto ents = makeEntities(150, 11);
        auto er = encodeSnapshot(ents);
        const uint8_t n = uint8_t(er.parts.size());
        CHECK(n >= 2);
        auto mk = [&](uint32_t tick, int i) { return SnapshotPart{tick, 9, uint8_t(i), n, er.parts[size_t(i)]}; };
        SnapshotAssembler as;
        uint32_t tick = 0, seq = 0; std::vector<Entity> out;
        // ordem livre
        bool done = false;
        for (int i = n - 1; i >= 0; --i) done = as.push(mk(100, i), tick, seq, out);
        CHECK(done && tick == 100 && seq == 9 && out.size() == 150);
        // duplicata e tick velho
        CHECK(!as.push(mk(100, 0), tick, seq, out) && as.partsStale > 0);
        CHECK(!as.push(mk(99, 0), tick, seq, out));
        // parte perdida: nunca entrega pela metade
        for (int i = 1; i < n; ++i) CHECK(!as.push(mk(101, i), tick, seq, out));
        CHECK(!as.push(mk(101, 1), tick, seq, out) && as.partsDuplicate == 1);
        // 5 montagens incompletas: a mais antiga e descartada
        for (uint32_t t = 110; t < 115; ++t) as.push(mk(t, 0), tick, seq, out);
        CHECK(as.droppedIncomplete >= 1);
        // parts divergentes entre partes do mesmo tick
        SnapshotPart d1 = mk(200, 0); SnapshotPart d2 = mk(200, 1); d2.lastInputSeq = 77;
        as.push(d1, tick, seq, out); CHECK(!as.push(d2, tick, seq, out) && as.partsMalformed >= 1);
    }
    TEST_MAIN_END("net_codec");
}
