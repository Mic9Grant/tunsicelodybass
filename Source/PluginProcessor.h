// © 2026 Danvion Michael Grant — all rights reserved
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "BassEngine.h"

class TunsicelodyBassProcessor : public juce::AudioProcessor
{
public:
    TunsicelodyBassProcessor();
    ~TunsicelodyBassProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Jazz Upright"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    // Pitch / mod wheels on the plugin window (the last thing moved wins over MIDI)
    void setUiPitchWheel (float minus1to1) noexcept { uiPitch.store (minus1to1); uiPitchSerial.fetch_add (1); }
    void setUiModWheel (float zeroTo1) noexcept     { uiMod.store (zeroTo1); uiModSerial.fetch_add (1); }
    float getPitchWheelPosition() const noexcept    { return pitchWheelNorm.load(); }
    float getModWheelPosition() const noexcept      { return modWheelNorm.load(); }

    /** Peak since the last call (the editor polls this). */
    float takeMeterLevel (int channel) noexcept { return meter[(size_t) juce::jlimit (0, 1, channel)].exchange (0.0f); }

    const dbass::BassEngine& getEngine() const noexcept { return engine; }

private:
    void handleMidi (const juce::MidiMessage& m);
    dbass::EngineParams readParams() const;
    static juce::Reverb::Parameters reverbParams (float amount);

    dbass::BassEngine engine;
    juce::Reverb reverb;
    double currentSampleRate = 48000.0;

    struct RawParams
    {
        std::atomic<float>* expression = nullptr; std::atomic<float>* dynamics = nullptr; std::atomic<float>* vibrato = nullptr;
        std::atomic<float>* tone = nullptr; std::atomic<float>* filter = nullptr; std::atomic<float>* resonance = nullptr;
        std::atomic<float>* attack = nullptr; std::atomic<float>* decay = nullptr; std::atomic<float>* sustain = nullptr;
        std::atomic<float>* release = nullptr; std::atomic<float>* volume = nullptr; std::atomic<float>* pan = nullptr;
        std::atomic<float>* reverb = nullptr; std::atomic<float>* mode = nullptr;
    } raw;

    float bendNorm = 0.0f, modNorm = 0.0f, cc11 = 1.0f;
    std::atomic<float> uiPitch { 0.0f }, uiMod { 0.0f };
    std::atomic<int> uiPitchSerial { 0 }, uiModSerial { 0 };
    int lastPitchSerial = 0, lastModSerial = 0;
    std::atomic<float> pitchWheelNorm { 0.0f }, modWheelNorm { 0.0f };
    std::array<std::atomic<float>, 2> meter {};

    juce::SmoothedValue<float> gainL, gainR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunsicelodyBassProcessor)
};
