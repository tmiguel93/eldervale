#include "net/protocol.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>

namespace en::net {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxStrings = 254, kMaxStringBytes = 32, kMaxVarint = 0x0FFFFFFF;
constexpr int kMaxEntitiesPerPart = 256, kMinEntityBytes = 13, kHeaderBytes = 16, kNarrowLimit = 32767;
constexpr double kIntLimitCm = 2000000000.0;
constexpr uint8_t kFlagExtras = 4, kFlagWide = 8, kFlagFullHp = 16, kFlagReserved = 0xE0;

struct W {
    std::vector<uint8_t> b;
    void u8(uint32_t v) { b.push_back(uint8_t(v)); }
    void u16(uint32_t v) { u8(v & 0xFF); u8((v >> 8) & 0xFF); }
    void u32(uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); }
    void i32(int32_t v) { u32(uint32_t(v)); }
    void f32(float f) { uint32_t v; std::memcpy(&v, &f, 4); u32(v); }
    void bytes(const void* p, size_t n) { auto* c = static_cast<const uint8_t*>(p); b.insert(b.end(), c, c + n); }
    void str8(const std::string& s) { u8(uint32_t(s.size())); bytes(s.data(), s.size()); }
    void varint(int64_t value) {
        int64_t v = std::clamp<int64_t>(value, 0, kMaxVarint);
        while (v >= 0x80) { u8(uint32_t((v & 0x7F) | 0x80)); v >>= 7; }
        u8(uint32_t(v));
    }
};
struct R {
    const uint8_t* p; size_t n; size_t pos = 0; bool ok = true;
    R(const uint8_t* p_, size_t n_) : p(p_), n(n_) {}
    size_t remaining() const { return n - pos; }
    bool need(size_t k) { if (!ok || pos + k > n) { ok = false; return false; } return true; }
    uint32_t u8() { if (!need(1)) return 0; return p[pos++]; }
    uint32_t u16() { uint32_t a = u8(); uint32_t b = u8(); return a | (b << 8); }
    int32_t s16() { return int16_t(u16()); }
    uint32_t u32() { uint32_t a = u16(); uint32_t b = u16(); return a | (b << 16); }
    int32_t s32() { return int32_t(u32()); }
    float f32() { uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
    std::string str(size_t len) { if (!need(len)) return {}; std::string s(reinterpret_cast<const char*>(p + pos), len); pos += len; return s; }
    int64_t varint() {   // LEB128 de ate 4 bytes (28 bits); 5o byte de continuacao invalida
        int64_t v = 0;
        for (int i = 0; i < 4; ++i) {
            uint32_t b = u8();
            if (!ok) return 0;
            v |= int64_t(b & 0x7F) << (7 * i);
            if (!(b & 0x80)) return v;
        }
        ok = false;
        return 0;
    }
};

bool isFinite(float f) { return std::isfinite(f); }

bool asciiOk(const std::string& s) {
    if (s.size() > size_t(kMaxStringBytes)) return false;
    for (unsigned char c : s) if (c < 0x21 || c > 0x7E) return false;
    return true;
}

int varlen(int64_t v) { return v < 0x80 ? 1 : v < 0x4000 ? 2 : v < 0x200000 ? 3 : 4; }

int64_t qHp(float v) {
    if (!(v > 0.0f)) return 0;
    if (v >= float(kMaxVarint)) return kMaxVarint;
    return std::max<int64_t>(1, int64_t(std::llround(v)));
}

struct Rec {
    Entity e;
    bool fits = true;
    int32_t cm[3] = {0, 0, 0};
    int yawQ = 0;
    int64_t hp = 0, maxHp = 0;
    bool wide = false;
};

bool hasExtras(const Rec& r) { return r.e.kind == kKindEnemy && (r.e.phase != 0 || !r.e.atk.empty()); }

bool makeRec(const Entity& e, Rec& r) {
    if (e.kind < kKindPlayer || e.kind > kKindPickup) return false;
    if (e.id > uint32_t(kMaxVarint)) return false;
    if (!isFinite(e.x) || !isFinite(e.y) || !isFinite(e.z) || !isFinite(e.yaw) || !isFinite(e.hp) || !isFinite(e.maxHp)) return false;
    if (!asciiOk(e.type) || e.type.empty()) return false;
    if (e.kind == kKindEnemy) {
        if (e.phase < 0 || e.phase > kMaxPhase || !asciiOk(e.atk)) return false;
    }
    if (e.kind == kKindPickup && (e.qty < 1 || e.qty > kMaxPickupQty)) return false;
    r.e = e;
    if (e.kind != kKindEnemy) { r.e.phase = 0; r.e.atk.clear(); }
    if (e.kind != kKindPickup) r.e.qty = 0;
    double c[3] = {double(e.x) * 100.0, double(e.y) * 100.0, double(e.z) * 100.0};
    r.fits = std::fabs(c[0]) <= kIntLimitCm && std::fabs(c[1]) <= kIntLimitCm && std::fabs(c[2]) <= kIntLimitCm;
    if (r.fits) for (int i = 0; i < 3; ++i) r.cm[i] = int32_t(std::llround(c[i]));
    double t = std::fmod(double(e.yaw) + kPi, 2 * kPi);
    if (t < 0) t += 2 * kPi;
    r.yawQ = int(std::llround(t / (2 * kPi) * 65536.0)) & 0xFFFF;
    r.hp = qHp(e.hp);
    r.maxHp = qHp(e.maxHp);
    return true;
}

bool isWide(const Rec& r, const int32_t base[3]) {
    if (!r.fits) return true;
    for (int i = 0; i < 3; ++i) if (std::llabs(int64_t(r.cm[i]) - base[i]) > kNarrowLimit) return true;
    return false;
}

int entitySize(const Rec& r, const int32_t base[3]) {
    int n = 1 + varlen(r.e.id) + 1 + 1 + (isWide(r, base) ? 12 : 6) + 2 + varlen(r.maxHp);
    if (r.hp != r.maxHp) n += varlen(r.hp);
    if (hasExtras(r)) n += 2;
    if (r.e.kind == kKindPickup) n += varlen(r.e.qty);
    return n;
}

std::vector<uint8_t> writePart(const std::vector<Rec>& recs, const std::vector<std::string>& strings,
                               const std::map<std::string, int>& idx, const int32_t base[3]) {
    W w;
    w.u8(1);  // FORMAT
    w.u8(uint32_t(strings.size()));
    for (auto& s : strings) w.str8(s);
    for (int i = 0; i < 3; ++i) w.i32(base[i]);
    w.varint(int64_t(recs.size()));
    for (auto& r : recs) {
        bool full = r.hp == r.maxHp, extras = hasExtras(r);
        w.u8(uint32_t(r.e.kind) | (extras ? kFlagExtras : 0) | (r.wide ? kFlagWide : 0) | (full ? kFlagFullHp : 0));
        w.varint(r.e.id);
        w.u8(uint32_t(idx.at(r.e.type)));
        w.u8(r.e.state);
        if (r.wide) { w.f32(r.e.x); w.f32(r.e.y); w.f32(r.e.z); }
        else for (int i = 0; i < 3; ++i) w.u16(uint32_t(int16_t(r.cm[i] - base[i])));
        w.u16(uint32_t(r.yawQ));
        w.varint(r.maxHp);
        if (!full) w.varint(r.hp);
        if (extras) {
            w.u8(uint32_t(r.e.phase));
            w.u8(r.e.atk.empty() ? 0 : uint32_t(idx.at(r.e.atk)) + 1);
        }
        if (r.e.kind == kKindPickup) w.varint(r.e.qty);
    }
    return std::move(w.b);
}

bool expectType(const uint8_t* p, size_t n, Msg t) { return n >= 1 && p[0] == uint8_t(t); }

}  // namespace

