#include "ui/Audio.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "Priority.hpp"

namespace cw::ui {

namespace {

constexpr int kRate = 44100;
constexpr int kMusicChunkFrames = 2048;

struct Synth {
    std::vector<float> buf;
    std::uint32_t seed = 12345;

    explicit Synth(float seconds) : buf(static_cast<std::size_t>(seconds * kRate), 0.0f) {}

    float noise() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
    }

    // Adds a tone whose frequency goes from f0 to f1, with an attack/decay envelope.
    void tone(float start, float dur, float f0, float f1, float amp, float attack = 0.005f, int wave = 0) {
        double phase = 0;
        const int s0 = static_cast<int>(start * kRate);
        const int n = static_cast<int>(dur * kRate);
        for (int i = 0; i < n && s0 + i < static_cast<int>(buf.size()); ++i) {
            const float t = static_cast<float>(i) / kRate;
            const float k = static_cast<float>(i) / static_cast<float>(n);
            const float f = f0 + (f1 - f0) * k;
            phase += 2.0 * PI * f / kRate;
            float v = 0;
            if (wave == 0) v = static_cast<float>(std::sin(phase));
            else if (wave == 1) v = static_cast<float>(std::sin(phase) > 0 ? 0.6 : -0.6); // soft square
            else v = static_cast<float>(2.0 * (phase / (2 * PI) - std::floor(phase / (2 * PI) + 0.5))); // saw
            const float env = std::min(1.0f, t / attack) * std::pow(1.0f - k, 2.2f);
            buf[static_cast<std::size_t>(s0 + i)] += v * amp * env;
        }
    }

    // Filtered noise burst; `bright` 0..1 controls the cutoff, `sweep` moves it over time.
    void burst(float start, float dur, float amp, float bright, float sweep = 0.0f) {
        const int s0 = static_cast<int>(start * kRate);
        const int n = static_cast<int>(dur * kRate);
        float lp = 0;
        for (int i = 0; i < n && s0 + i < static_cast<int>(buf.size()); ++i) {
            const float k = static_cast<float>(i) / static_cast<float>(n);
            const float a = std::clamp(bright + sweep * k, 0.01f, 0.99f);
            lp += a * (noise() - lp);
            const float env = std::min(1.0f, k * 30.0f) * std::pow(1.0f - k, 1.8f);
            buf[static_cast<std::size_t>(s0 + i)] += lp * amp * env;
        }
    }

