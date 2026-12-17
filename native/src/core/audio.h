#pragma once
// Audio: mixer proprio (buses Master/Music/Sfx/Ambience/Ui, voces com volume/pan/pitch/loop) + dispositivo miniaudio.
// O mixer e independente de hardware: o teste headless chama mix() direto ("backend nulo"); o AudioDevice conecta
// o mesmo mixer a um ma_device (backend real ou o backend "null" do miniaudio, que roda o callback sem placa de som).
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "core/assets.h"

namespace en {

enum class Bus : uint8_t { Master = 0, Music, Sfx, Ambience, Ui, Count };
const char* busName(Bus b);

using VoiceId = uint32_t;  // 0 = invalido

struct PlayParams {
    Bus bus = Bus::Sfx;
    float volume = 1.0f;
    float pan = 0.0f;    // -1 esquerda .. +1 direita (lei de potencia constante)
    float pitch = 1.0f;  // 1 = original
    bool loop = false;
};

struct MixerStats {
    uint64_t framesMixed = 0;
    uint32_t activeVoices = 0;
    float lastPeak = 0.0f, lastRms = 0.0f;
    uint64_t voicesStarted = 0, voicesFinished = 0;
};

class AudioMixer {
public:
    explicit AudioMixer(int sampleRate = 48000) : rate_(sampleRate) {}
    int sampleRate() const { return rate_; }

    VoiceId play(std::shared_ptr<const SoundData> sound, const PlayParams& p = {});
    void stop(VoiceId id);
    bool isPlaying(VoiceId id) const;
    void setVoiceVolume(VoiceId id, float v);

    void setBusVolume(Bus b, float v);  // 0..1+ (linear)
    float busVolume(Bus b) const;
    void setBusMuted(Bus b, bool m);

    // Mistura `frames` quadros estereo intercalados em out (sobrescreve). Seguro entre threads.
    void mix(float* out, uint32_t frames);
    MixerStats stats() const;

private:
    struct Voice {
        VoiceId id;
        std::shared_ptr<const SoundData> sound;
        PlayParams p;
        double pos = 0;  // em quadros da fonte
        bool done = false;
    };
    mutable std::mutex mu_;
    int rate_;
    std::vector<Voice> voices_;
    float busVol_[size_t(Bus::Count)] = {1, 1, 1, 1, 1};
    bool busMute_[size_t(Bus::Count)] = {};
    VoiceId nextId_ = 1;
    MixerStats st_;
};

class AudioDevice {
public:
    enum class Backend { Auto, Null };  // Null = backend "null" do miniaudio (sem placa de som)
    AudioDevice();
    ~AudioDevice();
    bool start(AudioMixer& mixer, Backend backend = Backend::Auto, std::string* err = nullptr);
    void stop();
    bool running() const;
    const std::string& backendName() const { return backendName_; }
    uint64_t callbacks() const { return callbacks_.load(); }

    struct Impl;
    void noteCallback() { callbacks_.fetch_add(1); }

private:
    std::unique_ptr<Impl> impl_;
    std::string backendName_;
    std::atomic<uint64_t> callbacks_{0};
};

}  // namespace en
