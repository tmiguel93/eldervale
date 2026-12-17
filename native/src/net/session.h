#pragma once
// Servidor e cliente minimos sobre ENet (protocolo v2). Sem logica de jogo: o servidor so valida, autentica (hello/ticket),
// limita taxa e entrega inputs validados; o chamador (futuro servidor autoritativo, Fase 3) alimenta snapshots/eventos.
// Tudo e single-thread: o chamador chama poll() no seu laco. Nao pertence a Vercel (UDP realtime).
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "net/protocol.h"

namespace en::net {

struct ServerConfig {
    std::string bindHost = "127.0.0.1";   // "" = todas as interfaces
    uint16_t port = kDefaultPort;         // 0 nao e aceito pelo ENet: use uma porta real
    int maxPlayers = 4;
    int tickRate = 30;
    uint32_t sessionSeed = 1;
    bool requireTicket = false;           // com backend o ticket e OBRIGATORIO (reject 5 se vazio)
    std::function<bool(const std::string&)> ticketValidator;  // opcional: false => reject 5 (nunca logar o ticket)
    int helloTimeoutMs = 5000;            // peer sem hello valido neste prazo e desconectado
    int abuseLimit = 8;                   // descartes invalidos antes de reject(4)
};

struct ServerStats {
    uint64_t packetsIn = 0, bytesIn = 0, packetsOut = 0, bytesOut = 0;
    uint64_t inputsAccepted = 0, inputsStale = 0, malformed = 0, rateLimited = 0, rejected = 0, snapshotsSent = 0, snapshotPartsSent = 0;
    int maxSnapshotPacketBytes = 0;
};

class Server {
public:
    Server();
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    bool start(const ServerConfig& cfg, std::string* err = nullptr);
    void stop();
    bool running() const;
    // Processa eventos de rede por ate timeoutMs (0 = nao bloqueia).
    void poll(int timeoutMs = 0);

    // Callbacks (opcionais). playerId e o id de sessao atribuido no welcome (1, 2, ...).
    std::function<void(uint32_t playerId, const std::string& name)> onJoined;
    std::function<void(uint32_t playerId)> onLeft;
    std::function<void(uint32_t playerId, const Input& validated)> onInput;  // move ja clampado, yaw normalizado

    int playerCount() const;
    std::vector<uint32_t> playerIds() const;
    uint32_t lastInputSeq(uint32_t playerId) const;
    bool hasCompactCap(uint32_t playerId) const;

    // Envia o snapshot (particionado, <= 1200 B de blob por parte) so a quem declarou CAP_SNAPSHOT_COMPACT.
    // O cliente nativo e sempre compacto; o formato legado (Dictionary/Variant) nao existe neste transporte.
    bool sendSnapshot(uint32_t playerId, uint32_t serverTick, const std::vector<Entity>& entities);
    bool sendEvent(uint32_t playerId, const Event& ev);
    void broadcastEvent(const Event& ev);
    void kick(uint32_t playerId);
    const ServerStats& stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class Client {
public:
    enum class State { kIdle, kConnecting, kAwaitWelcome, kWelcomed, kRejected, kDisconnected };
    Client();
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // Inicia a conexao; o hello e enviado assim que o ENet conectar. Se hello.version != 2 o servidor rejeita (teste).
    bool connect(const std::string& host, uint16_t port, const Hello& hello, std::string* err = nullptr);
    void disconnect();
    void poll(int timeoutMs = 0);

    State state() const;
    const Welcome& welcome() const;
    const RejectMsg& rejection() const;
    bool sendInput(const Input& in);
    bool sendPing(uint32_t clientTimeMs);
    bool sendCaps(uint32_t caps);

    // Snapshots completos e ordenados por tick (so entrega com todas as partes).
    struct Snapshot { uint32_t serverTick = 0, lastInputSeq = 0; std::vector<Entity> entities; };
    std::deque<Snapshot>& snapshots();
    std::deque<Event>& events();
    std::deque<uint32_t>& pongs();
    const SnapshotAssembler& assembler() const;
    int maxPacketBytesSeen() const;
    bool autoCaps = true;   // envia c_caps(CAP_SNAPSHOT_COMPACT) ao receber o welcome

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace en::net
