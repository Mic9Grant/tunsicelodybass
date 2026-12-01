// © 2026 Danvion Michael Grant — all rights reserved
//
// Tunsicelody Double Bass - sound engine (pure C++, no JUCE dependency).
//
// Each voice is a plucked-string model (Karplus-Strong style delay loop with a
// fractional delay, loss filter and pluck-position comb), plus:
//   - a velocity-mapped pitch drop (hard plucks start sharp, then settle)
//   - a short "growl" saw layer that only barks on the transient
//   - a band-passed wood-click noise burst on harder notes
//   - a 12 dB/oct low-pass with velocity tracking and a pluck envelope
//   - asymmetric saturation for warm 2nd/3rd harmonics
//   - a short-sustain amplitude envelope (A/D/S/R)
// The summed voices go through a hollow-body stage (Helmholtz bloom, wood
// knock, boxiness scoop) whose depth is set by the Tone control.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dbass
{
constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

//==============================================================================
struct SplitMix64
{
    uint64_t state = 0x5eedba55ull;

    void seed (uint64_t s) noexcept { state = s; }

    uint64_t next() noexcept
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    float unipolar() noexcept { return (float) ((double) (next() >> 40) * (1.0 / 16777216.0)); }
    float bipolar() noexcept  { return unipolar() * 2.0f - 1.0f; }
};

//==============================================================================
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void reset() noexcept { z1 = z2 = 0.0f; }

    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void lowpass (double sr, double f, double q) noexcept
    {
        double cs, alpha;
        prep (sr, f, q, cs, alpha);
        set ((1.0 - cs) * 0.5, 1.0 - cs, (1.0 - cs) * 0.5, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }

    void highpass (double sr, double f, double q) noexcept
    {
        double cs, alpha;
        prep (sr, f, q, cs, alpha);
        set ((1.0 + cs) * 0.5, -(1.0 + cs), (1.0 + cs) * 0.5, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }

    void bandpass (double sr, double f, double q) noexcept
    {
        double cs, alpha;
        prep (sr, f, q, cs, alpha);
        set (alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
    }

    void peak (double sr, double f, double q, double gainDb) noexcept
    {
        double cs, alpha;
        prep (sr, f, q, cs, alpha);
        const double A = std::pow (10.0, gainDb / 40.0);
        set (1.0 + alpha * A, -2.0 * cs, 1.0 - alpha * A, 1.0 + alpha / A, -2.0 * cs, 1.0 - alpha / A);
    }

private:
    static void prep (double sr, double f, double q, double& cs, double& alpha) noexcept
    {
        f = std::clamp (f, 10.0, sr * 0.45);
        const double w = kTwoPi * f / sr;
        cs    = std::cos (w);
        alpha = std::sin (w) / (2.0 * std::max (q, 0.1));
    }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        b0 = (float) (nb0 / na0);
        b1 = (float) (nb1 / na0);
        b2 = (float) (nb2 / na0);
        a1 = (float) (na1 / na0);
        a2 = (float) (na2 / na0);
    }
};

//==============================================================================
struct EngineParams
{
    float expression = 0.5f;    // growl / bark amount, 0..1
    float dynamics   = 0.7f;    // velocity sensitivity, 0..1
    float vibrato    = 0.15f;   // delayed vibrato depth, 0..1
    float tone       = 0.7f;    // hollow-body wood resonance, 0..1
    float filterHz   = 1400.0f; // low-pass cutoff
    float resonance  = 0.25f;   // low-pass resonance, 0..1
    float attackMs   = 8.0f;
    float decayMs    = 650.0f;
    float sustain    = 0.25f;   // 0..1
    float releaseMs  = 120.0f;
    int   mode       = 0;       // 0 = Poly, 1 = Mono, 2 = Legato
    float humanize   = 1.0f;    // per-note pitch drift / scoop, 0..1
};

enum PlayMode { Poly = 0, Mono = 1, Legato = 2 };

//==============================================================================
struct Envelope
{
    enum Stage { Off, Attack, Decay, Sustain, Release };

    Stage stage = Off;
    float value = 0.0f;
    float attackInc = 0.01f, decayCoef = 0.999f, releaseCoef = 0.999f, sustain = 0.25f;

    void configure (double sr, float attackMs, float decayMs, float sustainLevel, float releaseMs) noexcept
    {
        attackInc   = (float) (1.0 / std::max (1.0, attackMs * 0.001 * sr));
        decayCoef   = (float) std::exp (-4.6 / std::max (1.0, decayMs * 0.001 * sr));
        releaseCoef = (float) std::exp (-6.9 / std::max (1.0, releaseMs * 0.001 * sr));
        sustain     = std::clamp (sustainLevel, 0.0f, 1.0f);
    }

    void trigger() noexcept { stage = Attack; }
    void release() noexcept { if (stage != Off) stage = Release; }

    inline float next() noexcept
    {
        switch (stage)
        {
            case Attack:
                value += attackInc;
                if (value >= 1.0f) { value = 1.0f; stage = Decay; }
                break;
            case Decay:
                value = sustain + (value - sustain) * decayCoef;
                if (std::abs (value - sustain) < 1.0e-4f) { value = sustain; stage = Sustain; }
                break;
            case Sustain:
                value = sustain;
                if (sustain <= 1.0e-4f) { value = 0.0f; stage = Off; }
                break;
            case Release:
                value *= releaseCoef;
                if (value < 1.0e-4f) { value = 0.0f; stage = Off; }
                break;
            case Off:
            default:
                value = 0.0f;
                break;
        }
        return value;
    }
};

//==============================================================================
class Voice
{
public:
    static constexpr int kLineSize = 8192;      // enough for ~6 Hz at 48 kHz, ~12 Hz at 96 kHz
    static constexpr int kLineMask = kLineSize - 1;
    static constexpr float kOutputScale = 0.9f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.assign ((size_t) kLineSize, 0.0f);
        fadeLen = std::max (8, (int) (0.002 * sr));
        glideCoef = (float) (1.0 - std::exp (-1.0 / (0.045 * sr)));
        hardReset();
    }

    void hardReset() noexcept
    {
        std::fill (line.begin(), line.end(), 0.0f);
        active = false; gate = false; keyDown = false; pendingStart = false; killing = false;
        fadeRemaining = 0; note = -1; env.stage = Envelope::Off; env.value = 0.0f;
        lpf.reset(); clickBP.reset();
    }

    void configure (const EngineParams& p) noexcept
    {
        env.configure (sr, p.attackMs, p.decayMs, p.sustain, p.releaseMs);
    }

    bool  isActive() const noexcept       { return active; }
    bool  isGateOn() const noexcept       { return gate; }
    int   getNote() const noexcept        { return note; }
    float getEnvelope() const noexcept    { return env.value; }
    float getLastVelocity() const noexcept { return rawVelocity; }
    double getCurrentFrequency() const noexcept { return lastFreq; }
    bool  isMuted() const noexcept        { return muted; }

    bool     keyDown    = false;
    uint64_t startOrder = 0;

    /** Starts a fresh pluck. If the voice is still sounding it fades out (2 ms) first. */
    void pluck (int newNote, float vel, uint64_t order, uint64_t seedValue) noexcept
    {
        pendingNote = newNote; pendingVel = vel; pendingSeed = seedValue;
        note = newNote; startOrder = order; keyDown = true; gate = true; killing = false;
        rawVelocity = vel;
        fadeRemaining = (active && env.value > 1.0e-3f) ? fadeLen : 0;
        pendingStart = true;
        active = true;
    }

    /** Slides to a new note without re-attacking (hammer-on / slide). */
    void legatoTo (int newNote, float vel) noexcept
    {
        if (pendingStart) { pluck (newNote, vel, startOrder, pendingSeed); return; }
        note = newNote; targetSemis = (double) newNote; keyDown = true; gate = true;
        if (env.stage == Envelope::Release || env.stage == Envelope::Off) env.trigger();
        const double f0 = noteHz (newNote);
        setDecay (f0);
        startExciter (0.3f, std::max (4, (int) (sr * 0.0015)), f0);
    }

    void release() noexcept
    {
        gate = false;
        env.release();
    }

    void kill() noexcept
    {
        if (! active) return;
        pendingStart = false; killing = true; gate = false; keyDown = false;
        fadeRemaining = fadeLen;
    }

    void render (float* out, int numSamples, const EngineParams& p, float bendSemis, float mod) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (! active) return;

            float fadeGain = 1.0f;
            if (pendingStart || killing)
            {
                if (fadeRemaining > 0)
                {
                    fadeGain = (float) fadeRemaining / (float) fadeLen;
                    --fadeRemaining;
                }
                else if (killing)
                {
                    hardReset();
                    return;
                }
                else
                {
                    startNow (p);
                }
            }

            out[i] += renderSample (p, bendSemis, mod) * fadeGain;

            if (env.stage == Envelope::Off && ! pendingStart)
            {
                active = false;
                return;
            }
        }
    }

    static double noteHz (double semis) noexcept { return 440.0 * std::exp2 ((semis - 69.0) / 12.0); }

