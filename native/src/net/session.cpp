#include "net/session.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <enet/enet.h>

namespace en::net {
namespace {

int g_enetRefs = 0;
bool enetAcquire() {
    if (g_enetRefs == 0 && enet_initialize() != 0) return false;
    ++g_enetRefs;
    return true;
}
void enetRelease() { if (--g_enetRefs == 0) enet_deinitialize(); }

struct Bucket {   // token bucket (RateLimiter do GDScript)
    float rate, burst, tokens;
    int64_t last = -1;
    Bucket(float r = 1, int b = 1) : rate(r), burst(float(b)), tokens(float(b)) {}
    bool allow(int64_t now) {
        if (last >= 0 && now > last) tokens = std::min(burst, tokens + float(now - last) * 0.001f * rate);
        if (last < 0 || now > last) last = now;
        if (tokens >= 1.0f) { tokens -= 1.0f; return true; }
        return false;
    }
};

ENetPacket* makePacket(const std::vector<uint8_t>& d, bool reliable) {
    return enet_packet_create(d.data(), d.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0u);
}

}  // namespace

// ============================================================== Server
struct Server::Impl {
    struct PeerState {
        ENetPeer* peer = nullptr;
        uint32_t playerId = 0;
        bool welcomed = false, closing = false;
        std::string name;
        uint32_t caps = 0;
        int64_t lastSeq = -1;
        int abuse = 0;
        int64_t connectedAt = 0;
        Bucket input{70.0f, 20}, ping{4.0f, 8}, caps_{1.0f, 3};
    };
    ServerConfig cfg;
    ENetHost* host = nullptr;
    std::map<ENetPeer*, PeerState> peers;
    std::map<uint32_t, ENetPeer*> byId;
    uint32_t nextId = 1;
    ServerStats stats;
    Server* owner = nullptr;