    Sound toSound() {
        std::vector<short> pcm(buf.size());
        for (std::size_t i = 0; i < buf.size(); ++i) pcm[i] = static_cast<short>(std::clamp(buf[i], -1.0f, 1.0f) * 32000.0f);
        Wave w{};
        w.frameCount = static_cast<unsigned int>(pcm.size());
        w.sampleRate = kRate;
        w.sampleSize = 16;
        w.channels = 1;
        w.data = pcm.data();
        return LoadSoundFromWave(w); // copies the samples
    }
};

Sound make(Sfx s) {
    switch (s) {
        case Sfx::Click: { Synth x(0.06f); x.tone(0, 0.05f, 1400, 1100, 0.25f); return x.toSound(); }
        case Sfx::Play: { Synth x(0.28f); x.burst(0, 0.22f, 0.5f, 0.05f, 0.5f); x.tone(0.02f, 0.2f, 300, 620, 0.18f); return x.toSound(); }
        case Sfx::Draw: { Synth x(0.12f); x.burst(0, 0.08f, 0.35f, 0.4f, 0.4f); x.tone(0, 0.06f, 2200, 1800, 0.08f); return x.toSound(); }
        case Sfx::Hit: { Synth x(0.25f); x.tone(0, 0.22f, 160, 60, 0.6f, 0.002f); x.burst(0, 0.12f, 0.45f, 0.25f, -0.2f); return x.toSound(); }
        case Sfx::PlayerHit: { Synth x(0.4f); x.tone(0, 0.35f, 120, 45, 0.7f, 0.002f); x.burst(0, 0.18f, 0.5f, 0.2f, -0.15f); return x.toSound(); }
        case Sfx::Destroy: { Synth x(0.5f); x.burst(0, 0.45f, 0.6f, 0.6f, -0.55f); x.tone(0, 0.4f, 300, 70, 0.25f, 0.002f, 2); return x.toSound(); }
        case Sfx::BuildingDestroy: {
            // Heavy wooden/stone crumble + cascading rubble burst
            Synth x(0.62f);
            x.tone(0.0f, 0.34f, 150, 42, 0.55f, 0.003f, 2);
            x.burst(0.0f, 0.24f, 0.52f, 0.42f, -0.35f);
            x.burst(0.11f, 0.28f, 0.42f, 0.55f, -0.45f);
            x.tone(0.16f, 0.36f, 110, 36, 0.40f, 0.004f, 0);
            x.burst(0.24f, 0.34f, 0.30f, 0.35f, -0.30f);
            return x.toSound();
        }
        case Sfx::Heal: { Synth x(0.45f); x.tone(0, 0.25f, 660, 660, 0.18f); x.tone(0.12f, 0.3f, 990, 990, 0.16f); return x.toSound(); }
        case Sfx::Buff: { Synth x(0.3f); x.tone(0, 0.28f, 440, 880, 0.18f, 0.01f, 1); return x.toSound(); }
        case Sfx::Floop: {
            // Iconic cartoon "floop!" elastic pitch bend + magical shimmer pop
            Synth x(0.38f);
            x.tone(0.0f, 0.11f, 380, 760, 0.24f, 0.004f, 0);
            x.tone(0.09f, 0.26f, 740, 230, 0.26f, 0.004f, 1);
            x.tone(0.04f, 0.18f, 1120, 1480, 0.10f, 0.006f, 0);
            x.burst(0.02f, 0.12f, 0.16f, 0.65f, -0.3f);
            return x.toSound();
        }
        case Sfx::Hero: {
            // Bright heroic fanfare chord (D5 -> F#5 -> A5 -> D6 shimmer)
            Synth x(0.72f);
            x.tone(0.00f, 0.22f, 587.33f, 587.33f, 0.20f, 0.006f, 1);
            x.tone(0.07f, 0.24f, 739.99f, 739.99f, 0.19f, 0.006f, 1);
            x.tone(0.14f, 0.44f, 880.00f, 880.00f, 0.21f, 0.008f, 0);
            x.tone(0.16f, 0.52f, 1174.66f, 1178.0f, 0.18f, 0.012f, 0);
            x.burst(0.14f, 0.22f, 0.12f, 0.78f, -0.25f);
            return x.toSound();
        }
        case Sfx::Freeze: {
            // Crystalline ice crystallization crackle + shimmering cold chimes
            Synth x(0.55f);
            x.burst(0.0f, 0.22f, 0.34f, 0.88f, -0.20f);
            x.tone(0.00f, 0.32f, 2637.0f, 2093.0f, 0.15f, 0.003f, 0);
            x.tone(0.06f, 0.36f, 1975.5f, 1568.0f, 0.14f, 0.004f, 0);
            x.tone(0.12f, 0.40f, 3136.0f, 2793.8f, 0.11f, 0.004f, 0);
            return x.toSound();
        }
        case Sfx::Thaw: {
            // Crisp ice shatter + warm release tone
            Synth x(0.42f);
            x.burst(0.0f, 0.16f, 0.42f, 0.82f, -0.45f);
            x.tone(0.02f, 0.14f, 2200.0f, 1100.0f, 0.14f, 0.002f, 0);
            x.tone(0.08f, 0.28f, 523.25f, 783.99f, 0.17f, 0.008f, 0);
            return x.toSound();
        }
        case Sfx::Error: { Synth x(0.2f); x.tone(0, 0.09f, 180, 170, 0.3f, 0.002f, 1); x.tone(0.1f, 0.09f, 150, 140, 0.3f, 0.002f, 1); return x.toSound(); }
        case Sfx::Turn: { Synth x(0.6f); x.tone(0, 0.55f, 784, 784, 0.18f); x.tone(0.0f, 0.55f, 1176, 1176, 0.07f); return x.toSound(); }
        case Sfx::Victory: {
            Synth x(1.3f);
            const float notes[] = {523.25f, 659.25f, 783.99f, 1046.5f};
            for (int i = 0; i < 4; ++i) x.tone(0.13f * static_cast<float>(i), i == 3 ? 0.9f : 0.3f, notes[i], notes[i], 0.22f, 0.01f, 1);
            return x.toSound();
        }
        case Sfx::Defeat: {
            Synth x(1.2f);
            const float notes[] = {392.0f, 349.23f, 311.13f, 261.63f};
            for (int i = 0; i < 4; ++i) x.tone(0.18f * static_cast<float>(i), i == 3 ? 0.8f : 0.3f, notes[i], notes[i], 0.2f, 0.01f, 0);
            return x.toSound();
        }
        case Sfx::Count: break;
    }
    return Sound{};
}

// ------------------------------------------------------------------ stereo procedural music synthesizer
// Produces warm acoustic/whimsical loops (ukulele/guitar plucks, soft ocarina flute, wooden marimba, upright bass,
// gentle shaker/wood taps, and a cozy room reverb) with seamless wrap-around tail so loops never click.

double midiFreq(int midi) {
    return 440.0 * std::pow(2.0, (static_cast<double>(midi) - 69.0) / 12.0);
}

struct StereoCanvas {
    std::vector<float> left;
    std::vector<float> right;
    std::size_t frames = 0;
    std::uint32_t seed = 0x5A17BEEFu;

    explicit StereoCanvas(std::size_t n) : left(n, 0.0f), right(n, 0.0f), frames(n) {}

    float nextNoise() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
    }

    // Precompute stereo equal-power gains once per note instead of calling sin/cos per sample.
    static void panGains(float pan, float& lGain, float& rGain) {
        const float a = (pan * 0.5f + 0.5f) * static_cast<float>(PI) * 0.5f;
        lGain = std::cos(a);
        rGain = std::sin(a);
    }

