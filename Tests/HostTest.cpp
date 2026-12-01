// © 2026 Danvion Michael Grant — all rights reserved
// Offline host test: runs the real processor and editor the way a DAW would.
//   HostTest                      -> run all checks
//   HostTest --snapshot out.png   -> render the plugin window at 2x
//   HostTest --demo out.wav       -> render a short walking-bass demo
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstring>

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::printf ("%s %s\n", ok ? "ok:  " : "FAIL:", what.toRawUTF8());
    if (! ok) ++failures;
}

struct FakePlayHead : public AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (playing);
        info.setTimeSignature (AudioPlayHead::TimeSignature { 4, 4 });
        return info;
    }
};

struct Event { int sample; MidiMessage msg; };

/** Renders the processor in blocks, delivering each event at its exact sample. */
static AudioBuffer<float> run (TunsicelodyBassProcessor& p, std::vector<Event> events, int totalSamples, int block = 512,
                               FakePlayHead* head = nullptr)
{
    AudioBuffer<float> out (2, totalSamples);
    AudioBuffer<float> buf (2, block);
    std::sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.sample < b.sample; });
    for (int pos = 0; pos < totalSamples; pos += block)
    {
        const int n = jmin (block, totalSamples - pos);
        buf.setSize (2, n, false, false, true);
        MidiBuffer midi;
        for (auto& e : events)
            if (e.sample >= pos && e.sample < pos + n)
                midi.addEvent (e.msg, e.sample - pos);
        if (head != nullptr) head->ppq = (double) pos / p.getSampleRate() * head->bpm / 60.0;
        p.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, pos, buf, ch, 0, n);
    }
    return out;
}

static void setParam (TunsicelodyBassProcessor& p, const String& id, float realValue)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (realValue));
}

static int firstNonSilent (const AudioBuffer<float>& b, float thresh = 1.0e-7f)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (0, i)) > thresh || std::abs (b.getSample (1, i)) > thresh) return i;
    return -1;
}

static bool finite (const AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i))) return false;
    return true;
}

static double centroid (const AudioBuffer<float>& b, int start, int len, double sr)
{
    // crude spectral centroid via zero-crossing-free method: ratio of derivative energy to signal energy
    double e = 0, d = 0;
    for (int i = start + 1; i < start + len; ++i)
    {
        const double x = b.getSample (0, i), dx = x - b.getSample (0, i - 1);
        e += x * x; d += dx * dx;
    }
    return std::sqrt (d / jmax (1e-12, e)) * sr / MathConstants<double>::twoPi;
}

static std::vector<Event> walkingBass (double sr, double bpm)
{
    // A ii-V-I walk in F, quarter notes, with ghost notes, velocity variety and a slide
    const int notes[] = { 43, 45, 46, 47,  48, 50, 52, 48,  41, 43, 45, 41,  46, 45, 43, 40,  41, 36, 41, 41 };
    const float vels[] = { 0.9f, 0.6f, 0.75f, 0.55f, 0.95f, 0.6f, 0.7f, 0.5f, 1.0f, 0.55f, 0.7f, 0.6f,
                           0.85f, 0.6f, 0.75f, 0.55f, 0.95f, 0.7f, 0.8f, 0.6f };
    const double beat = 60.0 / bpm;
    std::vector<Event> ev;
    for (int i = 0; i < 20; ++i)
    {
        const double t = i * beat + (i % 2 == 1 ? 0.012 : 0.0);   // laid-back offbeats
        const int s0 = (int) std::ceil (t * sr - 1e-4);
        const int s1 = (int) std::ceil ((t + beat * 0.8) * sr - 1e-4);   // 80% gate
        ev.push_back ({ s0, MidiMessage::noteOn (1, notes[i], vels[i]) });
        ev.push_back ({ s1, MidiMessage::noteOff (1, notes[i]) });
        if (i % 4 == 3)   // ghost note a triplet before the next downbeat
        {
            const int g0 = (int) std::ceil ((t + beat * 2.0 / 3.0) * sr - 1e-4);
            ev.push_back ({ g0, MidiMessage::noteOn (1, notes[i] - 2, 0.08f) });
            ev.push_back ({ g0 + (int) (0.06 * sr), MidiMessage::noteOff (1, notes[i] - 2) });
        }
    }
    return ev;
}