// ------------------------------------------------------------------ validacao
std::string trimName(const std::string& n) {
    size_t a = 0, b = n.size();
    auto ws = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    while (a < b && ws(n[a])) ++a;
    while (b > a && ws(n[b - 1])) --b;
    return n.substr(a, b - a);
}
bool validateName(const std::string& raw) {
    std::string s = trimName(raw);
    if (s.empty() || s.size() > size_t(kMaxNameLen)) return false;
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == ' ' || c == '_' || c == '-')) return false;
    return true;
}
bool validateTicket(const std::string& t) {
    if (t.size() > size_t(kMaxTicketLen)) return false;
    for (unsigned char c : t) if (!(std::isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
    return true;
}
HelloCheck validateHello(const Hello& h) {
    if (h.version != kProtocolVersion) return {kRejectVersion, "versao incompativel (servidor=2)"};
    if (h.build.size() > size_t(kMaxBuildLen)) return {kRejectInvalidPayload, "build longo demais"};
    if (!validateName(h.name)) return {kRejectInvalidPayload, "nome invalido"};
    if (!validateTicket(h.ticket)) return {kRejectInvalidPayload, "ticket invalido"};
    return {};
}
InputCheck validateInput(const Input& in, int64_t lastSeq) {
    InputCheck r;
    if (int64_t(in.seq) <= lastSeq) { r.code = kRejectInvalidPayload; r.stale = true; return r; }
    if ((in.actions & ~kActionMask) != 0) { r.code = kRejectInvalidPayload; return r; }
    if (!isFinite(in.moveX) || !isFinite(in.moveY) || !isFinite(in.yaw)) { r.code = kRejectInvalidPayload; return r; }
    float mx = in.moveX, my = in.moveY;
    float len = std::sqrt(mx * mx + my * my);
    if (len > 1.001f) { mx /= len; my /= len; }
    if (std::fabs(in.yaw) > 1000.0f) { r.code = kRejectInvalidPayload; return r; }
    double y = std::fmod(double(in.yaw) + kPi, 2 * kPi);   // wrapf(y, -PI, PI)
    if (y < 0) y += 2 * kPi;
    r.moveX = mx; r.moveY = my; r.yaw = float(y - kPi);
    return r;
}
bool validateCaps(uint32_t caps) { return caps <= 0xFFFF; }

// ------------------------------------------------------------------ mensagens
std::vector<uint8_t> encode(const Hello& h) {
    W w; w.u8(uint8_t(Msg::kHello)); w.i32(h.version);
    w.u8(uint32_t(std::min<size_t>(h.build.size(), 255))); w.bytes(h.build.data(), std::min<size_t>(h.build.size(), 255));
    w.u8(uint32_t(std::min<size_t>(h.name.size(), 255))); w.bytes(h.name.data(), std::min<size_t>(h.name.size(), 255));
    size_t tl = std::min<size_t>(h.ticket.size(), 2048);
    w.u16(uint32_t(tl)); w.bytes(h.ticket.data(), tl);
    return std::move(w.b);
}
bool decode(const uint8_t* p, size_t n, Hello& o) {
    if (!expectType(p, n, Msg::kHello)) return false;
    R r(p + 1, n - 1);
    o.version = r.s32();
    o.build = r.str(r.u8());
    o.name = r.str(r.u8());
    uint32_t tl = r.u16();
    if (tl > 2048) return false;
    o.ticket = r.str(tl);
    return r.ok && r.remaining() == 0;
}
std::vector<uint8_t> encode(const Welcome& m) {
    W w; w.u8(uint8_t(Msg::kWelcome)); w.u32(m.playerId); w.u16(m.tickRate); w.u32(m.sessionSeed); return std::move(w.b);
}
bool decode(const uint8_t* p, size_t n, Welcome& o) {
    if (!expectType(p, n, Msg::kWelcome)) return false;
    R r(p + 1, n - 1); o.playerId = r.u32(); o.tickRate = uint16_t(r.u16()); o.sessionSeed = r.u32();
    return r.ok && r.remaining() == 0;
}
std::vector<uint8_t> encode(const RejectMsg& m) {
    W w; w.u8(uint8_t(Msg::kReject)); w.u8(m.code);
    size_t l = std::min<size_t>(m.message.size(), 120); w.u8(uint32_t(l)); w.bytes(m.message.data(), l); return std::move(w.b);
}
bool decode(const uint8_t* p, size_t n, RejectMsg& o) {
    if (!expectType(p, n, Msg::kReject)) return false;
    R r(p + 1, n - 1); o.code = uint8_t(r.u8()); o.message = r.str(r.u8());
    return r.ok && r.remaining() == 0;
}
std::vector<uint8_t> encode(const Input& m) {
    W w; w.u8(uint8_t(Msg::kInput)); w.u32(m.seq); w.f32(m.moveX); w.f32(m.moveY); w.f32(m.yaw); w.u32(m.actions); w.u32(m.clientTick);
    return std::move(w.b);
}
bool decode(const uint8_t* p, size_t n, Input& o) {
    if (!expectType(p, n, Msg::kInput)) return false;
    R r(p + 1, n - 1);
    o.seq = r.u32(); o.moveX = r.f32(); o.moveY = r.f32(); o.yaw = r.f32(); o.actions = r.u32(); o.clientTick = r.u32();
    return r.ok && r.remaining() == 0;
}
std::vector<uint8_t> encode(const SnapshotPart& m) {
    W w; w.u8(uint8_t(Msg::kSnapshotC)); w.u32(m.serverTick); w.u32(m.lastInputSeq); w.u8(m.part); w.u8(m.parts);
    w.bytes(m.blob.data(), m.blob.size()); return std::move(w.b);
}
bool decode(const uint8_t* p, size_t n, SnapshotPart& o) {
    if (!expectType(p, n, Msg::kSnapshotC) || n > size_t(kMtuPayload)) return false;
    R r(p + 1, n - 1);
    o.serverTick = r.u32(); o.lastInputSeq = r.u32(); o.part = uint8_t(r.u8()); o.parts = uint8_t(r.u8());
    if (!r.ok || o.parts < 1 || o.parts > kMaxSnapshotParts || o.part >= o.parts) return false;
    size_t bl = r.remaining();
    if (bl < 1 || bl > size_t(kMtuPayload)) return false;
    o.blob.assign(p + r.pos + 1, p + n);
    return true;
}
std::vector<uint8_t> encodeCaps(uint32_t caps) { W w; w.u8(uint8_t(Msg::kCaps)); w.u32(caps); return std::move(w.b); }
bool decodeCaps(const uint8_t* p, size_t n, uint32_t& caps) {
    if (!expectType(p, n, Msg::kCaps)) return false;
    R r(p + 1, n - 1); caps = r.u32(); return r.ok && r.remaining() == 0;
}
std::vector<uint8_t> encode(const Event& m) {
    W w; w.u8(uint8_t(Msg::kEvent)); w.u32(m.eventId); w.u16(m.kind);
    size_t l = std::min<size_t>(m.data.size(), kMaxEventData); w.u16(uint32_t(l)); w.bytes(m.data.data(), l); return std::move(w.b);
}
bool decode(const uint8_t* p, size_t n, Event& o) {
    if (!expectType(p, n, Msg::kEvent)) return false;
    R r(p + 1, n - 1); o.eventId = r.u32(); o.kind = uint16_t(r.u16()); uint32_t l = r.u16();
    if (l > uint32_t(kMaxEventData) || !r.ok || r.remaining() != l) return false;
    o.data.assign(p + n - l, p + n); return true;
}
std::vector<uint8_t> encodePing(uint32_t ms) { W w; w.u8(uint8_t(Msg::kPing)); w.u32(ms); return std::move(w.b); }
std::vector<uint8_t> encodePong(uint32_t ms) { W w; w.u8(uint8_t(Msg::kPong)); w.u32(ms); return std::move(w.b); }
bool decodeTimeMsg(const uint8_t* p, size_t n, Msg t, uint32_t& ms) {
    if (!expectType(p, n, t)) return false;
    R r(p + 1, n - 1); ms = r.u32(); return r.ok && r.remaining() == 0;
}

// ------------------------------------------------------------------ snapshot compacto E5.7
EncodeResult encodeSnapshot(const std::vector<Entity>& entities, int maxPartBytes) {
    EncodeResult res;
    std::vector<Rec> cur;
    std::vector<std::string> strings;
    std::map<std::string, int> idx;
    int32_t base[3] = {0, 0, 0};
    int size = 0;
    for (const Entity& e : entities) {
        Rec r;
        if (!makeRec(e, r)) { ++res.skipped; continue; }
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (cur.empty()) {
                for (int i = 0; i < 3; ++i) base[i] = r.fits ? r.cm[i] : 0;
                size = kHeaderBytes; strings.clear(); idx.clear();
            }
            std::vector<std::string> fresh;
            if (!idx.count(r.e.type)) fresh.push_back(r.e.type);
            if (hasExtras(r) && !r.e.atk.empty() && !idx.count(r.e.atk) &&
                std::find(fresh.begin(), fresh.end(), r.e.atk) == fresh.end()) fresh.push_back(r.e.atk);
            int cost = entitySize(r, base);
            for (auto& s : fresh) cost += 1 + int(s.size());
            bool fits = size + cost <= maxPartBytes && int(strings.size() + fresh.size()) <= kMaxStrings && int(cur.size()) < kMaxEntitiesPerPart;
            if (fits || cur.empty()) {
                for (auto& s : fresh) { idx[s] = int(strings.size()); strings.push_back(s); }
                r.wide = isWide(r, base);
                cur.push_back(r); size += cost; ++res.encoded;
                break;
            }
            res.parts.push_back(writePart(cur, strings, idx, base));
            cur.clear();
        }
    }
    if (!cur.empty() || res.parts.empty()) res.parts.push_back(writePart(cur, strings, idx, base));
    return res;
}

DecodeResult decodeSnapshotPart(const uint8_t* blob, size_t n) {
    DecodeResult out;
    auto bad = [&](const char* why) { out.ok = false; out.error = why; out.entities.clear(); return out; };
    R r(blob, n);
    if (r.u8() != 1) return bad("formato desconhecido");
    uint32_t nStr = r.u8();
    if (nStr > uint32_t(kMaxStrings)) return bad("tabela de strings grande demais");
    std::vector<std::string> table;
    for (uint32_t i = 0; i < nStr; ++i) {
        uint32_t sl = r.u8();
        if (sl > uint32_t(kMaxStringBytes)) return bad("string longa demais");
        std::string s = r.str(sl);
        if (!r.ok) return bad("tabela truncada");
        for (unsigned char c : s) if (c < 0x21 || c > 0x7E) return bad("string nao ASCII");
        table.push_back(std::move(s));
    }
    int32_t base[3] = {r.s32(), r.s32(), r.s32()};
    int64_t count = r.varint();
    if (!r.ok) return bad("cabecalho truncado");
    if (count > kMaxEntitiesPerPart || count * kMinEntityBytes > int64_t(r.remaining())) return bad("contagem de entidades inconsistente");
    std::vector<uint32_t> seen;
    for (int64_t i = 0; i < count; ++i) {
        uint32_t flags = r.u8();
        if (flags & kFlagReserved) return bad("flags reservadas");
        uint32_t kind = flags & 3;
        if (kind < kKindPlayer || kind > kKindPickup) return bad("kind invalido");
        Entity e;
        e.kind = uint8_t(kind);
        e.id = uint32_t(r.varint());
        uint32_t typeIdx = r.u8();
        e.state = uint8_t(r.u8());
        if (flags & kFlagWide) { e.x = r.f32(); e.y = r.f32(); e.z = r.f32(); }
        else {
            e.x = float(double(int64_t(base[0]) + r.s16()) / 100.0);
            e.y = float(double(int64_t(base[1]) + r.s16()) / 100.0);
            e.z = float(double(int64_t(base[2]) + r.s16()) / 100.0);
        }
        uint32_t yawQ = r.u16();
        int64_t maxHp = r.varint();
        int64_t hp = (flags & kFlagFullHp) ? maxHp : r.varint();
        uint32_t phase = 0, atkIdx = 0;
        if (flags & kFlagExtras) {
            if (kind != kKindEnemy) return bad("extras so em inimigo");
            phase = r.u8(); atkIdx = r.u8();
        }
        int64_t qty = kind == kKindPickup ? r.varint() : 0;
        if (!r.ok) return bad("entidade truncada");
        if (typeIdx >= table.size() || atkIdx > table.size() || phase > uint32_t(kMaxPhase)) return bad("indice/fase fora de faixa");
        if (kind == kKindPickup && (qty < 1 || qty > kMaxPickupQty)) return bad("qty fora de faixa");
        if (!isFinite(e.x) || !isFinite(e.y) || !isFinite(e.z)) return bad("posicao nao finita");
        if (std::find(seen.begin(), seen.end(), e.id) != seen.end()) return bad("id repetido");
        seen.push_back(e.id);
        e.type = table[typeIdx];
        e.yaw = float(double(yawQ) / 65536.0 * 2 * kPi - kPi);
        e.hp = float(hp); e.maxHp = float(maxHp);
        if (kind == kKindEnemy) { e.phase = int(phase); e.atk = atkIdx > 0 ? table[atkIdx - 1] : std::string(); }
        else if (kind == kKindPickup) e.qty = int(qty);
        out.entities.push_back(std::move(e));
    }
    if (!r.ok || r.remaining() != 0) return bad("bytes sobrando ou truncado");
    out.ok = true;
    return out;
}

bool SnapshotAssembler::push(const SnapshotPart& p, uint32_t& serverTick, uint32_t& lastInputSeq, std::vector<Entity>& out) {
    if (p.parts < 1 || p.parts > kMaxSnapshotParts || p.part >= p.parts) { ++partsMalformed; return false; }
    if (int64_t(p.serverTick) <= lastDelivered_) { ++partsStale; return false; }
    auto d = decodeSnapshotPart(p.blob.data(), p.blob.size());
    if (!d.ok) { ++partsMalformed; return false; }
    Pending* pe = nullptr;
    for (auto& x : pending_) if (x.tick == p.serverTick) pe = &x;
    if (!pe) {
        if (pending_.size() >= 4) { pending_.erase(pending_.begin()); ++droppedIncomplete; }
        pending_.push_back({});
        pe = &pending_.back();
        pe->tick = p.serverTick; pe->lastSeq = p.lastInputSeq; pe->parts = p.parts; pe->got.assign(p.parts, false);
    }
    if (pe->parts != p.parts || pe->lastSeq != p.lastInputSeq) { ++partsMalformed; return false; }
    if (pe->got[p.part]) { ++partsDuplicate; return false; }
    for (auto& e : d.entities)
        for (auto& o : pe->ents) if (o.id == e.id) { ++partsMalformed; return false; }
    if (int(pe->ents.size() + d.entities.size()) > kMaxEntitiesPerSnapshot) { ++partsMalformed; return false; }
    pe->got[p.part] = true;
    pe->ents.insert(pe->ents.end(), d.entities.begin(), d.entities.end());
    if (++pe->count < pe->parts) return false;
    serverTick = pe->tick; lastInputSeq = pe->lastSeq; out = std::move(pe->ents);
    lastDelivered_ = pe->tick;
    for (size_t i = 0; i < pending_.size();) {   // descarta esta e montagens mais velhas
        if (int64_t(pending_[i].tick) <= lastDelivered_) pending_.erase(pending_.begin() + i); else ++i;
    }
    return true;
}

}  // namespace en::net