private:
    void startNow (const EngineParams& p) noexcept
    {
        pendingStart = false;
        rng.seed (pendingSeed);
        std::fill (line.begin(), line.end(), 0.0f);
        writePos = 0; lp = 0.0f; lpf.reset(); clickBP.reset();

        note = pendingNote;
        const float raw = std::clamp (pendingVel, 0.0f, 1.0f);
        const float dyn = std::clamp (p.dynamics, 0.0f, 1.0f);
        const float expr = std::clamp (p.expression, 0.0f, 1.0f);
        velT    = 0.7f * (1.0f - dyn) + raw * dyn;
        gainVel = (1.0f - dyn) * 0.8f + dyn * (0.12f + 0.88f * std::pow (raw, 1.4f));
        muted   = (raw < 0.12f && dyn > 0.2f);   // very soft notes become muted "ghost" thumps

        semis = targetSemis = (double) note;
        drift = p.humanize * 3.0f * rng.bipolar();
        pitchEnv = 35.0f * velT * velT * (0.4f + 0.6f * expr) - p.humanize * 6.0f * (1.0f - velT);
        pitchEnvCoef = (float) std::exp (-1.0 / (0.045 * sr));

        const double f0 = noteHz (note);
        loss = muted ? 0.25f : std::clamp (0.42f + 0.30f * velT + 0.004f * (float) (note - 40), 0.3f, 0.92f);
        lossDelay = (1.0 - loss) / loss;
        setDecay (f0);

        const double period = sr / f0;
        const int width = std::max (4, (int) std::min (sr * (0.0042 - 0.0030 * velT), 0.45 * period));
        startExciter (0.9f, width, f0);
        excNoise = 0.25f * velT;

        clickAmp = muted ? 0.12f
                         : std::max (0.0f, (velT - 0.3f) / 0.7f) * (0.25f + 0.75f * expr) * 0.35f;
        clickEnv = 1.0f;
        clickCoef = (float) std::exp (-1.0 / (0.006 * sr));
        clickBP.bandpass (sr, 1000.0 + 800.0 * velT, 1.4);

        growlAmp = muted ? 0.0f : expr * velT * velT * 0.35f;
        growlEnv = 1.0f;
        growlCoef = (float) std::exp (-1.0 / (0.07 * sr));
        sawPhase = 0.0; subPhase = 0.0;

        filterEnv = 1.0f;
        filterEnvCoef = (float) std::exp (-1.0 / (0.09 * sr));
        filterCounter = 0;

        drive = 1.0f + 2.5f * expr * velT;
        tanhBias = std::tanh (drive * kSatBias);
        satNorm = 1.0f / (drive * (1.0f - tanhBias * tanhBias));

        vibPhase = rng.unipolar();
        vibRate  = 5.0f + 0.6f * rng.unipolar();
        vibOnset = 0.0f;
        age = 0;

        env.value = 0.0f;
        env.trigger();
    }

    void setDecay (double f0) noexcept
    {
        const double t60 = muted ? 0.07 : std::clamp (3.2 * std::pow (41.2 / f0, 0.45), 0.6, 4.0);
        loopGain    = (float) std::pow (10.0, -3.0 / (f0 * t60));
        releaseGain = (float) std::pow (10.0, -3.0 / (f0 * 0.18));
    }

    void startExciter (float amp, int width, double f0) noexcept
    {
        excAmp = amp; excWidth = width; excPos = 0;
        excPluckPos = std::clamp ((int) std::lround (0.2 * sr / f0), 1, kLineSize / 2);
        excLen = excWidth + excPluckPos;
    }

    inline float pulse (int k) noexcept
    {
        if (k < 0 || k >= excWidth) return 0.0f;
        const float s = (float) std::sin (kPi * ((double) k + 0.5) / (double) excWidth);
        return excAmp * s * s * (1.0f + excNoise * rng.bipolar());
    }

    static inline float polyBlep (double t, double dt) noexcept
    {
        if (t < dt)        { t /= dt;               return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt)  { t = (t - 1.0) / dt;    return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }

    inline float renderSample (const EngineParams& p, float bendSemis, float mod) noexcept
    {
        // ---- pitch ----------------------------------------------------------
        semis += (targetSemis - semis) * glideCoef;
        pitchEnv *= pitchEnvCoef;
        ++age;
        if (age > (uint64_t) (0.12 * sr))
            vibOnset = std::min (1.0f, vibOnset + (float) (1.0 / (0.35 * sr)));
        vibPhase += vibRate / (float) sr;
        if (vibPhase >= 1.0f) vibPhase -= 1.0f;
        const float vibCents = (p.vibrato * 20.0f * vibOnset + mod * 30.0f)
                             * (float) std::sin (kTwoPi * vibPhase);
        const double cents = (double) (pitchEnv + drift + vibCents) + (double) bendSemis * 100.0;
        const double f = 440.0 * std::exp2 ((semis - 69.0) / 12.0 + cents / 1200.0);
        lastFreq = f;

        // ---- plucked string loop -------------------------------------------
        const double L = std::clamp (sr / f - lossDelay, 2.0, (double) (kLineSize - 4));
        const double rp = (double) writePos - L;
        const double fl = std::floor (rp);
        const int ip = (int) fl;
        const float frac = (float) (rp - fl);
        const float s0 = line[(size_t) (ip & kLineMask)];
        const float s1 = line[(size_t) ((ip + 1) & kLineMask)];
        const float y = s0 + frac * (s1 - s0);
        lp += loss * (y - lp);

        float ex = 0.0f;
        if (excPos < excLen) { ex = pulse (excPos) - pulse (excPos - excPluckPos); ++excPos; }

        line[(size_t) writePos] = lp * (gate ? loopGain : releaseGain) + ex;
        writePos = (writePos + 1) & kLineMask;

        // ---- growl (transient-only saw) and round sub -----------------------
        const double dt = f / sr;
        float growl = 0.0f;
        if (growlAmp * growlEnv > 1.0e-5f)
        {
            sawPhase += dt;
            if (sawPhase >= 1.0) sawPhase -= 1.0;
            growl = ((float) (2.0 * sawPhase - 1.0) - polyBlep (sawPhase, dt)) * growlAmp * growlEnv;
            growlEnv *= growlCoef;
        }
        subPhase += dt;
        if (subPhase >= 1.0) subPhase -= 1.0;
        const float sub = 0.12f * (float) std::sin (kTwoPi * subPhase);

        // ---- 12 dB low-pass with velocity tracking + pluck envelope ---------
        if ((filterCounter++ & 15) == 0)
        {
            const double cutoff = (double) p.filterHz * (0.55 + 0.9 * velT) * (1.0 + 1.3 * filterEnv);
            lpf.lowpass (sr, cutoff, 0.6 + 3.0 * (double) p.resonance);
        }
        filterEnv *= filterEnvCoef;
        float x = lpf.process (y + sub + growl);

        // ---- asymmetric saturation ("mwah") ---------------------------------
        x = (std::tanh (drive * (x + kSatBias)) - tanhBias) * satNorm;

        // ---- wood click -----------------------------------------------------
        float c = 0.0f;
        if (clickEnv > 1.0e-4f)
        {
            c = clickBP.process (rng.bipolar()) * clickEnv * clickAmp;
            clickEnv *= clickCoef;
        }

        const float e = env.next();
        return (x * e + c) * gainVel * kOutputScale;
    }

    static constexpr float kSatBias = 0.18f;

    double sr = 48000.0;
    std::vector<float> line;
    int writePos = 0;

    bool active = false, gate = false, pendingStart = false, killing = false, muted = false;
    int fadeRemaining = 0, fadeLen = 96;
    int note = -1, pendingNote = -1;
    float pendingVel = 0.0f, rawVelocity = 0.0f;
    uint64_t pendingSeed = 0;

    SplitMix64 rng;
    Envelope env;
    Biquad lpf, clickBP;

    float velT = 0.7f, gainVel = 0.8f;
    double semis = 40.0, targetSemis = 40.0, lastFreq = 0.0;
    float glideCoef = 0.001f;
    float drift = 0.0f, pitchEnv = 0.0f, pitchEnvCoef = 0.999f;

    float loss = 0.5f, lp = 0.0f, loopGain = 0.999f, releaseGain = 0.99f;
    double lossDelay = 1.0;

    float excAmp = 0.9f, excNoise = 0.0f;
    int excWidth = 100, excPluckPos = 100, excLen = 0, excPos = 0;

    float clickAmp = 0.0f, clickEnv = 0.0f, clickCoef = 0.99f;
    float growlAmp = 0.0f, growlEnv = 0.0f, growlCoef = 0.99f;
    double sawPhase = 0.0, subPhase = 0.0;

    float filterEnv = 0.0f, filterEnvCoef = 0.99f;
    uint32_t filterCounter = 0;

    float drive = 1.0f, tanhBias = 0.0f, satNorm = 1.0f;

    float vibPhase = 0.0f, vibRate = 5.0f, vibOnset = 0.0f;
    uint64_t age = 0;
};

