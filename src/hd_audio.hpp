#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <cstdint>
#include <cmath>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <algorithm>
#include "hd_physics.hpp"

#pragma comment(lib, "winmm.lib")

namespace hdrift {

// ============================================================================
// Forza Horizon-Inspired Crisp Glass / Ceramic UI Audio Synthesizer (v3.0)
// - Short, crystalline, understated glass-bell UI chimes (never muddy or shrill)
// - Signature rising pentatonic multiplier pulses + airy shimmer bank lock-in
// - Subtle ember-crackle + soft low power-down thud when a skill chain burns
// - Quiet default headroom (0.22 volume) + live test button in F2 Hub
// ============================================================================
class ProceduralAudio {
public:
    static constexpr uint32_t kSampleRate  = 48000;
    static constexpr size_t   kBlockFrames = 1024;
    static constexpr size_t   kNumBuffers  = 3;

    bool Init() {
        if (running_.load(std::memory_order_acquire)) return true;
        BuildForzaSamples();

        WAVEFORMATEX wf{};
        wf.wFormatTag      = WAVE_FORMAT_PCM;
        wf.nChannels       = 2;
        wf.nSamplesPerSec  = kSampleRate;
        wf.wBitsPerSample  = 16;
        wf.nBlockAlign     = 4;
        wf.nAvgBytesPerSec = kSampleRate * 4;

        if (waveOutOpen(&hOut_, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            hOut_ = nullptr;
            return false;
        }

        running_.store(true, std::memory_order_release);
        worker_ = std::thread([this]() { AudioLoop(); });
        return true;
    }

    void Shutdown() {
        running_.store(false, std::memory_order_release);
        if (worker_.joinable()) worker_.join();
        if (hOut_) {
            waveOutReset(hOut_);
            waveOutClose(hOut_);
            hOut_ = nullptr;
        }
    }

    void Play(AudioCue cue, int multStep, float volume) {
        if (!running_.load(std::memory_order_acquire) || cue == AudioCue::None || volume <= 0.005f) return;

        const std::vector<float>* clip = nullptr;
        switch (cue) {
            case AudioCue::SkillPop:        clip = &sfxSkillPop_;    break;
            case AudioCue::ProSkillPop:     clip = &sfxProSkillPop_; break;
            case AudioCue::BankSuccess:     clip = &sfxBank_;        break;
            case AudioCue::NewPersonalBest: clip = &sfxPB_;          break;
            case AudioCue::ChainBroken:     clip = &sfxBreak_;       break;
            case AudioCue::MultUp: {
                int idx = std::clamp(multStep - 1, 0, static_cast<int>(sfxMultUp_.size()) - 1);
                clip = &sfxMultUp_[idx];
                break;
            }
            default: return;
        }
        if (!clip || clip->empty()) return;

        std::lock_guard<std::mutex> lock(mtx_);
        if (voices_.size() >= 8) voices_.erase(voices_.begin());
        voices_.push_back(Voice{ clip, 0, std::clamp(volume, 0.0f, 1.0f) });
    }

private:
    struct Voice {
        const std::vector<float>* data = nullptr;
        size_t pos  = 0;
        float  gain = 0.22f;
    };

    static std::vector<float> MakeBuf(float sec) {
        return std::vector<float>(static_cast<size_t>(sec * kSampleRate) * 2, 0.0f);
    }

    // Crisp Forza-style ceramic/glass UI chime note with tight attack & clean shimmer
    static void AddGlassNote(std::vector<float>& buf, float startSec, float durSec,
                             float freqStart, float freqEnd, float amp, float pan,
                             float attackSec = 0.005f, float decayRate = 9.0f, float shimmer = 0.16f) {
        size_t totalFrames = buf.size() / 2;
        size_t i0  = static_cast<size_t>(std::max(0.0f, startSec) * kSampleRate);
        size_t len = static_cast<size_t>(durSec * kSampleRate);
        float lGain = std::cos((pan + 1.0f) * 0.78539816f);
        float rGain = std::sin((pan + 1.0f) * 0.78539816f);

        double phL = 0.0, phR = 0.0;
        for (size_t i = 0; i < len && (i0 + i) < totalFrames; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
            float u = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, len));
            float f = freqStart + (freqEnd - freqStart) * u;

            phL += 6.28318530718 * static_cast<double>(f - 0.25f) / static_cast<double>(kSampleRate);
            phR += 6.28318530718 * static_cast<double>(f + 0.25f) / static_cast<double>(kSampleRate);

            float env = 1.0f;
            if (t < attackSec) {
                float a = t / std::max(0.0008f, attackSec);
                env = 0.5f - 0.5f * std::cos(3.14159265f * a);
            } else {
                float d = (t - attackSec) / std::max(0.001f, durSec - attackSec);
                env = std::exp(-d * decayRate) * (1.0f - d * d * 0.2f);
            }

            // Glassy upper partials decay rapidly to leave a silky pure bell tail
            float h2Env = std::exp(-t * 24.0f);
            float h3Env = std::exp(-t * 48.0f);
            float baseL = std::sin(static_cast<float>(phL));
            float baseR = std::sin(static_cast<float>(phR));
            float sL = (baseL * (1.0f - shimmer) +
                        std::sin(static_cast<float>(phL * 2.0)) * (shimmer * 0.68f) * h2Env +
                        std::sin(static_cast<float>(phL * 3.0)) * (shimmer * 0.32f) * h3Env) * env * amp;
            float sR = (baseR * (1.0f - shimmer) +
                        std::sin(static_cast<float>(phR * 2.0)) * (shimmer * 0.68f) * h2Env +
                        std::sin(static_cast<float>(phR * 3.0)) * (shimmer * 0.32f) * h3Env) * env * amp;

            buf[(i0 + i) * 2 + 0] += sL * lGain;
            buf[(i0 + i) * 2 + 1] += sR * rGain;
        }
    }

