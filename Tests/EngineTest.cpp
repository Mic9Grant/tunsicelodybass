// © 2026 Danvion Michael Grant — all rights reserved
// Unit test for the pure-C++ double bass engine (no JUCE needed).
#include "../Source/BassEngine.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); } \
                              else { std::printf ("ok:   " __VA_ARGS__); std::printf ("\n"); } } while (0)

using namespace dbass;

static std::vector<float> renderNote (BassEngine& e, int note, float vel, double sr, double seconds, double holdSeconds)
{
    std::vector<float> out ((size_t) (sr * seconds), 0.0f);
    e.noteOn (note, vel);
    const int holdN = (int) (sr * holdSeconds);
    int pos = 0;
    const int total = (int) out.size();
    while (pos < total)
    {
        int n = std::min (256, total - pos);
        if (pos < holdN && pos + n > holdN) n = holdN - pos;
        e.render (out.data() + pos, n);
        pos += n;
        if (pos == holdN) e.noteOff (note);
    }
    return out;
}

/** Autocorrelation pitch estimate within +-15% of the expected frequency. */
static double measurePitch (const std::vector<float>& x, double sr, size_t start, size_t len, double expected)
{
    const int minLag = (int) (sr / (expected * 1.15)), maxLag = (int) (sr / (expected * 0.87));
    double best = -1e30; int bestLag = minLag;
    std::vector<double> r ((size_t) maxLag + 2, 0.0);
    for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
    {
        double s = 0;
        for (size_t i = start; i < start + len; ++i) s += (double) x[i] * x[i + (size_t) lag];
        r[(size_t) lag] = s;
    }
    for (int lag = minLag; lag <= maxLag; ++lag)
        if (r[(size_t) lag] > best) { best = r[(size_t) lag]; bestLag = lag; }
    const double a = r[(size_t) bestLag - 1], b = r[(size_t) bestLag], c = r[(size_t) bestLag + 1];
    const double shift = 0.5 * (a - c) / (a - 2 * b + c);
    return sr / ((double) bestLag + shift);
}

static double peakOf (const std::vector<float>& x, size_t a = 0, size_t b = 0)
{
    if (b == 0) b = x.size();
    double p = 0;
    for (size_t i = a; i < b; ++i) p = std::max (p, (double) std::abs (x[i]));
    return p;
}

static bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        BassEngine e;
        e.prepare (sr);
        EngineParams p;
        p.vibrato = 0.0f; p.humanize = 0.0f; p.sustain = 0.6f; p.decayMs = 1500.0f;
        e.setParams (p);

        double worst = 0;
        for (int note : { 28, 33, 40, 45, 52, 57, 64, 67 })
        {
            e.reset(); e.setParams (p);
            auto x = renderNote (e, note, 0.6f, sr, 1.0, 0.9);
            const double expected = Voice::noteHz (note);
            const double f = measurePitch (x, sr, (size_t) (0.35 * sr), (size_t) (0.25 * sr), expected);
            const double cents = 1200.0 * std::log2 (f / expected);
            worst = std::max (worst, std::abs (cents));
            if (std::abs (cents) > 6.0) std::printf ("   note %d: %.2f Hz vs %.2f Hz (%.1f cents)\n", note, f, expected, cents);
        }
        CHECK (worst < 6.0, "tuning at %.0f Hz: worst error %.2f cents", sr, worst);
    }

    const double sr = 48000.0;
    BassEngine e;
    e.prepare (sr);
    EngineParams p;
    e.setParams (p);

    // loudness & finiteness across the range
    double maxPeak = 0, minPeak = 1e9;
    bool finite = true;
    for (int note = 24; note <= 95; note += 5)
        for (float v : { 0.2f, 0.6f, 1.0f })
        {
            e.reset(); e.setParams (p);
            auto x = renderNote (e, note, v, sr, 0.8, 0.5);
            finite = finite && allFinite (x);
            const double pk = peakOf (x);
            maxPeak = std::max (maxPeak, pk);
            if (v > 0.5f) minPeak = std::min (minPeak, pk);
        }
    CHECK (finite, "all output finite");
    std::printf ("   peak range (vel>=0.6): %.3f .. %.3f\n", minPeak, maxPeak);
    CHECK (maxPeak < 1.0 && minPeak > 0.03, "levels sensible (max %.3f, min %.3f)", maxPeak, minPeak);

    // velocity: hard louder than soft
    e.reset(); e.setParams (p);
    auto soft = renderNote (e, 40, 0.3f, sr, 0.5, 0.4);
    e.reset(); e.setParams (p);
    auto hard = renderNote (e, 40, 1.0f, sr, 0.5, 0.4);
    CHECK (peakOf (hard) > peakOf (soft) * 1.5, "hard pluck louder (%.3f vs %.3f)", peakOf (hard), peakOf (soft));

    // release brings it to silence
    e.reset(); e.setParams (p);
    auto rel = renderNote (e, 40, 0.8f, sr, 1.2, 0.3);
    CHECK (peakOf (rel, (size_t) (0.75 * sr), rel.size()) < 1e-3, "silent after release (%.6f)", peakOf (rel, (size_t) (0.75 * sr), rel.size()));
    CHECK (e.activeVoiceCount() == 0, "voice freed after release");

    // determinism
    e.reset(); e.setParams (p);
    auto a1 = renderNote (e, 45, 0.7f, sr, 0.5, 0.3);
    e.reset(); e.setParams (p);
    auto a2 = renderNote (e, 45, 0.7f, sr, 0.5, 0.3);
    CHECK (a1 == a2, "reset + same input gives identical output");

    // poly / mono / legato voice handling
    std::vector<float> buf (512);
    e.reset(); p.mode = Poly; e.setParams (p);
    e.noteOn (40, 0.8f); e.noteOn (43, 0.8f); e.noteOn (47, 0.8f);
    e.render (buf.data(), 512);
    CHECK (e.activeVoiceCount() == 3, "poly: 3 notes -> 3 voices");

    p.mode = Mono; e.setParams (p); e.render (buf.data(), 512);
    e.reset(); e.setParams (p);
    e.noteOn (40, 0.8f); e.render (buf.data(), 512);
    e.noteOn (43, 0.8f); e.render (buf.data(), 512);
    CHECK (e.activeVoiceCount() == 1 && e.getVoice (0).getNote() == 43, "mono: last note wins on one voice");
    e.noteOff (43); e.render (buf.data(), 512);
    CHECK (e.getVoice (0).getNote() == 40 && e.getVoice (0).isGateOn(), "mono: returns to held note");

    p.mode = Legato; p.vibrato = 0; p.humanize = 0; e.setParams (p);
    e.reset(); e.setParams (p);
    e.noteOn (40, 0.8f);
    for (int i = 0; i < 40; ++i) e.render (buf.data(), 512);
    const float envBefore = e.getVoice (0).getEnvelope();
    e.noteOn (45, 0.8f);
    e.render (buf.data(), 64);
    const float envAfter = e.getVoice (0).getEnvelope();
    CHECK (envAfter > envBefore * 0.9f, "legato: no re-attack (env %.3f -> %.3f)", envBefore, envAfter);
    for (int i = 0; i < 40; ++i) e.render (buf.data(), 512);
    const double fl = e.getVoice (0).getCurrentFrequency();
    CHECK (std::abs (1200 * std::log2 (fl / Voice::noteHz (45))) < 3.0, "legato: glides to new pitch (%.2f Hz)", fl);

    // pitch bend
    e.reset(); p.mode = Poly; e.setParams (p);
    e.setPitchBend (2.0f);
    e.noteOn (40, 0.8f);
    for (int i = 0; i < 40; ++i) e.render (buf.data(), 512);
    const double fb = e.getVoice (0).getCurrentFrequency();
    CHECK (std::abs (1200 * std::log2 (fb / Voice::noteHz (42))) < 3.0, "pitch bend +2 st (%.2f Hz)", fb);

    // sustain pedal
    e.reset(); e.setParams (p);
    e.setSustainPedal (true);
    e.noteOn (40, 0.8f); e.render (buf.data(), 512);
    e.noteOff (40);
    for (int i = 0; i < 40; ++i) e.render (buf.data(), 512);
    CHECK (e.activeVoiceCount() == 1, "pedal holds note");
    e.setSustainPedal (false);
    for (int i = 0; i < 100; ++i) e.render (buf.data(), 512);
    CHECK (e.activeVoiceCount() == 0, "pedal up releases");

    // 9 notes in poly steal without crashing
    e.reset(); e.setParams (p);
    for (int n = 0; n < 12; ++n) { e.noteOn (30 + n, 0.7f); e.render (buf.data(), 64); }
    CHECK (e.activeVoiceCount() == BassEngine::kMaxVoices, "voice stealing caps at %d", BassEngine::kMaxVoices);

    std::printf (failures == 0 ? "\nALL ENGINE TESTS PASSED\n" : "\n%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
