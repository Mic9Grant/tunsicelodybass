// © 2026 Danvion Michael Grant — all rights reserved
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using juce::AudioParameterFloat;
using juce::AudioParameterFloatAttributes;
using juce::NormalisableRange;
using juce::String;

juce::String percentText (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; }

juce::String msText (float v, int)
{
    return v < 1000.0f ? String (juce::roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s";
}

juce::String hzText (float v, int)
{
    return v < 1000.0f ? String (juce::roundToInt (v)) + " Hz" : String (v / 1000.0f, 2) + " kHz";
}

juce::String dbText (float v, int) { return v <= -47.9f ? String ("-inf dB") : String (v, 1) + " dB"; }

juce::String panText (float v, int)
{
    const int p = juce::roundToInt (v * 100.0f);
    if (p == 0) return "C";
    return p < 0 ? "L " + String (-p) : "R " + String (p);
}

std::unique_ptr<AudioParameterFloat> percentParam (const char* id, const char* name, float def)
{
    return std::make_unique<AudioParameterFloat> (juce::ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (percentText).withLabel ("%"));
}

std::unique_ptr<AudioParameterFloat> msParam (const char* id, const char* name, float lo, float hi, float def)
{
    NormalisableRange<float> r (lo, hi, 0.1f);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return std::make_unique<AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (msText).withLabel ("ms"));
}
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout TunsicelodyBassProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (percentParam ("expression", "Expression", 0.5f));
    layout.add (percentParam ("dynamics",   "Dynamics",   0.7f));
    layout.add (percentParam ("vibrato",    "Vibrato",    0.15f));
    layout.add (percentParam ("tone",       "Tone",       0.7f));

    {
        NormalisableRange<float> r (200.0f, 6000.0f, 1.0f);
        r.setSkewForCentre (1200.0f);
        layout.add (std::make_unique<AudioParameterFloat> (juce::ParameterID { "filter", 1 }, "Filter", r, 1400.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (hzText).withLabel ("Hz")));
    }

    layout.add (percentParam ("resonance", "Resonance", 0.25f));
    layout.add (msParam ("attack",  "Attack",  1.0f,   200.0f,  8.0f));
    layout.add (msParam ("decay",   "Decay",   50.0f,  4000.0f, 650.0f));
    layout.add (percentParam ("sustain", "Sustain", 0.25f));
    layout.add (msParam ("release", "Release", 10.0f,  2000.0f, 120.0f));

    {
        NormalisableRange<float> r (-48.0f, 6.0f, 0.1f);
        r.setSkewForCentre (-12.0f);
        layout.add (std::make_unique<AudioParameterFloat> (juce::ParameterID { "volume", 1 }, "Volume", r, -3.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withLabel ("dB")));
    }

    layout.add (std::make_unique<AudioParameterFloat> (juce::ParameterID { "pan", 1 }, "Pan", NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (panText)));
    layout.add (percentParam ("reverb", "Reverb", 0.12f));

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Mode",
                                                              juce::StringArray { "Poly", "Mono", "Legato" }, 0));
    return layout;
}

juce::Reverb::Parameters TunsicelodyBassProcessor::reverbParams (float amount)
{
    // Short, dark small room
    juce::Reverb::Parameters rp;
    rp.roomSize   = 0.28f;
    rp.damping    = 0.72f;
    rp.width      = 0.7f;
    rp.wetLevel   = amount * 0.3f;
    rp.dryLevel   = 0.5f;   // juce::Reverb doubles the dry signal internally, so 0.5 = unity
    rp.freezeMode = 0.0f;
    return rp;
}

//==============================================================================
TunsicelodyBassProcessor::TunsicelodyBassProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TunsicelodyBass", createLayout())
{
    raw.expression = apvts.getRawParameterValue ("expression");
    raw.dynamics   = apvts.getRawParameterValue ("dynamics");
    raw.vibrato    = apvts.getRawParameterValue ("vibrato");
    raw.tone       = apvts.getRawParameterValue ("tone");
    raw.filter     = apvts.getRawParameterValue ("filter");
    raw.resonance  = apvts.getRawParameterValue ("resonance");
    raw.attack     = apvts.getRawParameterValue ("attack");
    raw.decay      = apvts.getRawParameterValue ("decay");
    raw.sustain    = apvts.getRawParameterValue ("sustain");
    raw.release    = apvts.getRawParameterValue ("release");
    raw.volume     = apvts.getRawParameterValue ("volume");
    raw.pan        = apvts.getRawParameterValue ("pan");
    raw.reverb     = apvts.getRawParameterValue ("reverb");
    raw.mode       = apvts.getRawParameterValue ("mode");

    for (auto& m : meter) m.store (0.0f);
    engine.prepare (currentSampleRate);
}

bool TunsicelodyBassProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