    // Subtle filtered air-whoosh (for Forza bank shimmer) or soft ember crackle (for burn)
    static void AddFilteredNoise(std::vector<float>& buf, float startSec, float durSec,
                                 float amp, float lpHz, float hpHz, bool crackle, uint32_t seed) {
        size_t totalFrames = buf.size() / 2;
        size_t i0  = static_cast<size_t>(std::max(0.0f, startSec) * kSampleRate);
        size_t len = static_cast<size_t>(durSec * kSampleRate);

        const float dt = 1.0f / static_cast<float>(kSampleRate);
        const float aLP = dt / (1.0f / (6.2831853f * lpHz) + dt);
        const float aHP = (1.0f / (6.2831853f * hpHz)) / (1.0f / (6.2831853f * hpHz) + dt);

        float lpL = 0.0f, lpR = 0.0f;
        float hpL = 0.0f, hpR = 0.0f, prevL = 0.0f, prevR = 0.0f;
        uint32_t rng = seed ? seed : 0x1337BEEFu;
        auto nextRand = [&]() -> float {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return (static_cast<float>(rng & 0xFFFFu) / 32767.5f) - 1.0f;
        };

        for (size_t i = 0; i < len && (i0 + i) < totalFrames; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, len));
            // Smooth swell/decay envelope
            float env = std::sin(3.14159265f * std::pow(u, 0.72f));
            float nL = nextRand();
            float nR = nextRand();
            if (crackle) {
                // Soft subtle ember-sparkle texture (occasional tiny pops inside hiss)
                float sp = std::abs(nextRand());
                float pop = (sp > 0.985f) ? 2.6f : 0.45f;
                nL *= pop;
                nR *= pop;
            }
            lpL += aLP * (nL - lpL);
            lpR += aLP * (nR - lpR);
            hpL = aHP * (hpL + lpL - prevL);
            hpR = aHP * (hpR + lpR - prevR);
            prevL = lpL;
            prevR = lpR;