    // Warm nylon ukulele / acoustic guitar pluck: mellow harmonics + exponential damping (exact phasor/decay recurrence).
    void pluck(double startSec, double durSec, int midi, float amp, float pan) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(std::max(0.02, durSec) * kRate);
        const double f = midiFreq(midi);
        const double w = 2.0 * PI * f / kRate;
        const double cw = std::cos(w), sw = std::sin(w);
        const float invAttackS = 1.0f / (0.006f * kRate);
        const double dEnv = std::exp(-3.8 / kRate);
        const double d2 = std::exp(-7.2 / kRate);
        const double d3 = std::exp(-11.5 / kRate);
        float lGain = 0.0f, rGain = 0.0f;
        panGains(pan, lGain, rGain);
        const float ampL = amp * lGain, ampR = amp * rGain;
        double c = 1.0, s = 0.0;
        double eEnv = 1.0, e2 = 1.0, e3 = 1.0;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const float att = (i < 265) ? std::min(1.0f, static_cast<float>(i) * invAttackS) : 1.0f;
            const double s2 = 2.0 * s * c;
            const double s3 = s * (3.0 - 4.0 * s * s);
            const float sig = static_cast<float>(s * 0.68 + s2 * (0.24 * e2) + s3 * (0.10 * e3)) * (att * static_cast<float>(eEnv));
            left[idx] += sig * ampL;
            right[idx] += sig * ampR;
            if (++idx == frames) idx = 0;
            const double nc = c * cw - s * sw;
            s = s * cw + c * sw;
            c = nc;
            eEnv *= dEnv;
            e2 *= d2;
            e3 *= d3;
        }
    }

    // Wooden marimba / kalimba bar: round fundamental + short woody overtone (exact phasor/decay recurrence).
    void marimba(double startSec, double durSec, int midi, float amp, float pan) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(std::max(0.02, durSec) * kRate);
        const double f = midiFreq(midi);
        const double w = 2.0 * PI * f / kRate;
        const double cw = std::cos(w), sw = std::sin(w);
        const float invAttackS = 1.0f / (0.004f * kRate);
        const double dEnv = std::exp(-5.2 / kRate);
        const double dOver = std::exp(-18.0 / kRate);
        float lGain = 0.0f, rGain = 0.0f;
        panGains(pan, lGain, rGain);
        const float ampL = amp * lGain, ampR = amp * rGain;
        double c = 1.0, s = 0.0;
        double eEnv = 1.0, eOver = 1.0;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const float att = (i < 178) ? std::min(1.0f, static_cast<float>(i) * invAttackS) : 1.0f;
            const double s2 = 2.0 * s * c;
            const double s4 = 2.0 * s2 * (1.0 - 2.0 * s * s);
            const float sig = static_cast<float>(s * 0.78 + s4 * (0.16 * eOver) + s2 * (0.08 * eOver)) * (att * static_cast<float>(eEnv));
            left[idx] += sig * ampL;
            right[idx] += sig * ampR;
            if (++idx == frames) idx = 0;
            const double nc = c * cw - s * sw;
            s = s * cw + c * sw;
            c = nc;
            eEnv *= dEnv;
            eOver *= dOver;
        }
    }

    // Sweet ocarina / gentle wooden flute lead with subtle vibrato & soft breath envelope.
    void flute(double startSec, double durSec, int midi, float amp, float pan) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(std::max(0.04, durSec) * kRate);
        const double f = midiFreq(midi);
        const double baseStep = 2.0 * PI * f / kRate;
        const double vw = 2.0 * PI * 5.2 / kRate;
        const double vc = std::cos(vw), vs = std::sin(vw);
        double vibrC = 1.0, vibrS = 0.0;
        double phase = 0.0;
        const float invAtt = 1.0f / (0.045f * kRate);
        const float relS = std::min(0.10f, static_cast<float>(durSec) * 0.35f) * kRate;
        const float invRel = 1.0f / std::max(1.0f, relS);
        const float vibRamp = 2.2f / kRate;
        float lGain = 0.0f, rGain = 0.0f;
        panGains(pan, lGain, rGain);
        const float ampL = amp * lGain, ampR = amp * rGain;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const float env = std::min(1.0f, static_cast<float>(i) * invAtt) * std::min(1.0f, static_cast<float>(n - i) * invRel);
            const float vibDepth = std::min(1.0f, static_cast<float>(i) * vibRamp) * 0.0055f;
            phase += baseStep * (1.0 + vibDepth * vibrS);
            const double nvc = vibrC * vc - vibrS * vs;
            vibrS = vibrS * vc + vibrC * vs;
            vibrC = nvc;
            const double sp = std::sin(phase), cp = std::cos(phase);
            const double s2 = 2.0 * sp * cp;
            const double s3 = sp * (3.0 - 4.0 * sp * sp);
            const float sig = static_cast<float>(sp * 0.80 + s2 * 0.15 + s3 * 0.04) * env;
            left[idx] += sig * ampL;
            right[idx] += sig * ampR;
            if (++idx == frames) idx = 0;
        }
    }

    // Warm acoustic upright bass (exact phasor/decay recurrence).
    void bass(double startSec, double durSec, int midi, float amp) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(std::max(0.04, durSec) * kRate);
        const double f = midiFreq(midi);
        const double w = 2.0 * PI * f / kRate;
        const double cw = std::cos(w), sw = std::sin(w);
        const double dEnv = std::exp(-2.1 / kRate);
        const double d2 = std::exp(-4.0 / kRate);
        const float invAtt = 1.0f / (0.012f * kRate);
        const float invRel = 1.0f / (0.05f * kRate);
        const float gain = amp * 0.70710678f; // pan = 0.0 -> cos(pi/4) = sin(pi/4)
        double c = 1.0, s = 0.0;
        double eEnv = 1.0, e2 = 1.0;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const float env = std::min(1.0f, static_cast<float>(i) * invAtt) * std::min(1.0f, static_cast<float>(n - i) * invRel) * static_cast<float>(eEnv);
            const double s2 = 2.0 * s * c;
            const float sample = static_cast<float>(s * 0.82 + s2 * (0.16 * e2)) * (gain * env);
            left[idx] += sample;
            right[idx] += sample;
            if (++idx == frames) idx = 0;
            const double nc = c * cw - s * sw;
            s = s * cw + c * sw;
            c = nc;
            eEnv *= dEnv;
            e2 *= d2;
        }
    }

    // Subtle warm pad chord bed (3 simultaneous phasors + slow stereo drift).
    void pad(double startSec, double durSec, const std::array<int, 3>& notes, float amp) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(std::max(0.1, durSec) * kRate);
        std::array<double, 3> cw{}, sw{}, c{1.0, 1.0, 1.0}, s{0.0, 0.0, 0.0};
        for (int k = 0; k < 3; ++k) {
            const double wk = 2.0 * PI * midiFreq(notes[static_cast<std::size_t>(k)]) / kRate;
            cw[static_cast<std::size_t>(k)] = std::cos(wk);
            sw[static_cast<std::size_t>(k)] = std::sin(wk);
        }
        const double pw = 0.45 / kRate;
        const double pcw = std::cos(pw), psw = std::sin(pw);
        double pc = 1.0, ps = 0.0;
        const float invAtt = 1.0f / (0.35f * kRate);
        const float invRel = 1.0f / (0.40f * kRate);
        const float scale = amp / 3.0f;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const float env = std::min(1.0f, static_cast<float>(i) * invAtt) * std::min(1.0f, static_cast<float>(n - i) * invRel);
            const float v = static_cast<float>(s[0] + s[1] + s[2]) * (scale * env);
            const float p = static_cast<float>(ps) * 0.18f;
            // Small-angle exact-enough linear pan around center (|p| <= 0.18): cos/sin(pi/4 + p*pi/4)
            const float lGain = 0.70710678f * (1.0f - p * 0.785398f);
            const float rGain = 0.70710678f * (1.0f + p * 0.785398f);
            left[idx] += v * lGain;
            right[idx] += v * rGain;
            if (++idx == frames) idx = 0;
            for (int k = 0; k < 3; ++k) {
                const auto u = static_cast<std::size_t>(k);
                const double nc = c[u] * cw[u] - s[u] * sw[u];
                s[u] = s[u] * cw[u] + c[u] * sw[u];
                c[u] = nc;
            }
            const double npc = pc * pcw - ps * psw;
            ps = ps * pcw + pc * psw;
            pc = npc;
        }
    }

    // Gentle wooden tabletop kick & soft brush shaker for cozy cabin groove.
    void woodKick(double startSec, float amp) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(0.13 * kRate);
        const double dF = std::exp(-34.0 / kRate);
        const double dEnv = std::exp(-22.0 / kRate);
        const float invAtt = 1.0f / (0.003f * kRate);
        const float gain = amp * 0.70710678f;
        double phase = 0.0, eF = 1.0, eEnv = 1.0;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const double f = 62.0 + 95.0 * eF;
            phase += 2.0 * PI * f / kRate;
            const float env = std::min(1.0f, static_cast<float>(i) * invAtt) * static_cast<float>(eEnv);
            const float sample = static_cast<float>(std::sin(phase)) * (gain * env);
            left[idx] += sample;
            right[idx] += sample;
            if (++idx == frames) idx = 0;
            eF *= dF;
            eEnv *= dEnv;
        }
    }

    void softShaker(double startSec, float amp, float pan) {
        const std::size_t s0 = static_cast<std::size_t>(std::max(0.0, startSec * kRate));
        const std::size_t n = static_cast<std::size_t>(0.055 * kRate);
        float lGain = 0.0f, rGain = 0.0f;
        panGains(pan, lGain, rGain);
        const float ampL = amp * lGain, ampR = amp * rGain;
        const float invN = 1.0f / static_cast<float>(n);
        float hp = 0.0f, prev = 0.0f, lp = 0.0f;
        std::size_t idx = s0 % frames;
        for (std::size_t i = 0; i < n; ++i) {
            const float k = static_cast<float>(i) * invN;
            const float x = nextNoise();
            hp = 0.72f * (hp + x - prev);
            prev = x;
            lp += 0.30f * (hp - lp);
            const float rem = 1.0f - k;
            const float env = std::min(1.0f, k * 8.0f) * rem * rem * std::sqrt(std::max(0.0f, rem));
            const float s = lp * env;
            left[idx] += s * ampL;
            right[idx] += s * ampR;
            if (++idx == frames) idx = 0;
        }
    }

    // Lightweight wrapped room reverb + gentle soft-clipping to stereo 16-bit PCM.
    std::vector<std::int16_t> finalize(float wet = 0.20f) {
        constexpr std::size_t dL1 = 1543, dL2 = 2719, dR1 = 1811, dR2 = 3067;
        std::vector<float> outL(frames, 0.0f), outR(frames, 0.0f);
        for (std::size_t i = 0; i < frames; ++i) {
            const float dryL = left[i], dryR = right[i];
            const float tapL = left[(i + frames - dL1) % frames] * 0.55f + right[(i + frames - dL2) % frames] * 0.35f;
            const float tapR = right[(i + frames - dR1) % frames] * 0.55f + left[(i + frames - dR2) % frames] * 0.35f;
            outL[i] = dryL + tapL * wet;
            outR[i] = dryR + tapR * wet;
        }
        std::vector<std::int16_t> pcm(frames * 2);
        for (std::size_t i = 0; i < frames; ++i) {
            const float sL = std::tanh(outL[i] * 1.12f);
            const float sR = std::tanh(outR[i] * 1.12f);
            pcm[i * 2] = static_cast<std::int16_t>(std::clamp(sL, -1.0f, 1.0f) * 29500.0f);
            pcm[i * 2 + 1] = static_cast<std::int16_t>(std::clamp(sR, -1.0f, 1.0f) * 29500.0f);
        }
        return pcm;
    }
};