dbass::EngineParams TunsicelodyBassProcessor::readParams() const
{
    dbass::EngineParams p;
    p.expression = raw.expression->load();
    p.dynamics   = raw.dynamics->load();
    p.vibrato    = raw.vibrato->load();
    p.tone       = raw.tone->load();
    p.filterHz   = raw.filter->load();
    p.resonance  = raw.resonance->load();
    p.attackMs   = raw.attack->load();
    p.decayMs    = raw.decay->load();
    p.sustain    = raw.sustain->load();
    p.releaseMs  = raw.release->load();
    p.mode       = juce::jlimit (0, 2, (int) std::lround (raw.mode->load()));
    return p;
}

void TunsicelodyBassProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    engine.setParams (readParams());   // before prepare, so the body filters are built from these exact values
    engine.prepare (sampleRate);
    bendNorm = 0.0f; modNorm = 0.0f; cc11 = 1.0f;

    reverb.setParameters (reverbParams (raw.reverb->load()));
    reverb.setSampleRate (sampleRate);   // snaps the reverb's internal smoothing to these settings
    reverb.reset();

    gainL.reset (sampleRate, 0.02);
    gainR.reset (sampleRate, 0.02);
    gainL.setCurrentAndTargetValue (0.0f);
    gainR.setCurrentAndTargetValue (0.0f);
    keyboardState.reset();
}

void TunsicelodyBassProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
    {
        bendNorm = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
        engine.setPitchBend (bendNorm * 2.0f);
    }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        const float v = (float) m.getControllerValue() / 127.0f;
        if (cc == 1)        { modNorm = v; engine.setModWheel (v); }
        else if (cc == 11)  { cc11 = v; }
        else if (cc == 64)  { engine.setSustainPedal (m.getControllerValue() >= 64); }
        else if (cc == 120) { engine.panic(); }
        else if (cc == 123) { engine.allNotesOff(); }
    }
    else if (m.isAllNotesOff())
        engine.allNotesOff();
    else if (m.isAllSoundOff())
        engine.panic();
}

void TunsicelodyBassProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (numSamples == 0) return;

    // Notes played on the window keyboard are merged into the incoming MIDI
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    engine.setParams (readParams());

    // Wheels moved on the window
    if (const int s = uiPitchSerial.load(); s != lastPitchSerial)
    {
        lastPitchSerial = s;
        bendNorm = uiPitch.load();
        engine.setPitchBend (bendNorm * 2.0f);
    }
    if (const int s = uiModSerial.load(); s != lastModSerial)
    {
        lastModSerial = s;
        modNorm = uiMod.load();
        engine.setModWheel (modNorm);
    }

    // Render the mono instrument into channel 0, sample-accurately between MIDI events
    float* mono = buffer.getWritePointer (0);
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, numSamples, meta.samplePosition);
        if (at > pos) { engine.render (mono + pos, at - pos); pos = at; }
        handleMidi (meta.getMessage());
    }
    if (pos < numSamples) engine.render (mono + pos, numSamples - pos);

    pitchWheelNorm.store (bendNorm);
    modWheelNorm.store (modNorm);

    // Volume (and MIDI CC11 expression) + constant-power pan
    const float vol = raw.volume->load();
    const float level = (vol <= -47.9f ? 0.0f : juce::Decibels::decibelsToGain (vol)) * cc11;
    const float pan = raw.pan->load();
    const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    gainL.setTargetValue (level * std::cos (angle) * juce::MathConstants<float>::sqrt2);
    gainR.setTargetValue (level * std::sin (angle) * juce::MathConstants<float>::sqrt2);

    const int numCh = buffer.getNumChannels();
    if (numCh >= 2)
    {
        float* l = buffer.getWritePointer (0);
        float* r = buffer.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = l[i];
            l[i] = x * gainL.getNextValue();
            r[i] = x * gainR.getNextValue();
        }

        // Short, dark small-room reverb so the bass sits in a real room
        const float rv = raw.reverb->load();
        if (rv > 0.0005f)
        {
            reverb.setParameters (reverbParams (rv));
            reverb.processStereo (l, r, numSamples);
        }
    }
    else
    {
        float* l = buffer.getWritePointer (0);
        for (int i = 0; i < numSamples; ++i) { l[i] *= gainL.getNextValue() * 0.7071f; gainR.getNextValue(); }
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        const float pk = buffer.getMagnitude (juce::jmin (ch, numCh - 1), 0, numSamples);
        meter[(size_t) ch].store (juce::jmax (pk, meter[(size_t) ch].load()));   // editor reads & clears
    }
}

//==============================================================================
void TunsicelodyBassProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TunsicelodyBassProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* TunsicelodyBassProcessor::createEditor()
{
    return new TunsicelodyBassEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TunsicelodyBassProcessor();
}
