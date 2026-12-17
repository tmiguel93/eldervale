#pragma once
// Protocolo de rede v2 (shared/contracts/network_protocol.md) no transporte ENet NATIVO.
// O Godot usa RPC de alto nivel (Variant); aqui o fio e um enquadramento binario proprio e minimo
// ([u8 tipo][campos little-endian]) que carrega EXATAMENTE a mesma semantica: mesmos nomes, mesmas validacoes,
// mesmos codigos de rejeicao, e o blob do snapshot compacto E5.7 identico byte a byte. NAO e interoperavel com um
// peer Godot no fio (RPC Variant) - ver a secao "Transporte nativo C++" do contrato.
#include <cstdint>
#include <string>
#include <vector>

namespace en::net {

constexpr int kProtocolVersion = 2;
constexpr uint16_t kDefaultPort = 24680;
constexpr int kMaxNameLen = 24;
constexpr int kMaxBuildLen = 32;
constexpr int kMaxTicketLen = 1024;
constexpr int kMtuPayload = 1392;          // payload maximo por pacote unreliable (sem fragmentacao ENet)
constexpr int kMaxPartBytes = 1200;        // blob do snapshot por parte (servidor)
constexpr int kMaxSnapshotParts = 16;
constexpr int kMaxEntitiesPerSnapshot = 256;
constexpr int kMaxPhase = 15;
constexpr int kMaxPickupQty = 999;
constexpr int kMaxEventData = 512;

constexpr uint32_t kActionAttack = 1, kActionSkill1 = 2, kActionSkill2 = 4, kActionDodge = 8, kActionMask = 15;
constexpr uint32_t kCapSnapshotCompact = 1, kCapsKnownMask = 1;

enum Reject : uint8_t { kRejectVersion = 1, kRejectInvalidPayload = 2, kRejectServerFull = 3, kRejectRateLimit = 4, kRejectNotAuthenticated = 5 };
enum Kind : uint8_t { kKindPlayer = 1, kKindEnemy = 2, kKindPickup = 3 };

// Canais ENet: 0 = reliable, 1 = unreliable sequenced (equivale ao unreliable_ordered/canal 1 do Godot).
constexpr int kChannelReliable = 0, kChannelUnreliable = 1, kChannelCount = 2;

enum class Msg : uint8_t {
    kHello = 1, kWelcome = 2, kReject = 3, kInput = 4, kSnapshotC = 5, kCaps = 6, kEvent = 7, kPing = 8, kPong = 9,
};

struct Hello { int32_t version = kProtocolVersion; std::string build, name, ticket; };
struct Welcome { uint32_t playerId = 0; uint16_t tickRate = 0; uint32_t sessionSeed = 0; };
struct RejectMsg { uint8_t code = 0; std::string message; };
struct Input { uint32_t seq = 0; float moveX = 0, moveY = 0, yaw = 0; uint32_t actions = 0; uint32_t clientTick = 0; };
struct Event { uint32_t eventId = 0; uint16_t kind = 0; std::vector<uint8_t> data; };
struct SnapshotPart { uint32_t serverTick = 0, lastInputSeq = 0; uint8_t part = 0, parts = 0; std::vector<uint8_t> blob; };

struct Entity {
    uint32_t id = 0;
    uint8_t kind = kKindPlayer;
    std::string type;       // ASCII 0x21..0x7E, <= 32
    uint8_t state = 0;
    float x = 0, y = 0, z = 0;
    float yaw = 0;          // [-pi, pi)
    float hp = 0, maxHp = 0;
    int phase = 0;          // so kind 2
    std::string atk;        // so kind 2
    int qty = 0;            // so kind 3
};

// ---- Validacao (espelha Protocol.validate_* do GDScript). Devolvem 0 em sucesso ou o codigo de rejeicao. ----
struct HelloCheck { uint8_t code = 0; std::string message; };
HelloCheck validateHello(const Hello& h);
std::string trimName(const std::string& n);                    // strip_edges
bool validateName(const std::string& n);                       // aplica trimName antes
bool validateTicket(const std::string& t);
struct InputCheck { uint8_t code = 0; bool stale = false; float moveX = 0, moveY = 0, yaw = 0; };
InputCheck validateInput(const Input& in, int64_t lastSeq);   // clamp de move, normaliza yaw para [-pi, pi)
bool validateCaps(uint32_t caps);                              // 0..0xFFFF

// ---- Mensagens: cada encode devolve o pacote completo (com o byte de tipo); decode e estrito. ----
std::vector<uint8_t> encode(const Hello&);
std::vector<uint8_t> encode(const Welcome&);
std::vector<uint8_t> encode(const RejectMsg&);
std::vector<uint8_t> encode(const Input&);
std::vector<uint8_t> encode(const SnapshotPart&);
std::vector<uint8_t> encodeCaps(uint32_t caps);
std::vector<uint8_t> encode(const Event&);
std::vector<uint8_t> encodePing(uint32_t clientTimeMs);
std::vector<uint8_t> encodePong(uint32_t clientTimeMs);

// Decodificadores recebem o pacote inteiro; false se tipo errado, truncado, byte sobrando ou fora de faixa.
bool decode(const uint8_t* p, size_t n, Hello& out);
bool decode(const uint8_t* p, size_t n, Welcome& out);
bool decode(const uint8_t* p, size_t n, RejectMsg& out);
bool decode(const uint8_t* p, size_t n, Input& out);
bool decode(const uint8_t* p, size_t n, SnapshotPart& out);
bool decodeCaps(const uint8_t* p, size_t n, uint32_t& caps);
bool decode(const uint8_t* p, size_t n, Event& out);
bool decodeTimeMsg(const uint8_t* p, size_t n, Msg expected, uint32_t& ms);

// ---- Snapshot compacto E5.7 (layout identico ao scripts/net/snapshot_codec.gd) ----
struct EncodeResult { std::vector<std::vector<uint8_t>> parts; int skipped = 0, encoded = 0; };
EncodeResult encodeSnapshot(const std::vector<Entity>& entities, int maxPartBytes = kMaxPartBytes);
struct DecodeResult { bool ok = false; std::string error; std::vector<Entity> entities; };
DecodeResult decodeSnapshotPart(const uint8_t* blob, size_t n);

// Remonta as partes de um mesmo tick (semantica do SnapshotAssembler: so entrega com todas as partes;
// tick <= ultimo entregue e duplicata sao ignorados; no maximo 4 montagens pendentes).
class SnapshotAssembler {
public:
    // true e preenche `out`/`lastInputSeq` quando o snapshot ficou completo.
    bool push(const SnapshotPart& p, uint32_t& serverTick, uint32_t& lastInputSeq, std::vector<Entity>& out);
    uint32_t partsMalformed = 0, partsDuplicate = 0, partsStale = 0, droppedIncomplete = 0;
private:
    struct Pending { uint32_t tick = 0, lastSeq = 0; uint8_t parts = 0; std::vector<bool> got; std::vector<Entity> ents; int count = 0; };
    std::vector<Pending> pending_;
    int64_t lastDelivered_ = -1;
};

}  // namespace en::net