// Track 0: "Tarde na Terra de Ooo" (Menu theme, 96 BPM, 16 bars in F Major, warm whimsical sunset adventure).
std::vector<std::int16_t> composeMenuTheme(const std::atomic<bool>& stop) {
    const double beat = 60.0 / 96.0;
    const double bar = beat * 4.0;
    const std::size_t totalFrames = static_cast<std::size_t>(std::llround(16.0 * bar * kRate));
    StereoCanvas c(totalFrames);

    struct Chord { int bass; std::array<int, 4> uke; };
    // 16 bars: warm Fmaj7 - Dm7 - Bbmaj7 - C7 adventures with Section B lift
    const std::array<Chord, 16> prog = {{
        {41, {53, 57, 60, 64}}, // Fmaj7
        {38, {50, 53, 57, 60}}, // Dm7
        {46, {53, 58, 62, 65}}, // Bbmaj7
        {48, {55, 58, 60, 64}}, // C7
        {45, {52, 55, 60, 64}}, // Am7
        {38, {50, 53, 57, 60}}, // Dm7
        {43, {50, 55, 58, 62}}, // Gm7
        {48, {55, 58, 60, 64}}, // C7
        {41, {53, 57, 60, 64}}, // Fmaj7 (Section B)
        {45, {52, 57, 60, 64}}, // Am7
        {46, {53, 58, 62, 65}}, // Bbmaj7
        {43, {50, 55, 58, 62}}, // Gm7
        {38, {50, 53, 57, 62}}, // Dm9
        {46, {53, 58, 62, 65}}, // Bbmaj7
        {48, {53, 58, 60, 65}}, // C7sus4
        {48, {52, 58, 60, 64}}, // C7
    }};

    for (int b = 0; b < 16; ++b) {
        if (stop.load(std::memory_order_relaxed)) return {};
        const double t0 = b * bar;
        const Chord& ch = prog[static_cast<std::size_t>(b)];
        // Warm soft pad bed
        c.pad(t0, bar + 0.15, {ch.uke[0], ch.uke[1], ch.uke[2]}, 0.048f);
        // Upright bass: beat 1 + gentle fifth pickup on beat 3.5
        c.bass(t0, beat * 2.4, ch.bass, 0.22f);
        c.bass(t0 + beat * 2.5, beat * 1.4, ch.bass + 7, 0.15f);
        // Gentle ukulele fingerpick arpeggio + light island strum feel
        static constexpr int arpIdx[8] = {0, 1, 2, 3, 2, 1, 3, 2};
        for (int s = 0; s < 8; ++s) {
            const float amp = (s == 0 || s == 4) ? 0.14f : 0.095f;
            const float pan = (s % 2 == 0) ? -0.28f : 0.26f;
            c.pluck(t0 + s * beat * 0.5, beat * 1.4, ch.uke[static_cast<std::size_t>(arpIdx[s])], amp, pan);
        }
        // Soft strum on beat 3
        for (int k = 0; k < 4; ++k) {
            c.pluck(t0 + beat * 2.0 + k * 0.016, beat * 1.2, ch.uke[static_cast<std::size_t>(k)], 0.055f, -0.15f + k * 0.10f);
        }
        // Very delicate shaker breath on 2 & 4
        c.softShaker(t0 + beat * 1.0, 0.040f, 0.35f);
        c.softShaker(t0 + beat * 3.0, 0.045f, -0.30f);
    }

    // Whimsical ocarina/flute melody (pairs of {beatStart, beatDur, midiNote})
    struct Note { double at; double dur; int midi; };
    const std::vector<Note> mel = {
        // Section A (bars 1-4)
        {0.0, 1.5, 69}, {1.5, 0.5, 72}, {2.0, 1.0, 74}, {3.0, 1.0, 72},
        {4.0, 1.5, 69}, {5.5, 0.5, 67}, {6.0, 2.0, 65},
        {8.0, 1.0, 69}, {9.0, 1.0, 70}, {10.0, 1.5, 74}, {11.5, 0.5, 72},
        {12.0, 2.5, 72}, {15.0, 1.0, 67},
        // Bars 5-8
        {16.0, 1.5, 72}, {17.5, 0.5, 76}, {18.0, 1.0, 74}, {19.0, 1.0, 72},
        {20.0, 1.5, 69}, {21.5, 0.5, 65}, {22.0, 2.0, 69},
        {24.0, 1.0, 67}, {25.0, 1.0, 69}, {26.0, 1.0, 70}, {27.0, 1.0, 69},
        {28.0, 3.0, 67},
        // Section B (bars 9-12: sunny lift)
        {32.0, 1.0, 77}, {33.0, 1.0, 76}, {34.0, 1.5, 72}, {35.5, 0.5, 74},
        {36.0, 2.0, 76}, {38.0, 1.0, 72}, {39.0, 1.0, 69},
        {40.0, 1.5, 74}, {41.5, 0.5, 76}, {42.0, 1.0, 77}, {43.0, 1.0, 74},
        {44.0, 2.5, 70}, {47.0, 1.0, 72},
        // Bars 13-16: cozy resolution back to F
        {48.0, 1.5, 74}, {49.5, 0.5, 72}, {50.0, 1.0, 69}, {51.0, 1.0, 65},
        {52.0, 1.5, 70}, {53.5, 0.5, 69}, {54.0, 2.0, 67},
        {56.0, 1.5, 69}, {57.5, 0.5, 70}, {58.0, 2.0, 72},
        {60.0, 2.5, 67}, {63.0, 1.0, 69},
    };
    for (const Note& n : mel) {
        if (stop.load(std::memory_order_relaxed)) return {};
        c.flute(n.at * beat, n.dur * beat * 0.96, n.midi, 0.145f, 0.10f);
        // Delicate marimba sparkle doubling long notes softly
        if (n.dur >= 1.5) c.marimba(n.at * beat, n.dur * beat * 0.85, n.midi + 12, 0.042f, -0.32f);
    }
    return c.finalize(0.22f);
}