static int snapshot (const File& file)
{
    TunsicelodyBassProcessor p;
    p.prepareToPlay (48000.0, 512);
    setParam (p, "expression", 0.62f);
    setParam (p, "filter", 1800.0f);
    setParam (p, "decay", 900.0f);
    setParam (p, "mode", 1.0f);
    p.keyboardState.noteOn (1, 41, 0.9f);
    p.keyboardState.noteOn (1, 63, 0.9f);   // one white and one black key lit

    // let the processor see some audio so the meter lights up
    AudioBuffer<float> buf (2, 512);
    MidiBuffer midi;
    for (int i = 0; i < 6; ++i) { midi.clear(); p.processBlock (buf, midi); }

    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    for (int i = 0; i < 6; ++i) { midi.clear(); p.processBlock (buf, midi); }
    if (auto* te = dynamic_cast<TunsicelodyBassEditor*> (ed.get()))
        for (int i = 0; i < 4; ++i) { midi.clear(); p.processBlock (buf, midi); te->getKeyboard().repaint(); }

    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    file.deleteFile();
    FileOutputStream os (file);
    PNGImageFormat png;
    const bool ok = png.writeImageToStream (img, os);
    std::printf ("snapshot %s: %dx%d\n", ok ? "written" : "FAILED", img.getWidth(), img.getHeight());
    return ok ? 0 : 1;
}

