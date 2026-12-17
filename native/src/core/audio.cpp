#include "core/audio.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include <miniaudio.h>

namespace en {

const char* busName(Bus b) {
    static const char* n[] = {"master", "music", "sfx", "ambience", "ui"};
    return size_t(b) < size_t(Bus::Count) ? n[size_t(b)] : "?";
}

VoiceId AudioMixer::play(std::shared_ptr<const SoundData> s, const PlayParams& p) {
    if (!s || s->frames() == 0) return 0;
    std::lock_guard<std::mutex> lk(mu_);
    Voice v;
    v.id = nextId_++;
    v.sound = std::move(s);
    v.p = p;
    voices_.push_back(std::move(v));
    ++st_.voicesStarted;
    return voices_.back().id;
}
void AudioMixer::stop(VoiceId id) {
    std::lock_guard<std::mutex> lk(mu_);
    for (auto& v : voices_) if (v.id == id) v.done = true;
}
bool AudioMixer::isPlaying(VoiceId id) const {
    std::lock_guard<std::mutex> lk(mu_);
    for (auto& v : voices_) if (v.id == id && !v.done) return true;
    return false;
}
void AudioMixer::setVoiceVolume(VoiceId id, float vol) {
    std::lock_guard<std::mutex> lk(mu_);
    for (auto& v : voices_) if (v.id == id) v.p.volume = vol;
}
void AudioMixer::setBusVolume(Bus b, float v) { std::lock_guard<std::mutex> lk(mu_); busVol_[size_t(b)] = std::max(0.0f, v); }
float AudioMixer::busVolume(Bus b) const { std::lock_guard<std::mutex> lk(mu_); return busVol_[size_t(b)]; }
void AudioMixer::setBusMuted(Bus b, bool m) { std::lock_guard<std::mutex> lk(mu_); busMute_[size_t(b)] = m; }
MixerStats AudioMixer::stats() const { std::lock_guard<std::mutex> lk(mu_); return st_; }

void AudioMixer::mix(float* out, uint32_t frames) {
    std::lock_guard<std::mutex> lk(mu_);
    std::memset(out, 0, size_t(frames) * 2 * sizeof(float));
    const float master = busMute_[0] ? 0.0f : busVol_[0];
    for (auto& v : voices_) {
        if (v.done) continue;
        const SoundData& s = *v.sound;
        const size_t n = s.frames();
        const float bus = busMute_[size_t(v.p.bus)] ? 0.0f : busVol_[size_t(v.p.bus)];
        const float g = v.p.volume * bus * master;
        const float ang = (std::clamp(v.p.pan, -1.0f, 1.0f) + 1.0f) * 0.7853981634f;  // 0..pi/2
        const float gl = g * std::cos(ang) * 1.41421356f, gr = g * std::sin(ang) * 1.41421356f;
        const double step = double(v.p.pitch) * double(s.sampleRate) / double(rate_);
        for (uint32_t i = 0; i < frames; ++i) {
            if (v.pos >= double(n)) {
                if (v.p.loop) v.pos = std::fmod(v.pos, double(n));
                else { v.done = true; break; }
            }
            size_t i0 = size_t(v.pos), i1 = i0 + 1 < n ? i0 + 1 : (v.p.loop ? 0 : i0);
            float f = float(v.pos - double(i0));
            float l = s.samples[i0 * 2] * (1 - f) + s.samples[i1 * 2] * f;
            float r = s.samples[i0 * 2 + 1] * (1 - f) + s.samples[i1 * 2 + 1] * f;
            out[size_t(i) * 2] += l * gl;
            out[size_t(i) * 2 + 1] += r * gr;
            v.pos += step;
        }
    }
    size_t before = voices_.size();
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.done; }), voices_.end());
    st_.voicesFinished += before - voices_.size();
    // limitador de seguranca (clip suave) e metricas
    double sq = 0;
    float peak = 0;
    for (size_t i = 0; i < size_t(frames) * 2; ++i) {
        float x = out[i];
        if (x > 1.0f) x = 1.0f; else if (x < -1.0f) x = -1.0f;
        out[i] = x;
        peak = std::max(peak, std::fabs(x));
        sq += double(x) * x;
    }
    st_.framesMixed += frames;
    st_.activeVoices = uint32_t(voices_.size());
    st_.lastPeak = peak;
    st_.lastRms = frames ? float(std::sqrt(sq / (double(frames) * 2))) : 0.0f;
}

// ------------------------------------------------------------------ dispositivo
struct AudioDevice::Impl {
    ma_context ctx{};
    ma_device dev{};
    bool ctxOk = false, devOk = false;
    AudioMixer* mixer = nullptr;
    AudioDevice* owner = nullptr;
};

static void dataCb(ma_device* d, void* out, const void*, ma_uint32 frames) {
    auto* I = static_cast<AudioDevice::Impl*>(d->pUserData);
    if (I->mixer) I->mixer->mix(static_cast<float*>(out), frames);
    else std::memset(out, 0, size_t(frames) * 2 * sizeof(float));
    I->owner->noteCallback();
}

AudioDevice::AudioDevice() : impl_(new Impl) { impl_->owner = this; }
AudioDevice::~AudioDevice() { stop(); }
bool AudioDevice::running() const { return impl_->devOk; }

bool AudioDevice::start(AudioMixer& mixer, Backend backend, std::string* err) {
    stop();
    Impl& I = *impl_;
    ma_context_config cc = ma_context_config_init();
    ma_result r;
    if (backend == Backend::Null) {
        ma_backend bk[] = {ma_backend_null};
        r = ma_context_init(bk, 1, &cc, &I.ctx);
    } else {
        r = ma_context_init(nullptr, 0, &cc, &I.ctx);
    }
    if (r != MA_SUCCESS) { if (err) *err = std::string("ma_context_init: ") + ma_result_description(r); return false; }
    I.ctxOk = true;
    ma_device_config dc = ma_device_config_init(ma_device_type_playback);
    dc.playback.format = ma_format_f32;
    dc.playback.channels = 2;
    dc.sampleRate = uint32_t(mixer.sampleRate());
    dc.dataCallback = dataCb;
    dc.pUserData = &I;
    I.mixer = &mixer;
    r = ma_device_init(&I.ctx, &dc, &I.dev);
    if (r != MA_SUCCESS) {
        if (err) *err = std::string("ma_device_init: ") + ma_result_description(r);
        ma_context_uninit(&I.ctx); I.ctxOk = false;
        return false;
    }
    I.devOk = true;
    backendName_ = ma_get_backend_name(I.ctx.backend);
    r = ma_device_start(&I.dev);
    if (r != MA_SUCCESS) {
        if (err) *err = std::string("ma_device_start: ") + ma_result_description(r);
        stop();
        return false;
    }
    return true;
}

void AudioDevice::stop() {
    Impl& I = *impl_;
    if (I.devOk) { ma_device_uninit(&I.dev); I.devOk = false; }
    if (I.ctxOk) { ma_context_uninit(&I.ctx); I.ctxOk = false; }
    I.mixer = nullptr;
}

}  // namespace en