    void send(PeerState& ps, const std::vector<uint8_t>& d, bool reliable, int channel) {
        if (d.size() > size_t(kMtuPayload)) return;   // nunca passar do MTU (sem fragmentacao)
        ENetPacket* pk = makePacket(d, reliable);
        if (enet_peer_send(ps.peer, uint8_t(channel), pk) != 0) { enet_packet_destroy(pk); return; }
        ++stats.packetsOut; stats.bytesOut += d.size();
    }
    void rejectAndClose(PeerState& ps, uint8_t code, const std::string& msg) {
        if (ps.closing) return;
        send(ps, encode(RejectMsg{code, msg}), true, kChannelReliable);
        ps.closing = true;
        ++stats.rejected;
        enet_peer_disconnect_later(ps.peer, code);   // entrega o reject reliable antes de fechar
    }
    void abuse(PeerState& ps) {
        ++stats.malformed;
        if (++ps.abuse > cfg.abuseLimit) rejectAndClose(ps, kRejectRateLimit, "abuso: payloads invalidos em excesso");
    }
    void handle(PeerState& ps, const uint8_t* p, size_t n, int64_t now) {
        if (n < 1) { abuse(ps); return; }
        Msg t = Msg(p[0]);
        if (t == Msg::kHello) {
            if (ps.welcomed) { abuse(ps); return; }   // uma aceitacao por conexao
            Hello h;
            if (!decode(p, n, h)) { rejectAndClose(ps, kRejectInvalidPayload, "hello malformado"); return; }
            HelloCheck c = validateHello(h);
            if (c.code) { rejectAndClose(ps, c.code, c.message); return; }
            if ((cfg.requireTicket && h.ticket.empty()) || (cfg.ticketValidator && !cfg.ticketValidator(h.ticket))) {
                rejectAndClose(ps, kRejectNotAuthenticated, "nao autenticado");   // sem detalhes ao cliente
                return;
            }
            if (int(byId.size()) >= cfg.maxPlayers) { rejectAndClose(ps, kRejectServerFull, "servidor cheio"); return; }
            ps.name = trimName(h.name);
            ps.playerId = nextId++;
            ps.welcomed = true;
            byId[ps.playerId] = ps.peer;
            send(ps, encode(Welcome{ps.playerId, uint16_t(cfg.tickRate), cfg.sessionSeed}), true, kChannelReliable);
            if (owner->onJoined) owner->onJoined(ps.playerId, ps.name);
            return;
        }
        if (!ps.welcomed) { rejectAndClose(ps, kRejectNotAuthenticated, "hello primeiro"); return; }
        switch (t) {
        case Msg::kInput: {
            if (!ps.input.allow(now)) { ++stats.rateLimited; return; }
            Input in;
            if (!decode(p, n, in)) { abuse(ps); return; }
            InputCheck c = validateInput(in, ps.lastSeq);
            if (c.stale) { ++stats.inputsStale; return; }   // descarta sem contar abuso
            if (c.code) { abuse(ps); return; }
            ps.lastSeq = in.seq;
            in.moveX = c.moveX; in.moveY = c.moveY; in.yaw = c.yaw;
            ++stats.inputsAccepted;
            if (owner->onInput) owner->onInput(ps.playerId, in);
            break;
        }
        case Msg::kCaps: {
            if (!ps.caps_.allow(now)) { ++stats.rateLimited; abuse(ps); return; }
            uint32_t caps;
            if (!decodeCaps(p, n, caps) || !validateCaps(caps)) { abuse(ps); return; }
            ps.caps = caps & kCapsKnownMask;
            break;
        }
        case Msg::kPing: {
            if (!ps.ping.allow(now)) { ++stats.rateLimited; return; }
            uint32_t ms;
            if (!decodeTimeMsg(p, n, Msg::kPing, ms)) { abuse(ps); return; }
            send(ps, encodePong(ms), false, kChannelUnreliable);
            break;
        }
        default: abuse(ps); break;   // inclui mensagens S->C vindas do cliente
        }
    }
};

Server::Server() : impl_(new Impl) { impl_->owner = this; }
Server::~Server() { stop(); }

bool Server::start(const ServerConfig& cfg, std::string* err) {
    if (impl_->host) return true;
    if (!enetAcquire()) { if (err) *err = "enet_initialize falhou"; return false; }
    ENetAddress a{};
    a.port = cfg.port;
    if (cfg.bindHost.empty()) a.host = ENET_HOST_ANY;
    else if (enet_address_set_host(&a, cfg.bindHost.c_str()) != 0) { enetRelease(); if (err) *err = "host invalido"; return false; }
    impl_->cfg = cfg;
    impl_->host = enet_host_create(&a, size_t(std::max(cfg.maxPlayers, 1)) + 8, kChannelCount, 0, 0);
    if (!impl_->host) { enetRelease(); if (err) *err = "enet_host_create falhou (porta em uso?)"; return false; }
    return true;
}
void Server::stop() {
    if (!impl_->host) return;
    for (auto& [p, s] : impl_->peers) enet_peer_disconnect_now(p, 0);
    enet_host_flush(impl_->host);
    enet_host_destroy(impl_->host);
    impl_->host = nullptr;
    impl_->peers.clear(); impl_->byId.clear();
    enetRelease();
}
bool Server::running() const { return impl_->host != nullptr; }

void Server::poll(int timeoutMs) {
    if (!impl_->host) return;
    ENetEvent ev;
    int wait = timeoutMs;
    while (enet_host_service(impl_->host, &ev, uint32_t(std::max(wait, 0))) > 0) {
        wait = 0;
        int64_t now = int64_t(enet_time_get());
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            Impl::PeerState ps; ps.peer = ev.peer; ps.connectedAt = now;
            impl_->peers[ev.peer] = ps;
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            auto it = impl_->peers.find(ev.peer);
            if (it != impl_->peers.end() && !it->second.closing) {
                ++impl_->stats.packetsIn; impl_->stats.bytesIn += ev.packet->dataLength;
                impl_->handle(it->second, ev.packet->data, ev.packet->dataLength, now);
            }
            enet_packet_destroy(ev.packet);
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            auto it = impl_->peers.find(ev.peer);
            if (it != impl_->peers.end()) {
                uint32_t id = it->second.playerId;
                bool was = it->second.welcomed;
                if (was) impl_->byId.erase(id);
                impl_->peers.erase(it);
                if (was && onLeft) onLeft(id);
            }
        }
    }
    int64_t now = int64_t(enet_time_get());   // timeout de hello
    for (auto& [p, s] : impl_->peers)
        if (!s.welcomed && !s.closing && now - s.connectedAt > impl_->cfg.helloTimeoutMs) {
            s.closing = true;
            enet_peer_disconnect(p, kRejectNotAuthenticated);
        }
}