static int demo (const File& file)
{
    const double sr = 48000.0;
    TunsicelodyBassProcessor p;
    p.prepareToPlay (sr, 512);
    auto ev = walkingBass (sr, 132.0);
    auto out = run (p, ev, (int) (sr * 10.0));
    file.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (file), sr, 2, 24, {}, 0));
    if (w == nullptr) return 1;
    w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    std::printf ("demo written, peak %.3f\n", out.getMagnitude (0, out.getNumSamples()));
    return 0;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;

    if (argc >= 3 && String (argv[1]) == "--snapshot") return snapshot (File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (argc >= 3 && String (argv[1]) == "--demo")     return demo (File::getCurrentWorkingDirectory().getChildFile (argv[2]));

    const double sr = 48000.0;
    FakePlayHead head;

    // 1. exact sample timing
    {
        TunsicelodyBassProcessor p;
        p.setPlayHead (&head);
        p.prepareToPlay (sr, 512);
        setParam (p, "reverb", 0.0f);
        // 120 BPM: beat 2 of bar 1 = 0.5 s = sample 24000; a 16th later = 0.125 s = 6000 samples
        const int at = (int) std::ceil (0.5 * sr - 1e-4) + (int) std::ceil (0.125 * sr - 1e-4);
        auto out = run (p, { { at, MidiMessage::noteOn (1, 40, 0.8f) } }, (int) sr, 512, &head);
        const int first = firstNonSilent (out);
        check (at == 30000, "16th after beat 2 at 120 BPM is sample 30000");
        check (first >= at && first <= at + 2, "note starts on its exact sample (" + String (first) + " vs " + String (at) + ")");

        // same note with odd block sizes lands on the same sample
        TunsicelodyBassProcessor q;
        q.prepareToPlay (sr, 333);
        setParam (q, "reverb", 0.0f);
        auto out2 = run (q, { { at, MidiMessage::noteOn (1, 40, 0.8f) } }, (int) sr, 333);
        check (firstNonSilent (out2) == first, "timing independent of block size");
        bool same = true;
        for (int i = 0; i < out.getNumSamples() && same; ++i)
            same = std::abs (out.getSample (0, i) - out2.getSample (0, i)) < 1.0e-5f;
        check (same, "audio identical with 512 and 333 sample blocks");
    }

    // 2. finite, audible audio, sensible level; walking line
    {
        TunsicelodyBassProcessor p;
        p.prepareToPlay (sr, 512);
        auto out = run (p, walkingBass (sr, 132.0), (int) (sr * 10.0));
        const float peak = out.getMagnitude (0, out.getNumSamples());
        const float rms = out.getRMSLevel (0, 0, out.getNumSamples());
        check (finite (out), "walking line output is finite");
        check (peak > 0.1f && peak < 1.0f, "walking line peak " + String (peak, 3) + " (audible, no clipping)");
        check (rms > 0.01f, "walking line RMS " + String (rms, 4));
    }

    // 3. same input -> identical output (seeded randomness)
    {
        TunsicelodyBassProcessor a, b;
        a.prepareToPlay (sr, 512); b.prepareToPlay (sr, 512);
        auto oa = run (a, walkingBass (sr, 132.0), (int) (sr * 4.0));
        auto ob = run (b, walkingBass (sr, 132.0), (int) (sr * 4.0));
        const size_t bytes = sizeof (float) * (size_t) oa.getNumSamples();
        const bool same = std::memcmp (oa.getReadPointer (0), ob.getReadPointer (0), bytes) == 0
                       && std::memcmp (oa.getReadPointer (1), ob.getReadPointer (1), bytes) == 0;
        check (same, "two instances render bit-identical audio");

        a.prepareToPlay (sr, 512);   // re-prepare (FL does this on play) resets the random seed
        auto oc = run (a, walkingBass (sr, 132.0), (int) (sr * 4.0));
        const bool same2 = std::memcmp (oa.getReadPointer (0), oc.getReadPointer (0), bytes) == 0;
        if (! same2)
            for (int i = 0; i < oa.getNumSamples(); ++i)
                if (std::memcmp (oa.getReadPointer (0) + i, oc.getReadPointer (0) + i, sizeof (float)) != 0)
                { std::printf ("   first difference at sample %d: %g vs %g\n", i, (double) oa.getSample (0, i), (double) oc.getSample (0, i)); break; }
        check (same2, "re-prepare gives identical audio again");
    }

    // 4. key behaviours
    {
        TunsicelodyBassProcessor p;
        p.prepareToPlay (sr, 512);
        setParam (p, "reverb", 0.0f);
        auto soft = run (p, { { 0, MidiMessage::noteOn (1, 40, 0.3f) } }, (int) (sr * 0.5));
        p.prepareToPlay (sr, 512);
        auto hard = run (p, { { 0, MidiMessage::noteOn (1, 40, 1.0f) } }, (int) (sr * 0.5));
        const float ps = soft.getMagnitude (0, 0, soft.getNumSamples()), ph = hard.getMagnitude (0, 0, hard.getNumSamples());
        check (ph > ps * 1.5f, "hard pluck louder (" + String (ph, 3) + " vs " + String (ps, 3) + ")");
        const double cs = centroid (soft, 0, 4800, sr), chd = centroid (hard, 0, 4800, sr);
        check (chd > cs * 1.15, "hard pluck brighter (" + String (chd, 0) + " Hz vs " + String (cs, 0) + " Hz)");

        // release: silence after note-off + release time
        p.prepareToPlay (sr, 512);
        auto rel = run (p, { { 0, MidiMessage::noteOn (1, 40, 0.8f) }, { (int) (0.3 * sr), MidiMessage::noteOff (1, 40) } }, (int) sr);
        check (rel.getMagnitude (0, (int) (0.8 * sr), (int) (0.2 * sr)) < 1.0e-3f, "silent after release");
        check (p.getEngine().activeVoiceCount() == 0, "voice freed after release");

        // modes
        setParam (p, "mode", 1.0f);   // Mono
        p.prepareToPlay (sr, 512);
        run (p, { { 0, MidiMessage::noteOn (1, 40, 0.8f) }, { 100, MidiMessage::noteOn (1, 43, 0.8f) }, { 200, MidiMessage::noteOn (1, 47, 0.8f) } }, 4096);
        check (p.getEngine().activeVoiceCount() == 1, "Mono: one voice");
        setParam (p, "mode", 0.0f);   // Poly
        p.prepareToPlay (sr, 512);
        run (p, { { 0, MidiMessage::noteOn (1, 40, 0.8f) }, { 100, MidiMessage::noteOn (1, 43, 0.8f) }, { 200, MidiMessage::noteOn (1, 47, 0.8f) } }, 4096);
        check (p.getEngine().activeVoiceCount() == 3, "Poly: three voices");

        // pitch wheel from MIDI (+2 semitones at full up)
        setParam (p, "vibrato", 0.0f);
        p.prepareToPlay (sr, 512);
        run (p, { { 0, MidiMessage::pitchWheel (1, 16383) }, { 10, MidiMessage::noteOn (1, 40, 0.8f) } }, (int) sr);
        const double f = p.getEngine().getVoice (0).getCurrentFrequency();
        check (std::abs (1200.0 * std::log2 (f / dbass::Voice::noteHz (42))) < 8.0, "pitch wheel up = +2 st (" + String (f, 2) + " Hz)");

        // window pitch wheel overrides
        p.prepareToPlay (sr, 512);
        p.setUiPitchWheel (-1.0f);
        run (p, { { 10, MidiMessage::noteOn (1, 40, 0.8f) } }, (int) sr);
        const double f2 = p.getEngine().getVoice (0).getCurrentFrequency();
        check (std::abs (1200.0 * std::log2 (f2 / dbass::Voice::noteHz (38))) < 8.0, "window pitch wheel down = -2 st (" + String (f2, 2) + " Hz)");
        p.setUiPitchWheel (0.0f);

        // sustain pedal
        p.prepareToPlay (sr, 512);
        run (p, { { 0, MidiMessage::controllerEvent (1, 64, 127) }, { 10, MidiMessage::noteOn (1, 40, 0.8f) },
                  { 1000, MidiMessage::noteOff (1, 40) } }, (int) sr);
        check (p.getEngine().activeVoiceCount() == 1, "sustain pedal holds the note");

        // window keyboard plays through processBlock
        p.prepareToPlay (sr, 512);
        p.keyboardState.noteOn (1, 45, 0.8f);
        auto kb = run (p, {}, 4096);
        check (kb.getMagnitude (0, 0, 4096) > 0.01f, "on-screen keyboard notes sound");
        p.keyboardState.noteOff (1, 45, 0.0f);

        // volume and pan
        setParam (p, "pan", -1.0f);
        p.prepareToPlay (sr, 512);
        auto left = run (p, { { 0, MidiMessage::noteOn (1, 40, 0.8f) } }, 8192);
        check (left.getMagnitude (1, 0, 8192) < 1.0e-4f && left.getMagnitude (0, 0, 8192) > 0.01f, "pan hard left");
        setParam (p, "pan", 0.0f);
    }

    // 5. state save / restore
    {
        TunsicelodyBassProcessor a;
        setParam (a, "expression", 0.81f);
        setParam (a, "filter", 2500.0f);
        setParam (a, "release", 333.0f);
        setParam (a, "mode", 2.0f);
        MemoryBlock mb;
        a.getStateInformation (mb);
        TunsicelodyBassProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        auto v = [&b] (const char* id) { return b.apvts.getRawParameterValue (id)->load(); };
        check (std::abs (v ("expression") - 0.81f) < 0.002f && std::abs (v ("filter") - 2500.0f) < 2.0f
               && std::abs (v ("release") - 333.0f) < 0.2f && std::lround (v ("mode")) == 2, "state save/restore");
    }

    // 6. editor opens, knobs attached, keyboard mapped
    {
        TunsicelodyBassProcessor p;
        p.prepareToPlay (sr, 512);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        check (ed != nullptr && ed->getWidth() == 1360 && ed->getHeight() == 765, "editor opens at 1360 x 765");
        if (auto* te = dynamic_cast<TunsicelodyBassEditor*> (ed.get()))
        {
            auto& kb = te->getKeyboard();
            check (kb.getNumKeys() == 72, "painted keyboard has 72 playable keys (C1..B6)");
            float vel = 0;
            const auto r = kb.getKeyBounds (PaintedKeyboard::kLowestNote);
            check (kb.noteAt (r.getCentre().translated (0, r.getHeight() * 0.3f), vel) == PaintedKeyboard::kLowestNote, "lowest key hit-test");
        }
    }

    std::printf (failures == 0 ? "\nALL HOST TESTS PASSED\n" : "\n%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