//==============================================================================
class BassEngine
{
public:
    static constexpr int kMaxVoices = 8;
    static constexpr uint64_t kDefaultSeed = 0x7d0b1e5ba55ull;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& v : voices) v.prepare (sr);
        reset();
    }

    /** Silences everything and reseeds, so the same input always gives the same output. */
    void reset() noexcept
    {
        for (auto& v : voices) v.hardReset();
        seedGen.seed (kDefaultSeed);
        heldCount = 0; pedal = false; bend = 0.0f; mod = 0.0f; order = 0;
        lastTone = -1.0f;
        updateBody();
        hp.reset(); bloom.reset(); knock.reset(); scoop.reset(); top.reset();
        for (auto& v : voices) v.configure (params);
    }

    void setParams (const EngineParams& p) noexcept
    {
        if (p.mode != params.mode)
        {
            for (auto& v : voices) v.kill();
            heldCount = 0;
        }
        params = p;
        for (auto& v : voices) v.configure (params);
        if (std::abs (params.tone - lastTone) > 1.0e-4f) updateBody();
    }

    const EngineParams& getParams() const noexcept { return params; }

    void setPitchBend (float semitones) noexcept { bend = semitones; }
    void setModWheel (float amount) noexcept     { mod = std::clamp (amount, 0.0f, 1.0f); }

    void setSustainPedal (bool down) noexcept
    {
        pedal = down;
        if (! down)
            for (auto& v : voices)
                if (v.isActive() && v.isGateOn() && ! v.keyDown)
                    v.release();
    }

    void noteOn (int note, float velocity) noexcept
    {
        if (velocity <= 0.0f) { noteOff (note); return; }
        velocity = std::clamp (velocity, 0.0f, 1.0f);
        const uint64_t seedValue = seedGen.next();

        if (params.mode == Poly)
        {
            Voice* target = nullptr;
            for (auto& v : voices)
                if (v.isActive() && v.getNote() == note) { target = &v; break; }   // same string: re-pluck
            if (target == nullptr)
                for (auto& v : voices)
                    if (! v.isActive()) { target = &v; break; }
            if (target == nullptr)   // steal: oldest released voice first, then oldest overall
            {
                for (auto& v : voices)
                    if (! v.isGateOn() && (target == nullptr || v.startOrder < target->startOrder)) target = &v;
                if (target == nullptr)
                    for (auto& v : voices)
                        if (target == nullptr || v.startOrder < target->startOrder) target = &v;
            }
            target->pluck (note, velocity, ++order, seedValue);
            return;
        }

        // Mono / Legato: one voice, last-note priority with a held-note stack
        removeHeld (note);
        if (heldCount == (int) held.size()) removeHeldAt (0);
        held[(size_t) heldCount++] = note;

        Voice& v = voices[0];
        if (params.mode == Legato && v.isActive() && v.isGateOn() && heldCount > 1)
            v.legatoTo (note, velocity);
        else
            v.pluck (note, velocity, ++order, seedValue);
    }

    void noteOff (int note) noexcept
    {
        if (params.mode == Poly)
        {
            for (auto& v : voices)
                if (v.isActive() && v.getNote() == note && v.keyDown)
                {
                    v.keyDown = false;
                    if (! pedal) v.release();
                }
            return;
        }

        removeHeld (note);
        Voice& v = voices[0];
        if (v.isActive() && v.getNote() == note && v.keyDown)
        {
            if (heldCount > 0)
            {
                const int back = held[(size_t) (heldCount - 1)];
                if (params.mode == Legato) v.legatoTo (back, v.getLastVelocity());
                else                       v.pluck (back, v.getLastVelocity(), ++order, seedGen.next());
            }
            else
            {
                v.keyDown = false;
                if (! pedal) v.release();
            }
        }
    }

    void allNotesOff() noexcept
    {
        heldCount = 0;
        for (auto& v : voices)
            if (v.isActive()) { v.keyDown = false; v.release(); }
    }

    void panic() noexcept
    {
        heldCount = 0;
        for (auto& v : voices) v.kill();
    }

    /** Overwrites out[0..n) with the mono instrument signal. */
    void render (float* out, int numSamples) noexcept
    {
        std::fill (out, out + numSamples, 0.0f);
        for (auto& v : voices)
            if (v.isActive())
                v.render (out, numSamples, params, bend, mod);

        for (int i = 0; i < numSamples; ++i)
        {
            float x = hp.process (out[i]);
            x = bloom.process (x);
            x = knock.process (x);
            x = scoop.process (x);
            out[i] = top.process (x);
        }
    }

    int activeVoiceCount() const noexcept
    {
        int n = 0;
        for (auto& v : voices) n += v.isActive() ? 1 : 0;
        return n;
    }

    const Voice& getVoice (int i) const noexcept { return voices[(size_t) i]; }

