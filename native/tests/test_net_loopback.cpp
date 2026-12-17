// Loopback ENet real (UDP em 127.0.0.1, mesmo processo): handshake, versao errada, nome invalido, servidor cheio, ticket,
// inputs (clamp/stale/abuso), snapshots particionados <= MTU, ping/pong, eventos.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>
#include <unistd.h>

#include <enet/enet.h>

#include "net/session.h"
#include "test_common.h"

using namespace en::net;

static uint16_t basePort() { return uint16_t(30000 + (getpid() % 20000)); }

static bool pumpUntil(Server& s, std::vector<Client*> cs, const std::function<bool()>& cond, int timeoutMs = 3000) {
    auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() < timeoutMs) {
        s.poll(1);
        for (auto* c : cs) c->poll(0);
        if (cond()) return true;
    }
    return false;
}

static Hello hello(const char* name, int version = 2, const char* ticket = "") {
    Hello h; h.version = version; h.build = "test"; h.name = name; h.ticket = ticket; return h;
}

int main() {
    const uint16_t port = basePort();
    // ===================================================== servidor 1: max 2 jogadores, sem ticket
    {
        Server srv;
        ServerConfig cfg; cfg.port = port; cfg.maxPlayers = 2; cfg.tickRate = 30; cfg.sessionSeed = 0xC0FFEEu; cfg.abuseLimit = 3;
        std::string err;
        CHECK_MSG(srv.start(cfg, &err), "%s", err.c_str());
        std::vector<Input> inputs; std::vector<uint32_t> joined, left;
        srv.onInput = [&](uint32_t, const Input& i) { inputs.push_back(i); };
        srv.onJoined = [&](uint32_t id, const std::string&) { joined.push_back(id); };
        srv.onLeft = [&](uint32_t id) { left.push_back(id); };

        // --- versao errada ---
        {
            Client c; CHECK(c.connect("127.0.0.1", port, hello("Old", 1)));
            CHECK(pumpUntil(srv, {&c}, [&] { return c.state() == Client::State::kRejected; }));
            CHECK(c.rejection().code == kRejectVersion);
            CHECK(srv.playerCount() == 0);
            std::printf("  versao errada: reject(%d) \"%s\"\n", c.rejection().code, c.rejection().message.c_str());
        }
        // --- nome invalido ---
        {
            Client c; CHECK(c.connect("127.0.0.1", port, hello("bad<name>")));
            CHECK(pumpUntil(srv, {&c}, [&] { return c.state() == Client::State::kRejected; }));
            CHECK(c.rejection().code == kRejectInvalidPayload);
        }
        // --- jogador A: caminho feliz ---
        Client a;
        CHECK(a.connect("127.0.0.1", port, hello("Aria")));
        CHECK(pumpUntil(srv, {&a}, [&] { return a.state() == Client::State::kWelcomed; }));
        CHECK(a.welcome().playerId == 1 && a.welcome().tickRate == 30 && a.welcome().sessionSeed == 0xC0FFEEu);
        CHECK(pumpUntil(srv, {&a}, [&] { return srv.hasCompactCap(1); }));   // c_caps automatico
        CHECK(joined.size() == 1 && joined[0] == 1);

        // inputs: clamp, yaw normalizado, stale descartado, ordem
        Input in; in.seq = 1; in.moveX = 3; in.moveY = 4; in.yaw = 7.5f; in.actions = kActionAttack | kActionDodge; in.clientTick = 10;
        CHECK(a.sendInput(in));
        in.seq = 2; in.moveX = 0.5f; in.moveY = 0; in.yaw = 0.1f; in.actions = 0; CHECK(a.sendInput(in));
        CHECK(pumpUntil(srv, {&a}, [&] { return inputs.size() >= 2; }));
        CHECK(inputs.size() == 2);
        if (inputs.size() >= 2) {
            float len = std::sqrt(inputs[0].moveX * inputs[0].moveX + inputs[0].moveY * inputs[0].moveY);
            CHECK(std::fabs(len - 1.0f) < 1e-4f);
            CHECK(std::fabs(inputs[0].yaw - (7.5f - 6.2831853f)) < 1e-4f);
            CHECK(inputs[0].actions == 9 && inputs[1].seq == 2);
        }
        in.seq = 2; CHECK(a.sendInput(in));                                  // repetido (stale)
        in.seq = 1; CHECK(a.sendInput(in));                                  // antigo (stale)
        pumpUntil(srv, {&a}, [&] { return false; }, 150);
        CHECK(inputs.size() == 2);
        CHECK(srv.stats().inputsStale == 2);
        CHECK(srv.lastInputSeq(1) == 2);

        // ping/pong
        CHECK(a.sendPing(12345));
        CHECK(pumpUntil(srv, {&a}, [&] { return !a.pongs().empty(); }));
        CHECK(!a.pongs().empty() && a.pongs().front() == 12345);

        // snapshot grande: 220 entidades (varias partes), tudo <= MTU
        std::vector<Entity> ents;
        for (int i = 0; i < 220; ++i) {
            Entity e; e.id = uint32_t(100 + i); e.kind = (i % 4 == 0) ? kKindPlayer : kKindEnemy; e.type = (i % 4 == 0) ? "warrior" : "melee_grunt";
            e.x = float(i % 50) - 25.f; e.y = 0; e.z = float(i / 50) * 3.f; e.yaw = float(i) * 0.01f; e.maxHp = 100; e.hp = float(50 + i % 50);
            if (e.kind == kKindEnemy && i % 3 == 0) { e.phase = 1; e.atk = "slam"; }
            ents.push_back(e);
        }
        CHECK(srv.sendSnapshot(1, 500, ents));
        CHECK(pumpUntil(srv, {&a}, [&] { return !a.snapshots().empty(); }));
        if (!a.snapshots().empty()) {
            auto& s = a.snapshots().front();
            CHECK(s.serverTick == 500 && s.lastInputSeq == 2 && s.entities.size() == 220);
            double worst = 0;
            for (auto& e : s.entities) {
                const Entity& o = ents[e.id - 100];
                worst = std::max<double>(worst, std::fabs(e.x - o.x) + std::fabs(e.z - o.z));
                CHECK(e.type == o.type && e.phase == o.phase && e.atk == o.atk);
            }
            CHECK(worst < 0.02);
        }
        std::printf("  snapshot: %llu partes, maior pacote servidor %d B, maior pacote cliente %d B (MTU %d)\n",
                    (unsigned long long)srv.stats().snapshotPartsSent, srv.stats().maxSnapshotPacketBytes, a.maxPacketBytesSeen(), kMtuPayload);
        CHECK(srv.stats().snapshotPartsSent >= 2);
        CHECK(srv.stats().maxSnapshotPacketBytes <= kMtuPayload && a.maxPacketBytesSeen() <= kMtuPayload);

        // eventos: id crescente, repetidos ignorados
        Event ev; ev.eventId = 1; ev.kind = 3; ev.data = {9, 9};
        srv.sendEvent(1, ev); srv.sendEvent(1, ev); ev.eventId = 2; srv.broadcastEvent(ev);
        CHECK(pumpUntil(srv, {&a}, [&] { return a.events().size() >= 2; }));
        pumpUntil(srv, {&a}, [&] { return false; }, 100);
        CHECK(a.events().size() == 2);

        // --- jogador B + servidor cheio para C ---
        Client b; CHECK(b.connect("127.0.0.1", port, hello("Bjorn")));
        CHECK(pumpUntil(srv, {&a, &b}, [&] { return b.state() == Client::State::kWelcomed; }));
        CHECK(b.welcome().playerId == 2);
        Client c; CHECK(c.connect("127.0.0.1", port, hello("Cora")));
        CHECK(pumpUntil(srv, {&a, &b, &c}, [&] { return c.state() == Client::State::kRejected; }));
        CHECK(c.rejection().code == kRejectServerFull);
        CHECK(srv.playerCount() == 2);

        // snapshot nao vai a quem nao declarou a capacidade (b zera caps)
        CHECK(b.sendCaps(0));
        pumpUntil(srv, {&a, &b}, [&] { return !srv.hasCompactCap(2); });
        CHECK(!srv.hasCompactCap(2) && !srv.sendSnapshot(2, 501, ents));

        // --- abuso: inputs invalidos (NaN) repetidos => reject(4) e desconexao ---
        in.seq = 100; in.moveX = NAN; in.moveY = 0;
        for (int i = 0; i < 6; ++i) { in.seq = uint32_t(100 + i); a.sendInput(in); }
        CHECK(pumpUntil(srv, {&a, &b}, [&] { return a.state() == Client::State::kRejected; }));
        CHECK(a.rejection().code == kRejectRateLimit);
        CHECK(pumpUntil(srv, {&a, &b}, [&] { return srv.playerCount() == 1; }));
        CHECK(left.size() == 1 && left[0] == 1);
        std::printf("  stats: in=%llu pkts, malformed=%llu, rejected=%llu\n", (unsigned long long)srv.stats().packetsIn,
                    (unsigned long long)srv.stats().malformed, (unsigned long long)srv.stats().rejected);
        b.disconnect();
        pumpUntil(srv, {}, [&] { return srv.playerCount() == 0; });
        CHECK(srv.playerCount() == 0);
        srv.stop();
    }
    // ===================================================== servidor 2: ticket obrigatorio
    {
        Server srv;
        ServerConfig cfg; cfg.port = uint16_t(port + 1); cfg.requireTicket = true;
        cfg.ticketValidator = [](const std::string& t) { return t == "good.ticket-1"; };
        CHECK(srv.start(cfg));
        Client c1; CHECK(c1.connect("127.0.0.1", cfg.port, hello("NoTicket")));
        CHECK(pumpUntil(srv, {&c1}, [&] { return c1.state() == Client::State::kRejected; }));
        CHECK(c1.rejection().code == kRejectNotAuthenticated);
        Client c2; CHECK(c2.connect("127.0.0.1", cfg.port, hello("Wrong", 2, "bad.ticket")));
        CHECK(pumpUntil(srv, {&c2}, [&] { return c2.state() == Client::State::kRejected; }));
        CHECK(c2.rejection().code == kRejectNotAuthenticated);
        CHECK(c2.rejection().message.find("bad") == std::string::npos);        // o ticket nunca e ecoado
        Client c3; CHECK(c3.connect("127.0.0.1", cfg.port, hello("Right", 2, "good.ticket-1")));
        CHECK(pumpUntil(srv, {&c3}, [&] { return c3.state() == Client::State::kWelcomed; }));
        Client c4; CHECK(c4.connect("127.0.0.1", cfg.port, hello("Bad", 2, "tick et")));   // charset invalido
        CHECK(pumpUntil(srv, {&c4}, [&] { return c4.state() == Client::State::kRejected; }));
        CHECK(c4.rejection().code == kRejectInvalidPayload);
        srv.stop();
    }
    // ===================================================== peer mudo: timeout de hello (cliente ENet cru que nunca fala)
    {
        Server srv;
        ServerConfig cfg; cfg.port = uint16_t(port + 2); cfg.helloTimeoutMs = 300;
        CHECK(srv.start(cfg));
        CHECK(enet_initialize() == 0);
        ENetHost* raw = enet_host_create(nullptr, 1, kChannelCount, 0, 0);
        ENetAddress addr{}; addr.port = cfg.port; enet_address_set_host(&addr, "127.0.0.1");
        ENetPeer* pr = enet_host_connect(raw, &addr, kChannelCount, 0);
        CHECK(raw && pr);
        bool connected = false, dropped = false;
        auto t0 = std::chrono::steady_clock::now();
        while (!dropped && std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() < 3000) {
            srv.poll(1);
            ENetEvent ev;
            while (enet_host_service(raw, &ev, 0) > 0) {
                if (ev.type == ENET_EVENT_TYPE_CONNECT) connected = true;
                if (ev.type == ENET_EVENT_TYPE_DISCONNECT) dropped = true;
            }
        }
        CHECK(connected && dropped);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  peer mudo derrubado apos ~%lld ms (timeout 300)\n", (long long)ms);
        enet_host_destroy(raw);
        srv.stop();
        enet_deinitialize();
    }
    TEST_MAIN_END("net_loopback");
}