int Server::playerCount() const { return int(impl_->byId.size()); }
std::vector<uint32_t> Server::playerIds() const {
    std::vector<uint32_t> v;
    for (auto& [id, p] : impl_->byId) v.push_back(id);
    return v;
}
uint32_t Server::lastInputSeq(uint32_t id) const {
    auto it = impl_->byId.find(id);
    if (it == impl_->byId.end()) return 0;
    return uint32_t(std::max<int64_t>(impl_->peers[it->second].lastSeq, 0));
}
bool Server::hasCompactCap(uint32_t id) const {
    auto it = impl_->byId.find(id);
    return it != impl_->byId.end() && (impl_->peers[it->second].caps & kCapSnapshotCompact);
}
bool Server::sendSnapshot(uint32_t id, uint32_t tick, const std::vector<Entity>& entities) {
    auto it = impl_->byId.find(id);
    if (it == impl_->byId.end()) return false;
    auto& ps = impl_->peers[it->second];
    if (!(ps.caps & kCapSnapshotCompact)) return false;
    EncodeResult er = encodeSnapshot(entities, kMaxPartBytes);
    if (er.parts.size() > size_t(kMaxSnapshotParts)) return false;
    uint32_t lastSeq = uint32_t(std::max<int64_t>(ps.lastSeq, 0));
    for (size_t i = 0; i < er.parts.size(); ++i) {
        SnapshotPart sp{tick, lastSeq, uint8_t(i), uint8_t(er.parts.size()), er.parts[i]};
        auto pkt = encode(sp);
        impl_->stats.maxSnapshotPacketBytes = std::max(impl_->stats.maxSnapshotPacketBytes, int(pkt.size()));
        impl_->send(ps, pkt, false, kChannelUnreliable);
        ++impl_->stats.snapshotPartsSent;
    }
    ++impl_->stats.snapshotsSent;
    return true;
}
bool Server::sendEvent(uint32_t id, const Event& ev) {
    auto it = impl_->byId.find(id);
    if (it == impl_->byId.end()) return false;
    impl_->send(impl_->peers[it->second], encode(ev), true, kChannelReliable);
    return true;
}
void Server::broadcastEvent(const Event& ev) { for (auto& [id, p] : impl_->byId) sendEvent(id, ev); }
void Server::kick(uint32_t id) {
    auto it = impl_->byId.find(id);
    if (it != impl_->byId.end()) impl_->rejectAndClose(impl_->peers[it->second], kRejectNotAuthenticated, "removido");
}
const ServerStats& Server::stats() const { return impl_->stats; }

// ============================================================== Client
struct Client::Impl {
    ENetHost* host = nullptr;
    ENetPeer* peer = nullptr;
    State state = State::kIdle;
    Hello hello;
    Welcome welcome;
    RejectMsg reject;
    SnapshotAssembler asm_;
    std::deque<Snapshot> snaps;
    std::deque<Event> events;
    std::deque<uint32_t> pongs;
    int64_t lastEventId = -1;
    int maxPacket = 0;
    bool autoCaps = true;
    Client* owner = nullptr;
    bool send(const std::vector<uint8_t>& d, bool reliable, int channel) {
        if (!peer || d.size() > size_t(kMtuPayload)) return false;
        ENetPacket* pk = makePacket(d, reliable);
        if (enet_peer_send(peer, uint8_t(channel), pk) != 0) { enet_packet_destroy(pk); return false; }
        return true;
    }
};

Client::Client() : impl_(new Impl) { impl_->owner = this; }
Client::~Client() { disconnect(); }

