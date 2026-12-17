#pragma once
// ECS minimo (sparse-set por tipo de componente). Entity = indice + geracao (ids reutilizados nao
// "ressuscitam" handles antigos). Sem dependencias; header unico.
#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace en {

struct Entity {
    uint32_t index = 0xFFFFFFFFu;
    uint32_t gen = 0;
    bool valid() const { return index != 0xFFFFFFFFu; }
    bool operator==(const Entity& o) const { return index == o.index && gen == o.gen; }
    bool operator!=(const Entity& o) const { return !(*this == o); }
};

namespace detail {
inline uint32_t nextComponentId() {
    static uint32_t n = 0;
    return n++;
}
template <class T>
uint32_t componentId() {
    static const uint32_t id = nextComponentId();
    return id;
}
struct PoolBase {
    virtual ~PoolBase() = default;
    virtual void remove(uint32_t index) = 0;
    virtual bool has(uint32_t index) const = 0;
};
template <class T>
struct Pool : PoolBase {
    std::vector<uint32_t> sparse;  // entity index -> posicao em dense (ou kNone)
    std::vector<uint32_t> dense;   // posicao -> entity index
    std::vector<T> data;
    static constexpr uint32_t kNone = 0xFFFFFFFFu;
    bool has(uint32_t i) const override { return i < sparse.size() && sparse[i] != kNone; }
    T& add(uint32_t i, T v) {
        if (i >= sparse.size()) sparse.resize(size_t(i) + 1, kNone);
        if (sparse[i] != kNone) { data[sparse[i]] = std::move(v); return data[sparse[i]]; }
        sparse[i] = uint32_t(dense.size());
        dense.push_back(i);
        data.push_back(std::move(v));
        return data.back();
    }
    void remove(uint32_t i) override {
        if (!has(i)) return;
        uint32_t pos = sparse[i], last = uint32_t(dense.size() - 1);
        if (pos != last) {
            dense[pos] = dense[last];
            data[pos] = std::move(data[last]);
            sparse[dense[pos]] = pos;
        }
        dense.pop_back();
        data.pop_back();
        sparse[i] = kNone;
    }
};
}  // namespace detail

class Registry {
public:
    Entity create() {
        Entity e;
        if (!free_.empty()) { e.index = free_.back(); free_.pop_back(); e.gen = gen_[e.index]; }
        else { e.index = uint32_t(gen_.size()); gen_.push_back(0); alive_.push_back(0); e.gen = 0; }
        alive_[e.index] = 1;
        ++count_;
        return e;
    }
    bool alive(Entity e) const { return e.index < gen_.size() && alive_[e.index] && gen_[e.index] == e.gen; }
    void destroy(Entity e) {
        if (!alive(e)) return;
        for (auto& p : pools_) if (p) p->remove(e.index);
        alive_[e.index] = 0;
        ++gen_[e.index];
        free_.push_back(e.index);
        --count_;
    }
    size_t size() const { return count_; }

    template <class T>
    T& add(Entity e, T v = {}) {
        assert(alive(e));
        return pool<T>().add(e.index, std::move(v));
    }
    template <class T>
    bool has(Entity e) const {
        const auto* p = poolOrNull<T>();
        return alive(e) && p && p->has(e.index);
    }
    template <class T>
    T* get(Entity e) {
        auto* p = poolOrNull<T>();
        if (!alive(e) || !p || !p->has(e.index)) return nullptr;
        return &p->data[p->sparse[e.index]];
    }
    template <class T>
    void remove(Entity e) {
        if (auto* p = poolOrNull<T>()) if (alive(e)) p->remove(e.index);
    }
    template <class T>
    size_t count() const { const auto* p = poolOrNull<T>(); return p ? p->dense.size() : 0; }

    // Itera entidades que possuem TODOS os componentes: fn(Entity, A&, B&...). Nao crie/destrua dentro do laco.
    template <class A, class... Rest, class Fn>
    void each(Fn&& fn) {
        auto* pa = poolOrNull<A>();
        if (!pa) return;
        for (size_t i = 0; i < pa->dense.size(); ++i) {
            uint32_t idx = pa->dense[i];
            if (!(poolHas<Rest>(idx) && ...)) continue;
            fn(Entity{idx, gen_[idx]}, pa->data[i], *get<Rest>(Entity{idx, gen_[idx]})...);
        }
    }

private:
    template <class T> bool poolHas(uint32_t idx) const { const auto* p = poolOrNull<T>(); return p && p->has(idx); }
    template <class T> detail::Pool<T>& pool() {
        uint32_t id = detail::componentId<T>();
        if (id >= pools_.size()) pools_.resize(size_t(id) + 1);
        if (!pools_[id]) pools_[id] = std::make_unique<detail::Pool<T>>();
        return static_cast<detail::Pool<T>&>(*pools_[id]);
    }
    template <class T> detail::Pool<T>* poolOrNull() {
        uint32_t id = detail::componentId<T>();
        return id < pools_.size() && pools_[id] ? static_cast<detail::Pool<T>*>(pools_[id].get()) : nullptr;
    }
    template <class T> const detail::Pool<T>* poolOrNull() const {
        uint32_t id = detail::componentId<T>();
        return id < pools_.size() && pools_[id] ? static_cast<const detail::Pool<T>*>(pools_[id].get()) : nullptr;
    }
    std::vector<std::unique_ptr<detail::PoolBase>> pools_;
    std::vector<uint32_t> gen_, free_;
    std::vector<uint8_t> alive_;
    size_t count_ = 0;
};

// Componentes basicos da cena.
struct Transform { float x = 0, y = 0, z = 0; float yaw = 0; float scale = 1; };
struct Name { std::string value; };
struct Renderable {
    int staticMesh = -1;    // id de Renderer::uploadStaticMesh
    uint16_t texture = 0;   // id de Renderer::createTexture
    bool castShadow = true;
};

}  // namespace en