            buf[(i0 + i) * 2 + 0] += hpL * env * amp;
            buf[(i0 + i) * 2 + 1] += hpR * env * amp;
        }
    }

    // Tight studio air & silky high-cut polish (keeps crispness, kills harshness)
    static void PolishStudioAir(std::vector<float>& buf, float lpCutoffHz = 4600.0f, float wetMix = 0.14f) {
        size_t n = buf.size() / 2;
        std::vector<float> wet = buf;
        const size_t d1 = static_cast<size_t>(0.019f * kSampleRate);
        const size_t d2 = static_cast<size_t>(0.041f * kSampleRate);
        for (size_t i = 0; i < n; ++i) {
            if (i >= d1) {
                wet[i * 2 + 0] += buf[(i - d1) * 2 + 1] * wetMix;
                wet[i * 2 + 1] += buf[(i - d1) * 2 + 0] * wetMix;
            }
            if (i >= d2) {
                wet[i * 2 + 0] += buf[(i - d2) * 2 + 0] * (wetMix * 0.55f);
                wet[i * 2 + 1] += buf[(i - d2) * 2 + 1] * (wetMix * 0.55f);
            }
        }

        float rc = 1.0f / (6.2831853f * lpCutoffHz);
        float dt = 1.0f / static_cast<float>(kSampleRate);
        float a  = dt / (rc + dt);
        float yl = 0.0f, yr = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            yl += a * (wet[i * 2 + 0] - yl);
            yr += a * (wet[i * 2 + 1] - yr);
            buf[i * 2 + 0] = yl;
            buf[i * 2 + 1] = yr;
        }
    }

    void BuildForzaSamples() {
        // 1. SkillPop: crisp, super-clean 130ms Forza UI ceramic-glass tick-chime
        sfxSkillPop_ = MakeBuf(0.16f);
        AddGlassNote(sfxSkillPop_, 0.000f, 0.095f, 587.33f, 592.0f, 0.16f, -0.10f, 0.003f, 11.5f, 0.18f); // D5
        AddGlassNote(sfxSkillPop_, 0.006f, 0.125f, 880.00f, 880.0f, 0.22f,  0.12f, 0.004f, 10.0f, 0.20f); // A5
        PolishStudioAir(sfxSkillPop_, 4400.0f, 0.10f);

        // 2. ProSkillPop: sparkling two-step Forza pro-skill glass chime (E5 -> B5)
        sfxProSkillPop_ = MakeBuf(0.28f);
        AddGlassNote(sfxProSkillPop_, 0.000f, 0.14f, 659.25f, 659.25f, 0.20f, -0.22f, 0.004f, 9.5f, 0.20f); // E5
        AddGlassNote(sfxProSkillPop_, 0.048f, 0.20f, 987.77f, 987.77f, 0.23f,  0.22f, 0.004f, 8.2f, 0.22f); // B5
        AddGlassNote(sfxProSkillPop_, 0.048f, 0.12f, 493.88f, 493.88f, 0.10f,  0.00f, 0.006f, 9.0f, 0.08f); // warm B4 body
        PolishStudioAir(sfxProSkillPop_, 4800.0f, 0.13f);

        // 3. MultUp: iconic Forza Horizon climbing major-pentatonic glass pulses (x1.5 -> x6.0+)
        static const float kScale[10] = {
            523.25f, 587.33f, 659.25f, 783.99f, 880.00f,
            1046.50f, 1174.66f, 1318.51f, 1567.98f, 1760.00f
        };
        sfxMultUp_.resize(10);
        for (int i = 0; i < 10; ++i) {
            auto& b = sfxMultUp_[i];
            b = MakeBuf(0.26f);
            float f = kScale[i];
            // Soft muted sub-click body + crystalline rising bell
            AddGlassNote(b, 0.000f, 0.055f, 135.0f, 95.0f, 0.15f, 0.00f, 0.003f, 13.0f, 0.00f);
            AddGlassNote(b, 0.000f, 0.180f, f * 0.5f, f * 0.5f, 0.13f, -0.18f, 0.004f, 8.5f, 0.10f);
            AddGlassNote(b, 0.018f, 0.210f, f,        f,        0.21f,  0.18f, 0.004f, 7.8f, 0.20f);
            PolishStudioAir(b, 4600.0f, 0.12f);
        }

        // 4. BankSuccess: Forza airy shimmer whoosh -> tight bright major-add9 confirmation lock-in!
        sfxBank_ = MakeBuf(0.56f);
        AddFilteredNoise(sfxBank_, 0.000f, 0.095f, 0.09f, 3600.0f, 950.0f, false, 0x41F0u);
        AddGlassNote(sfxBank_, 0.045f, 0.12f, 140.00f, 105.0f, 0.20f,  0.00f, 0.004f, 10.0f, 0.00f); // crisp confirmation thump
        AddGlassNote(sfxBank_, 0.045f, 0.36f, 523.25f, 523.25f, 0.19f, -0.26f, 0.005f, 6.2f, 0.18f); // C5
        AddGlassNote(sfxBank_, 0.068f, 0.38f, 659.25f, 659.25f, 0.18f, -0.06f, 0.005f, 6.0f, 0.18f); // E5
        AddGlassNote(sfxBank_, 0.092f, 0.40f, 783.99f, 783.99f, 0.19f,  0.16f, 0.005f, 5.8f, 0.20f); // G5
        AddGlassNote(sfxBank_, 0.122f, 0.40f, 1174.66f,1174.66f,0.13f,  0.26f, 0.006f, 6.0f, 0.18f); // D6 sparkle
        PolishStudioAir(sfxBank_, 4800.0f, 0.16f);

        // 5. NewPersonalBest: bright Forza Horizon celebratory crystalline cascade
        sfxPB_ = MakeBuf(0.76f);
        AddFilteredNoise(sfxPB_, 0.000f, 0.11f, 0.10f, 4000.0f, 1100.0f, false, 0x99A1u);
        AddGlassNote(sfxPB_, 0.045f, 0.14f, 146.83f, 110.0f,  0.22f,  0.00f, 0.004f, 9.5f, 0.00f);
        AddGlassNote(sfxPB_, 0.045f, 0.42f, 523.25f, 523.25f, 0.18f, -0.30f, 0.005f, 5.5f, 0.18f); // C5
        AddGlassNote(sfxPB_, 0.088f, 0.44f, 659.25f, 659.25f, 0.18f, -0.12f, 0.005f, 5.5f, 0.18f); // E5
        AddGlassNote(sfxPB_, 0.132f, 0.46f, 783.99f, 783.99f, 0.19f,  0.08f, 0.005f, 5.2f, 0.20f); // G5
        AddGlassNote(sfxPB_, 0.178f, 0.48f, 987.77f, 987.77f, 0.16f,  0.24f, 0.005f, 5.2f, 0.20f); // B5
        AddGlassNote(sfxPB_, 0.225f, 0.50f, 1174.66f,1174.66f,0.16f, -0.06f, 0.006f, 5.0f, 0.20f); // D6
        AddGlassNote(sfxPB_, 0.275f, 0.46f, 1567.98f,1567.98f,0.12f,  0.14f, 0.006f, 5.5f, 0.16f); // G6
        PolishStudioAir(sfxPB_, 5200.0f, 0.18f);

        // 6. ChainBroken (Burned): subtle ember-crackle hiss + soft muted descending power-down
        sfxBreak_ = MakeBuf(0.42f);
        AddGlassNote(sfxBreak_, 0.000f, 0.26f, 145.0f, 52.0f, 0.28f,  0.00f, 0.006f, 6.2f, 0.04f);
        AddGlassNote(sfxBreak_, 0.018f, 0.18f, 220.0f, 88.0f, 0.12f, -0.18f, 0.008f, 7.5f, 0.06f);
        AddFilteredNoise(sfxBreak_, 0.010f, 0.28f, 0.14f, 2400.0f, 450.0f, true, 0xF1EAu); // soft burning ember crackle!
        PolishStudioAir(sfxBreak_, 2600.0f, 0.10f);
    }

    void AudioLoop() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        std::vector<int16_t> pcm[kNumBuffers];
        WAVEHDR hdr[kNumBuffers]{};
        bool prepared[kNumBuffers]{};

        for (size_t b = 0; b < kNumBuffers; ++b) {
            pcm[b].assign(kBlockFrames * 2, 0);
            hdr[b].lpData = reinterpret_cast<LPSTR>(pcm[b].data());
            hdr[b].dwBufferLength = static_cast<DWORD>(pcm[b].size() * sizeof(int16_t));
            if (waveOutPrepareHeader(hOut_, &hdr[b], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
                prepared[b] = true;
                hdr[b].dwFlags |= WHDR_DONE;
            }
        }

        while (running_.load(std::memory_order_acquire)) {
            bool anyQueued = false;
            bool hasVoices = false;
            {
                std::lock_guard<std::mutex> lock(mtx_);
                hasVoices = !voices_.empty();
            }

            if (hasVoices) {
                for (size_t b = 0; b < kNumBuffers; ++b) {
                    if (!prepared[b]) continue;
                    if (hdr[b].dwFlags & WHDR_DONE) {
                        MixBlock(pcm[b].data(), kBlockFrames);
                        hdr[b].dwFlags &= ~WHDR_DONE;
                        waveOutWrite(hOut_, &hdr[b], sizeof(WAVEHDR));
                        anyQueued = true;
                    }
                }
            }
            Sleep(anyQueued ? 6 : 14);
        }

        waveOutReset(hOut_);
        for (size_t b = 0; b < kNumBuffers; ++b) {
            if (prepared[b]) {
                waveOutUnprepareHeader(hOut_, &hdr[b], sizeof(WAVEHDR));
            }
        }
    }

    void MixBlock(int16_t* dst, size_t frames) {
        std::lock_guard<std::mutex> lock(mtx_);
        for (size_t i = 0; i < frames; ++i) {
            float l = 0.0f, r = 0.0f;
            for (auto& v : voices_) {
                if (!v.data) continue;
                size_t total = v.data->size() / 2;
                if (v.pos < total) {
                    l += (*v.data)[v.pos * 2 + 0] * v.gain;
                    r += (*v.data)[v.pos * 2 + 1] * v.gain;
                    v.pos++;
                }
            }
            l = std::tanh(l);
            r = std::tanh(r);
            // Restrained gentle headroom so chimes sit gracefully below engine/music
            dst[i * 2 + 0] = static_cast<int16_t>(l * 22000.0f);
            dst[i * 2 + 1] = static_cast<int16_t>(r * 22000.0f);
        }
        voices_.erase(
            std::remove_if(voices_.begin(), voices_.end(),
                [](const Voice& v) { return !v.data || v.pos >= (v.data->size() / 2); }),
            voices_.end());
    }

    HWAVEOUT           hOut_ = nullptr;
    std::atomic<bool>  running_{ false };
    std::thread        worker_;
    std::mutex         mtx_;
    std::vector<Voice> voices_;

    std::vector<float>              sfxSkillPop_;
    std::vector<float>              sfxProSkillPop_;
    std::vector<std::vector<float>> sfxMultUp_;
    std::vector<float>              sfxBank_;
    std::vector<float>              sfxPB_;
    std::vector<float>              sfxBreak_;
};

} // namespace hdrift