private:
    void updateBody() noexcept
    {
        const double t = std::clamp ((double) params.tone, 0.0, 1.0);
        lastTone = params.tone;
        hp.highpass (sr, 35.0, 0.707);
        bloom.peak (sr, 82.0, 1.4, 4.5 * t);      // Helmholtz air resonance
        knock.peak (sr, 220.0, 1.8, 3.5 * t);     // spruce-top wood knock
        scoop.peak (sr, 430.0, 1.3, -4.5 * t);    // clear out cardboard boxiness
        top.lowpass (sr, 4500.0 - 1200.0 * t, 0.707);
    }

    void removeHeld (int note) noexcept
    {
        for (int i = 0; i < heldCount; ++i)
            if (held[(size_t) i] == note) { removeHeldAt (i); return; }
    }

    void removeHeldAt (int index) noexcept
    {
        for (int i = index; i < heldCount - 1; ++i) held[(size_t) i] = held[(size_t) i + 1];
        --heldCount;
    }

    double sr = 48000.0;
    std::array<Voice, kMaxVoices> voices;
    EngineParams params;
    float bend = 0.0f, mod = 0.0f, lastTone = -1.0f;
    bool pedal = false;
    uint64_t order = 0;
    SplitMix64 seedGen;
    std::array<int, 16> held {};
    int heldCount = 0;
    Biquad hp, bloom, knock, scoop, top;
};

} // namespace dbass