// Track 1 (normal) & Track 2 (intense low-HP tension): "Duelo na Cabana" (108 BPM, 16 bars in D Major).
// Both share the exact same frame count and beat grid so crossfading when a player drops to <= 8 PV is phase-locked.
std::vector<std::int16_t> composeMatchTheme(const std::atomic<bool>& stop, bool intense) {
    const double beat = 60.0 / 108.0;
    const double bar = beat * 4.0;
    const std::size_t totalFrames = static_cast<std::size_t>(std::llround(16.0 * bar * kRate));
    StereoCanvas c(totalFrames);

    struct Chord { int bass; int fifth; std::array<int, 4> notes; };
    const std::array<Chord, 16> prog = {{
        {38, 45, {50, 54, 57, 61}}, // Dmaj7
        {45, 52, {52, 57, 61, 64}}, // A6
        {47, 54, {54, 59, 62, 66}}, // Bm7
        {43, 50, {50, 55, 59, 62}}, // Gmaj7
        {38, 45, {50, 54, 57, 62}}, // D
        {42, 49, {54, 57, 61, 64}}, // F#m7
        {40, 47, {52, 55, 59, 62}}, // Em7
        {45, 52, {52, 55, 57, 61}}, // A7
        {43, 50, {50, 55, 59, 66}}, // Gmaj7 (Section B)
        {45, 52, {52, 57, 61, 64}}, // A
        {42, 49, {54, 57, 61, 66}}, // F#m7
        {47, 54, {54, 59, 62, 66}}, // Bm7
        {40, 47, {52, 55, 59, 64}}, // Em9
        {43, 50, {50, 55, 59, 62}}, // Gmaj7
        {45, 52, {50, 55, 57, 62}}, // A7sus4
        {45, 52, {52, 55, 57, 61}}, // A7
    }};

    for (int b = 0; b < 16; ++b) {
        if (stop.load(std::memory_order_relaxed)) return {};
        const double t0 = b * bar;
        const Chord& ch = prog[static_cast<std::size_t>(b)];
        c.pad(t0, bar + 0.12, {ch.notes[0], ch.notes[1], ch.notes[2]}, intense ? 0.048f : 0.036f);
        if (intense) {
            // Driving eighth-note octave bassline + urgent heartbeat tabletop kicks
            for (int e = 0; e < 8; ++e) {
                const int n = (e % 2 == 0) ? ch.bass : (e == 3 || e == 7 ? ch.fifth : ch.bass + 12);
                c.bass(t0 + beat * (e * 0.5), beat * 0.48, n, (e % 2 == 0) ? 0.24f : 0.16f);
            }
            for (const double off : {0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5}) {
                const bool accent = (off == 0.5 || off == 1.5 || off == 2.5 || off == 3.5);
                for (int k = 0; k < 3; ++k) {
                    c.pluck(t0 + beat * off + k * 0.008, beat * 0.42, ch.notes[static_cast<std::size_t>(k)] + (accent ? 12 : 0),
                            accent ? 0.072f : 0.045f, -0.38f + k * 0.12f);
                }
            }
            for (const double kpos : {0.0, 1.0, 2.0, 2.5, 3.0, 3.5}) c.woodKick(t0 + beat * kpos, (kpos == 0.0 || kpos == 2.0) ? 0.19f : 0.13f);
            for (int s = 0; s < 16; ++s) {
                c.softShaker(t0 + beat * (s * 0.25), (s % 4 == 2) ? 0.068f : 0.034f, (s % 2 == 0) ? 0.38f : -0.38f);
            }
            // High rhythmic marimba ostinato pulse for extra showdown energy
            for (int s = 0; s < 8; ++s) {
                c.marimba(t0 + beat * (s * 0.5), beat * 0.40, ch.notes[static_cast<std::size_t>(s % 4)] + 12, 0.062f, (s % 2 == 0) ? -0.30f : 0.30f);
            }
        } else {
            // Bouncy tabletop bassline
            c.bass(t0 + beat * 0.0, beat * 1.4, ch.bass, 0.22f);
            c.bass(t0 + beat * 1.5, beat * 0.5, ch.fifth, 0.14f);
            c.bass(t0 + beat * 2.0, beat * 1.4, ch.bass + 12 > 52 ? ch.bass : ch.bass + 7, 0.18f);
            c.bass(t0 + beat * 3.5, beat * 0.5, ch.fifth, 0.13f);
            // Rhythmic acoustic guitar chops on off-beats
            for (const double off : {0.5, 1.5, 2.5, 3.5}) {
                for (int k = 0; k < 3; ++k) {
                    c.pluck(t0 + beat * off + k * 0.010, beat * 0.55, ch.notes[static_cast<std::size_t>(k)], 0.068f, -0.34f + k * 0.08f);
                }
            }
            // Subtle cozy wood percussion groove
            c.woodKick(t0 + beat * 0.0, 0.13f);
            c.woodKick(t0 + beat * 2.5, 0.09f);
            c.softShaker(t0 + beat * 0.5, 0.032f, 0.40f);
            c.softShaker(t0 + beat * 1.0, 0.052f, -0.32f);
            c.softShaker(t0 + beat * 1.5, 0.030f, 0.40f);
            c.softShaker(t0 + beat * 2.0, 0.035f, -0.25f);
            c.softShaker(t0 + beat * 3.0, 0.056f, 0.34f);
            c.softShaker(t0 + beat * 3.5, 0.032f, -0.35f);
        }
    }

    // Playful wooden marimba lead + occasional flute counter-phrase
    struct Note { double at; double dur; int midi; bool leadFlute; };
    const std::vector<Note> mel = {
        // Bars 1-4 (marimba motif)
        {0.0, 0.75, 74, false}, {0.75, 0.75, 73, false}, {1.5, 0.5, 69, false}, {2.0, 1.0, 74, false}, {3.0, 1.0, 78, false},
        {4.0, 1.0, 76, false}, {5.0, 0.5, 74, false}, {5.5, 0.5, 73, false}, {6.0, 1.5, 69, false},
        {8.0, 0.75, 71, false}, {8.75, 0.75, 74, false}, {9.5, 0.5, 78, false}, {10.0, 1.0, 76, false}, {11.0, 1.0, 74, false},
        {12.0, 1.5, 71, false}, {13.5, 0.5, 73, false}, {14.0, 1.5, 74, false},
        // Bars 5-8
        {16.0, 0.75, 78, false}, {16.75, 0.75, 76, false}, {17.5, 0.5, 74, false}, {18.0, 1.0, 78, false}, {19.0, 1.0, 81, false},
        {20.0, 1.0, 78, false}, {21.0, 1.0, 76, false}, {22.0, 1.5, 73, false},
        {24.0, 0.5, 71, false}, {24.5, 0.5, 73, false}, {25.0, 0.5, 74, false}, {25.5, 0.5, 76, false}, {26.0, 1.0, 78, false}, {27.0, 1.0, 74, false},
        {28.0, 2.0, 76, false}, {30.5, 1.0, 73, false},
        // Bars 9-12 (Section B: warm flute sings over gentle marimba chords)
        {32.0, 1.5, 79, true}, {33.5, 0.5, 78, true}, {34.0, 1.0, 74, true}, {35.0, 1.0, 71, true},
        {36.0, 2.0, 76, true}, {38.0, 1.0, 73, true}, {39.0, 1.0, 76, true},
        {40.0, 1.5, 78, true}, {41.5, 0.5, 76, true}, {42.0, 1.0, 73, true}, {43.0, 1.0, 69, true},
        {44.0, 2.5, 74, true}, {47.0, 1.0, 71, true},
        // Bars 13-16 (playful climb back home)
        {48.0, 0.75, 76, false}, {48.75, 0.75, 74, false}, {49.5, 0.5, 71, false}, {50.0, 1.0, 76, false}, {51.0, 1.0, 79, false},
        {52.0, 1.0, 78, false}, {53.0, 1.0, 74, false}, {54.0, 1.5, 71, false},
        {56.0, 1.0, 74, false}, {57.0, 1.0, 76, false}, {58.0, 1.5, 78, false},
        {60.0, 1.5, 76, false}, {62.0, 1.5, 73, false},
    };
    for (const Note& n : mel) {
        if (stop.load(std::memory_order_relaxed)) return {};
        if (n.leadFlute || intense) {
            c.flute(n.at * beat, n.dur * beat * 0.96, n.midi, intense ? 0.145f : 0.135f, 0.12f);
            c.marimba(n.at * beat, n.dur * beat * 0.82, intense ? n.midi : (n.midi - 12), intense ? 0.14f : 0.065f, -0.22f);
        } else {
            c.marimba(n.at * beat, n.dur * beat * 1.15, n.midi, 0.185f, 0.16f);
        }
    }
    return c.finalize(intense ? 0.21f : 0.18f);
}