bool Client::connect(const std::string& hostName, uint16_t port, const Hello& hello, std::string* err) {
    if (impl_->host) return false;
    if (!enetAcquire()) { if (err) *err = "enet_initialize falhou"; return false; }
    impl_->host = enet_host_create(nullptr, 1, kChannelCount, 0, 0);
    if (!impl_->host) { enetRelease(); if (err) *err = "enet_host_create falhou"; return false; }
    ENetAddress a{};
    a.port = port;
    if (enet_address_set_host(&a, hostName.c_str()) != 0) {
        enet_host_destroy(impl_->host); impl_->host = nullptr; enetRelease(); if (err) *err = "host invalido"; return false;
    }
    impl_->peer = enet_host_connect(impl_->host, &a, kChannelCount, 0);
    if (!impl_->peer) { enet_host_destroy(impl_->host); impl_->host = nullptr; enetRelease(); if (err) *err = "enet_host_connect falhou"; return false; }
    impl_->hello = hello;
    impl_->state = State::kConnecting;
    return true;
}
void Client::disconnect() {
    if (!impl_->host) return;
    if (impl_->peer) { enet_peer_disconnect_now(impl_->peer, 0); }
    enet_host_flush(impl_->host);
    enet_host_destroy(impl_->host);
    impl_->host = nullptr; impl_->peer = nullptr;
    if (impl_->state != State::kRejected) impl_->state = State::kDisconnected;
    enetRelease();
}
void Client::poll(int timeoutMs) {
    if (!impl_->host) return;
    ENetEvent ev;
    int wait = timeoutMs;
    while (enet_host_service(impl_->host, &ev, uint32_t(std::max(wait, 0))) > 0) {
        wait = 0;
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            impl_->send(encode(impl_->hello), true, kChannelReliable);
            impl_->state = State::kAwaitWelcome;
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            if (impl_->state != State::kRejected) impl_->state = State::kDisconnected;
            impl_->peer = nullptr;
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            const uint8_t* p = ev.packet->data;
            size_t n = ev.packet->dataLength;
            impl_->maxPacket = std::max(impl_->maxPacket, int(n));
            if (n >= 1) {
                Msg t = Msg(p[0]);
                if (t == Msg::kWelcome && impl_->state == State::kAwaitWelcome) {
                    Welcome w;
                    if (decode(p, n, w)) {
                        impl_->welcome = w;
                        impl_->state = State::kWelcomed;
                        if (autoCaps) impl_->send(encodeCaps(kCapSnapshotCompact), true, kChannelReliable);
                    }
                } else if (t == Msg::kReject && (impl_->state == State::kAwaitWelcome || impl_->state == State::kWelcomed)) {
                    RejectMsg r;
                    if (decode(p, n, r)) { impl_->reject = r; impl_->state = State::kRejected; }
                } else if (t == Msg::kSnapshotC && impl_->state == State::kWelcomed) {
                    SnapshotPart sp;
                    if (!decode(p, n, sp)) { ++impl_->asm_.partsMalformed; }
                    else {
                        Snapshot s;
                        if (impl_->asm_.push(sp, s.serverTick, s.lastInputSeq, s.entities)) impl_->snaps.push_back(std::move(s));
                    }
                } else if (t == Msg::kEvent && impl_->state == State::kWelcomed) {
                    Event e;
                    if (decode(p, n, e) && int64_t(e.eventId) > impl_->lastEventId) {   // ids ja vistos sao ignorados
                        impl_->lastEventId = e.eventId;
                        impl_->events.push_back(std::move(e));
                    }
                } else if (t == Msg::kPong && impl_->state == State::kWelcomed) {
                    uint32_t ms;
                    if (decodeTimeMsg(p, n, Msg::kPong, ms)) impl_->pongs.push_back(ms);
                }
            }
            enet_packet_destroy(ev.packet);
        }
    }
}
Client::State Client::state() const { return impl_->state; }
const Welcome& Client::welcome() const { return impl_->welcome; }
const RejectMsg& Client::rejection() const { return impl_->reject; }
bool Client::sendInput(const Input& in) { return impl_->state == State::kWelcomed && impl_->send(encode(in), false, kChannelUnreliable); }
bool Client::sendPing(uint32_t ms) { return impl_->state == State::kWelcomed && impl_->send(encodePing(ms), false, kChannelUnreliable); }
bool Client::sendCaps(uint32_t caps) { return impl_->state == State::kWelcomed && impl_->send(encodeCaps(caps), true, kChannelReliable); }
std::deque<Client::Snapshot>& Client::snapshots() { return impl_->snaps; }
std::deque<Event>& Client::events() { return impl_->events; }
std::deque<uint32_t>& Client::pongs() { return impl_->pongs; }
const SnapshotAssembler& Client::assembler() const { return impl_->asm_; }
int Client::maxPacketBytesSeen() const { return impl_->maxPacket; }

}  // namespace en::net
