#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "core/audio.h"
#include "test_common.h"

using namespace en;

static std::shared_ptr<SoundData> sine(float hz, float secs, float amp, int rate = 48000) {
    auto s = std::make_shared<SoundData>();
    s->sampleRate = rate;
    size_t n = size_t(secs * rate);
    s->samples.resize(n * 2);
    for (size_t i = 0; i < n; ++i) { float v = amp * std::sin(6.2831853f * hz * float(i) / float(rate)); s->samples[i * 2] = v; s->samples[i * 2 + 1] = v; }
    return s;
}
static float rmsOf(const std::vector<float>& v) { double s = 0; for (float x : v) s += double(x) * x; return float(std::sqrt(s / double(v.size()))); }

int main() {
    // --- mixer sintetico (backend nulo: mix() manual) ---
    {
        AudioMixer mx;
        auto tone = sine(440, 1.0f, 0.5f);
        std::vector<float> buf(4800 * 2);
        mx.mix(buf.data(), 4800);
        CHECK(rmsOf(buf) == 0.0f);   // sem voces: silencio
        VoiceId v = mx.play(tone, {Bus::Sfx, 1.0f, 0.0f, 1.0f, false});
        CHECK(v != 0 && mx.isPlaying(v));
        mx.mix(buf.data(), 4800);
        float full = rmsOf(buf);
        // pan 0 com lei de potencia constante: sine 0.5 de amplitude -> rms ~0.354 por canal
        CHECK_MSG(std::fabs(full - 0.3535f) < 0.02f, "rms=%f", full);

        // volume por bus: metade
        mx.stop(v);
        mx.mix(buf.data(), 4800);
        mx.setBusVolume(Bus::Sfx, 0.5f);
        v = mx.play(tone, {Bus::Sfx});
        mx.mix(buf.data(), 4800);
        float half = rmsOf(buf);
        CHECK_MSG(std::fabs(half / full - 0.5f) < 0.02f, "razao=%f", half / full);
        // master
        mx.setBusVolume(Bus::Master, 0.5f);
        mx.stop(v); mx.mix(buf.data(), 16);
        v = mx.play(tone, {Bus::Sfx});
        mx.mix(buf.data(), 4800);
        CHECK_MSG(std::fabs(rmsOf(buf) / full - 0.25f) < 0.02f, "master*bus=%f", rmsOf(buf) / full);
        mx.setBusVolume(Bus::Master, 1.0f);
        // mute do bus
        mx.setBusMuted(Bus::Sfx, true);
        mx.mix(buf.data(), 4800);
        CHECK(rmsOf(buf) == 0.0f);
        mx.setBusMuted(Bus::Sfx, false);
        // outro bus nao e afetado
        VoiceId m = mx.play(tone, {Bus::Music});
        mx.mix(buf.data(), 4800);
        CHECK(rmsOf(buf) > half);
        mx.stop(m); mx.stop(v);

        // pan total a esquerda: canal direito mudo
        mx.mix(buf.data(), 16);
        mx.play(tone, {Bus::Ui, 1.0f, -1.0f});
        mx.mix(buf.data(), 4800);
        double l = 0, r = 0;
        for (int i = 0; i < 4800; ++i) { l += std::fabs(buf[i * 2]); r += std::fabs(buf[i * 2 + 1]); }
        CHECK(l > 100 && r < 1e-3);
    }
    // --- fim de voz (one-shot) e loop ---
    {
        AudioMixer mx;
        auto tone = sine(220, 0.1f, 0.4f);   // 4800 quadros
        std::vector<float> buf(2400 * 2);
        VoiceId a = mx.play(tone, {Bus::Sfx});
        mx.mix(buf.data(), 2400);
        CHECK(mx.isPlaying(a) && mx.stats().activeVoices == 1);
        mx.mix(buf.data(), 2400);
        mx.mix(buf.data(), 2400);   // passou do fim
        CHECK(!mx.isPlaying(a) && mx.stats().activeVoices == 0);
        CHECK(mx.stats().voicesStarted == 1 && mx.stats().voicesFinished == 1);
        CHECK(rmsOf(buf) == 0.0f);
        VoiceId b = mx.play(tone, {Bus::Music, 1.0f, 0, 1.0f, true});
        for (int i = 0; i < 10; ++i) mx.mix(buf.data(), 2400);   // 0.5 s > 0.1 s
        CHECK(mx.isPlaying(b));
        CHECK(mx.stats().lastRms > 0.1f);
        // pitch 2x: acaba na metade do tempo
        VoiceId c = mx.play(tone, {Bus::Sfx, 1.0f, 0, 2.0f, false});
        mx.mix(buf.data(), 2400);
        mx.mix(buf.data(), 16);   // a voz so e marcada como finalizada no mix seguinte
        CHECK(!mx.isPlaying(c));
        // som vazio / nulo e recusado
        CHECK(mx.play(nullptr) == 0 && mx.play(std::make_shared<SoundData>()) == 0);
    }
    // --- OGG real do oculus_audio_pack: decodifica, mistura, volume por bus ---
    {
        AssetManager am;
        std::string err;
        CHECK_MSG(am.loadManifest(EN_GAME_ROOT, &err), "%s", err.c_str());
        auto ids = am.list("audio", "audio.oculus_audio_pack.");
        CHECK(ids.size() > 100);
        int decoded = 0, audible = 0;
        double totalSec = 0;
        for (size_t i = 0; i < ids.size() && i < 12; ++i) {   // amostra de 12 arquivos
            auto s = am.sound(ids[i]);
            if (!s) { std::printf("  falhou %s: %s\n", ids[i].c_str(), am.lastError().c_str()); continue; }
            ++decoded;
            totalSec += s->seconds();
            AudioMixer mx;
            mx.play(s, {Bus::Ambience});
            std::vector<float> buf(4800 * 2);
            float best = 0;
            for (int k = 0; k < 10; ++k) { mx.mix(buf.data(), 4800); best = std::max(best, rmsOf(buf)); }
            if (best > 1e-4f) ++audible;
        }
        std::printf("  OGG decodificados: %d/12 (%.1f s de audio), %d audiveis\n", decoded, totalSec, audible);
        CHECK(decoded == 12);
        CHECK(audible >= 8);

        auto snd = am.sound("audio.oculus_audio_pack.ambforst_forest_loop_01");
        CHECK(snd != nullptr);
        if (snd) {
            AudioMixer mx;
            std::vector<float> buf(9600 * 2);
            mx.play(snd, {Bus::Ambience, 1.0f, 0, 1.0f, true});
            for (int k = 0; k < 4; ++k) mx.mix(buf.data(), 9600);   // pula o inicio
            mx.mix(buf.data(), 9600);
            float full = rmsOf(buf);
            AudioMixer mh;
            mh.setBusVolume(Bus::Ambience, 0.5f);
            mh.play(snd, {Bus::Ambience, 1.0f, 0, 1.0f, true});
            for (int k = 0; k < 4; ++k) mh.mix(buf.data(), 9600);
            mh.mix(buf.data(), 9600);
            float half = rmsOf(buf);
            std::printf("  forest_loop_01: rms cheio=%.5f, bus 0.5=%.5f\n", full, half);
            CHECK(full > 1e-4f);
            CHECK_MSG(std::fabs(half / full - 0.5f) < 0.02f, "razao=%f", half / full);
        }

        // --- dispositivo miniaudio com backend "null" (roda o callback em thread real, sem placa de som) ---
        AudioMixer mx;
        AudioDevice dev;
        CHECK(snd != nullptr);
        if (snd) mx.play(snd, {Bus::Music, 1.0f, 0, 1.0f, true});
        bool ok = dev.start(mx, AudioDevice::Backend::Null, &err);
        CHECK_MSG(ok, "%s", err.c_str());
        if (ok) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            CHECK(dev.running());
            std::printf("  dispositivo '%s': %llu callbacks, %llu quadros misturados em ~300 ms\n", dev.backendName().c_str(),
                        (unsigned long long)dev.callbacks(), (unsigned long long)mx.stats().framesMixed);
            CHECK(dev.callbacks() > 3);
            CHECK(mx.stats().framesMixed > 4800);
            dev.stop();
            CHECK(!dev.running());
        }
        // backend real: so informativo (a VM nao tem placa de som)
        AudioDevice real;
        AudioMixer mr;
        std::string e2;
        bool rok = real.start(mr, AudioDevice::Backend::Auto, &e2);
        std::printf("  backend automatico: %s%s\n", rok ? real.backendName().c_str() : "indisponivel nesta maquina: ", rok ? "" : e2.c_str());
    }
    TEST_MAIN_END("test_audio");
}