int trackSlot(MusicTrack t) {
    return t == MusicTrack::Match ? 1 : 0;
}

} // namespace

void AudioBank::init() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    for (std::size_t i = 0; i < sounds_.size(); ++i) sounds_[i] = make(static_cast<Sfx>(i));
    SetAudioStreamBufferSizeDefault(kMusicChunkFrames);
    musicStream_ = LoadAudioStream(kRate, 16, 2);
    if (IsAudioStreamValid(musicStream_)) {
        streamReady_ = true;
        SetAudioStreamVolume(musicStream_, 1.0f);
        PlayAudioStream(musicStream_);
    }
    mixBuf_.assign(static_cast<std::size_t>(kMusicChunkFrames) * 2, 0);
    stopSynth_.store(false, std::memory_order_relaxed);
    menuReady_.store(false, std::memory_order_relaxed);
    matchReady_.store(false, std::memory_order_relaxed);
    // Synthesize stereo background tracks at low priority off the main thread; publish Menu immediately so music starts 3x sooner.
    synthThread_ = std::thread([this] {
        cw::lowerThreadPriority();
        auto menu = composeMenuTheme(stopSynth_);
        if (stopSynth_.load(std::memory_order_relaxed)) return;
        trackPcm_[0] = std::move(menu);
        menuReady_.store(true, std::memory_order_release);

        auto match = composeMatchTheme(stopSynth_, false);
        if (stopSynth_.load(std::memory_order_relaxed)) return;
        auto intense = composeMatchTheme(stopSynth_, true);
        if (stopSynth_.load(std::memory_order_relaxed)) return;
        trackPcm_[1] = std::move(match);
        trackPcm_[2] = std::move(intense);
        matchReady_.store(true, std::memory_order_release);
    });
    ready_ = true;
    setVolume(volume_);
}

