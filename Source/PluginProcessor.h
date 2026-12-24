#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <random>
#include <atomic>
#include <cmath>

class MicroVerbIIProcessor : public juce::AudioProcessor
{
public:
    MicroVerbIIProcessor();
    ~MicroVerbIIProcessor() override = default;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }
    int getNumPrograms() override { return 16; }
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> currentInputPeak { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct FactoryPreset
    {
        const char* name;
        bool isGated;
        float roomScale, feedback, dampingFreq, diffusion, preDelayMs, gateTimeMs, modDepth;
    };

    static constexpr std::array<FactoryPreset, 16> presets {{
        { "SMALL 1 - Ambience",           false, 0.35f, 0.42f,  11500.0f, 0.58f,  4.0f,   0.0f, 1.5f },
        { "SMALL 2 - Ambience Wide",      false, 0.42f, 0.48f,  10800.0f, 0.62f,  8.0f,   0.0f, 2.0f },
        { "SMALL 3 - Small Room",         false, 0.50f, 0.56f,   7200.0f, 0.60f, 10.0f,   0.0f, 2.2f },
        { "SMALL 4 - Small Plate",        false, 0.54f, 0.62f,  12800.0f, 0.72f,  3.0f,   0.0f, 3.5f },
        { "MEDIUM 1 - Sm/Med Room 1",     false, 0.64f, 0.66f,   6800.0f, 0.62f, 14.0f,   0.0f, 2.8f },
        { "MEDIUM 2 - Sm/Med Room 2",     false, 0.70f, 0.70f,   6200.0f, 0.64f, 18.0f,   0.0f, 3.0f },
        { "MEDIUM 3 - Medium Room",       false, 0.78f, 0.75f,   5800.0f, 0.65f, 22.0f,   0.0f, 3.2f },
        { "MEDIUM 4 - Med Plate Strong",  false, 0.76f, 0.78f,  12200.0f, 0.75f,  2.0f,   0.0f, 4.5f },
        { "MEDIUM 5 - Med/Large Room",    false, 0.88f, 0.81f,   5400.0f, 0.64f, 26.0f,   0.0f, 3.8f },
        { "MEDIUM 6 - Med Plate Soft",    false, 0.86f, 0.82f,   8500.0f, 0.70f, 38.0f,   0.0f, 4.8f },
        { "LARGE 1 - Low Diff Vocal",     false, 0.96f, 0.84f,   6400.0f, 0.38f, 28.0f,   0.0f, 3.5f },
        { "LARGE 2 - Med/Large Hall",     false, 1.08f, 0.87f,   5600.0f, 0.65f, 34.0f,   0.0f, 5.2f },
        { "LARGE 3 - Large Room",         false, 1.22f, 0.90f,   4900.0f, 0.66f, 42.0f,   0.0f, 5.8f },
        { "LARGE 4 - Endless Space",      false, 1.45f, 0.965f,  5200.0f, 0.68f, 50.0f,   0.0f, 7.0f },
        { "GATE 1 - Powergate",           true,  0.74f, 0.89f,   6800.0f, 0.70f,  4.0f, 155.0f, 1.5f },
        { "GATE 2 - Brightgate",          true,  0.88f, 0.91f,  11800.0f, 0.72f,  8.0f, 240.0f, 2.0f }
    }};

    struct DelayLine {
        std::vector<float> buffer;
        int writeIndex = 0;
        void resize (int n) { buffer.assign (static_cast<size_t> (n + 8), 0.0f); writeIndex = 0; }
        void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
        void push (float s) { buffer[static_cast<size_t> (writeIndex)] = s; if (++writeIndex >= (int) buffer.size()) writeIndex = 0; }
        float read (int d) const { int sz = (int) buffer.size(), i = writeIndex - d; while (i < 0) i += sz; return buffer[static_cast<size_t> (i % sz)]; }
        float readLinear (float d) const {
            int sz = (int) buffer.size();
            int dInt = (int) d;
            float frac = d - (float) dInt;
            int i1 = writeIndex - dInt; while (i1 < 0) i1 += sz;
            int i2 = i1 - 1;            while (i2 < 0) i2 += sz;
            return buffer[static_cast<size_t> (i1 % sz)] * (1.0f - frac) + buffer[static_cast<size_t> (i2 % sz)] * frac;
        }
    };

    void clearReverbMemory();

    double currentSampleRate = 44100.0;
    juce::dsp::IIR::Filter<float> inputAntiAliasFilter, outputReconstructFilterL, outputReconstructFilterR;
    juce::dsp::IIR::Filter<float> preEmphasisFilter, deEmphasisFilterL, deEmphasisFilterR, dcBlocker;
    double clockPhase = 0.0, lfoPhase = 0.0;
    float heldAdcIn = 0.0f, tankCrossL = 0.0f, tankCrossR = 0.0f;

    DelayLine preDelayL, preDelayR;
    std::array<DelayLine, 3> allPassL, allPassR;
    std::array<DelayLine, 4> combL, combR;
    std::array<float, 4> combFilterStateL {{ 0,0,0,0 }}, combFilterStateR {{ 0,0,0,0 }};

    int activeProgram = 0, pendingProgram = 0, muteSamplesRemaining = 0;
    float programFadeGain = 1.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothInputGain, smoothOutputGain, smoothMix;

    float gateEnvelope = 0.0f;
    int gateHoldCounter = 0;
    std::minstd_rand rng { 1337 };
    std::uniform_real_distribution<float> ditherDist { -1.0f, 1.0f };
    float quantize16Bit (float sample);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicroVerbIIProcessor)
};