void AudioBank::shutdown() {
    stopSynth_.store(true, std::memory_order_relaxed);
    if (synthThread_.joinable()) synthThread_.join();
    if (streamReady_) {
        StopAudioStream(musicStream_);
        UnloadAudioStream(musicStream_);
        streamReady_ = false;
    }
    if (ready_) {
        for (Sound& s : sounds_) if (s.frameCount > 0) UnloadSound(s);
        ready_ = false;
    }
    if (IsAudioDeviceReady()) CloseAudioDevice();
}

void AudioBank::update(float dt) {
    if (!ready_ || !streamReady_) return;
    const bool menuOk = menuReady_.load(std::memory_order_acquire);
    const bool matchOk = matchReady_.load(std::memory_order_acquire);
    if (!menuOk && !matchOk) {
        if (IsAudioStreamProcessed(musicStream_)) {
            std::fill(mixBuf_.begin(), mixBuf_.end(), 0);
            UpdateAudioStream(musicStream_, mixBuf_.data(), kMusicChunkFrames);
        }
        return;
    }
    auto slotReady = [&](int slot) -> bool { return slot == 0 ? menuOk : (slot == 1 ? matchOk : false); };

    if (desiredTrack_ != activeTrack_) {
        if (desiredTrack_ != MusicTrack::None) {
            prevTrack_ = activeTrack_;
            activeTrack_ = desiredTrack_;
            crossfade_ = (prevTrack_ == MusicTrack::None) ? 1.0f : 0.0f;
        } else {
            activeTrack_ = MusicTrack::None;
        }
    }
    if (crossfade_ < 1.0f) {
        crossfade_ = std::min(1.0f, crossfade_ + dt * 1.15f);
        if (crossfade_ >= 1.0f) prevTrack_ = MusicTrack::None;
    }

    const bool wantIntense = musicIntense_ && activeTrack_ == MusicTrack::Match;
    const float targetIntense = wantIntense ? 1.0f : 0.0f;
    intenseBlend_ += (targetIntense - intenseBlend_) * std::min(1.0f, dt * 1.8f);
    if (std::fabs(targetIntense - intenseBlend_) < 0.004f) intenseBlend_ = targetIntense;
    const float targetPitch = 1.0f + 0.045f * intenseBlend_;
    if (std::fabs(targetPitch - streamPitch_) > 0.002f) {
        streamPitch_ = targetPitch;
        SetAudioStreamPitch(musicStream_, streamPitch_);
    }

    const bool shouldPlay = musicEnabled_ && activeTrack_ != MusicTrack::None && musicVolume_ > 0.001f && volume_ > 0.001f;
    const float targetGain = shouldPlay ? (musicVolume_ * (musicDucked_ ? 0.52f : (1.0f + 0.08f * intenseBlend_))) : 0.0f;

    auto sampleTrack = [&](int idx, std::size_t frame, float& outL, float& outR) {
        if (idx == 1 && intenseBlend_ > 0.001f && trackPcm_[2].size() == trackPcm_[1].size()) {
            const float a = 1.0f - intenseBlend_;
            const float b = intenseBlend_;
            outL = static_cast<float>(trackPcm_[1][frame * 2]) * a + static_cast<float>(trackPcm_[2][frame * 2]) * b;
            outR = static_cast<float>(trackPcm_[1][frame * 2 + 1]) * a + static_cast<float>(trackPcm_[2][frame * 2 + 1]) * b;
        } else {
            outL = static_cast<float>(trackPcm_[idx][frame * 2]);
            outR = static_cast<float>(trackPcm_[idx][frame * 2 + 1]);
        }
    };

    while (IsAudioStreamProcessed(musicStream_)) {
        if (gainSmooth_ < 0.0005f && targetGain < 0.0005f) {
            std::fill(mixBuf_.begin(), mixBuf_.end(), 0);
            UpdateAudioStream(musicStream_, mixBuf_.data(), kMusicChunkFrames);
            break;
        }

        const int curIdx = activeTrack_ != MusicTrack::None ? trackSlot(activeTrack_) : -1;
        const int oldIdx = (prevTrack_ != MusicTrack::None && crossfade_ < 0.999f) ? trackSlot(prevTrack_) : -1;
        const std::size_t curLen = (curIdx >= 0 && slotReady(curIdx)) ? (trackPcm_[curIdx].size() / 2) : 0;
        const std::size_t oldLen = (oldIdx >= 0 && slotReady(oldIdx)) ? (trackPcm_[oldIdx].size() / 2) : 0;

        const float stepGain = (targetGain - gainSmooth_) / static_cast<float>(kMusicChunkFrames);
        for (int i = 0; i < kMusicChunkFrames; ++i) {
            gainSmooth_ += stepGain;
            float l = 0.0f, r = 0.0f;
            if (curLen > 0) {
                const std::size_t f = playFrame_[curIdx] % curLen;
                playFrame_[curIdx] = (f + 1) % curLen;
                const float w = (oldLen > 0) ? crossfade_ : 1.0f;
                float tl = 0.0f, tr = 0.0f;
                sampleTrack(curIdx, f, tl, tr);
                l += tl * w;
                r += tr * w;
            }
            if (oldLen > 0) {
                const std::size_t f = playFrame_[oldIdx] % oldLen;
                playFrame_[oldIdx] = (f + 1) % oldLen;
                const float w = 1.0f - crossfade_;
                float tl = 0.0f, tr = 0.0f;
                sampleTrack(oldIdx, f, tl, tr);
                l += tl * w;
                r += tr * w;
            }
            mixBuf_[static_cast<std::size_t>(i) * 2] = static_cast<std::int16_t>(std::clamp(l * gainSmooth_, -32000.0f, 32000.0f));
            mixBuf_[static_cast<std::size_t>(i) * 2 + 1] = static_cast<std::int16_t>(std::clamp(r * gainSmooth_, -32000.0f, 32000.0f));
        }
        UpdateAudioStream(musicStream_, mixBuf_.data(), kMusicChunkFrames);
    }
}

void AudioBank::play(Sfx s, float pitch) {
    if (!ready_ || !enabled_ || volume_ <= 0.001f) return;
    Sound& snd = sounds_[static_cast<std::size_t>(s)];
    if (snd.frameCount == 0) return;
    float finalPitch = pitch;
    if (std::fabs(pitch - 1.0f) < 1e-4f) {
        float jitter = 0.0f;
        switch (s) {
            case Sfx::Click: jitter = 0.045f; break;
            case Sfx::Draw: jitter = 0.065f; break;
            case Sfx::Play: jitter = 0.050f; break;
            case Sfx::Hit: jitter = 0.085f; break;
            case Sfx::Buff: case Sfx::Floop: jitter = 0.040f; break;
            case Sfx::Freeze: case Sfx::Thaw: jitter = 0.035f; break;
            default: break;
        }
        if (jitter > 0.0f) {
            sfxRng_ = sfxRng_ * 1664525u + 1013904223u;
            const float u = static_cast<float>((sfxRng_ >> 8) & 0xFFFFu) / 32767.5f - 1.0f; // -1..1
            finalPitch = 1.0f + u * jitter;
        }
    }
    SetSoundPitch(snd, finalPitch);
    PlaySound(snd);
}

void AudioBank::setVolume(float v) {
    volume_ = std::clamp(v, 0.0f, 1.0f);
    if (ready_) SetMasterVolume(volume_);
}

void AudioBank::setMusicVolume(float v) {
    musicVolume_ = std::clamp(v, 0.0f, 1.0f);
}

} // namespace cw::ui
