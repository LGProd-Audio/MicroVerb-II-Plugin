#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cstdint>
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

    // 1. Modèle physique d'ampli-opérationnel (TL074/NE5532) : slew-rate + saturation asymétrique
    struct OpAmpStage
    {
        float prevOut = 0.0f;
        void reset() { prevOut = 0.0f; }
        float process (float in, float maxSlew)
        {
            float clipped = in;
            if (in > 0.85f)       clipped = 0.85f + (in - 0.85f) * 0.14f;
            else if (in < -0.92f) clipped = -0.92f + (in + 0.92f) * 0.11f;
            float delta = juce::jlimit (-maxSlew, maxSlew, clipped - prevOut);
            prevOut += delta;
            return prevOut;
        }
    };

    // 2. Filtre actif analogique Sallen-Key Butterworth d'ordre 3 (18 dB/oct à 15 kHz)
    struct SallenKey3rdOrder
    {
        juce::dsp::IIR::Filter<float> stage2Pole, stage1Pole;
        void prepare (double sampleRate, float cutoffHz)
        {
            stage2Pole.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (sampleRate, cutoffHz, 1.0f);
            stage1Pole.coefficients = juce::dsp::IIR::Coefficients<float>::makeFirstOrderLowPass (sampleRate, cutoffHz);
            reset();
        }
        void reset() { stage2Pole.reset(); stage1Pole.reset(); }
        float process (float x) { return stage1Pole.processSample (stage2Pole.processSample (x)); }
    };

    // 3. Cœur ASIC Alesis 16-bit virgule fixe + SRAM 32 Ko unifiée (16 384 mots de 16 bits à 31.25 kHz)
    struct AlesisAsicCore
    {
        std::array<int16_t, 16384> sram {};
        uint16_t addrPtr = 0;
        int32_t dampStateL[4] { 0, 0, 0, 0 };
        int32_t dampStateR[4] { 0, 0, 0, 0 };
        int32_t crossL = 0, crossR = 0;
        uint32_t lfoAcc = 0;

        void clear()
        {
            sram.fill (0);
            addrPtr = 0;
            for (int i = 0; i < 4; ++i) dampStateL[i] = dampStateR[i] = 0;
            crossL = crossR = 0;
        }

        static inline int16_t sat16 (int32_t x)
        {
            return (int16_t) (x > 32767 ? 32767 : (x < -32768 ? -32768 : x));
        }

        inline int16_t readSram (uint16_t base, uint16_t offset) const
        {
            return sram[(base + ((addrPtr - offset) & 0x3FFF)) & 0x3FFF];
        }

        inline void writeSram (uint16_t base, int32_t val)
        {
            sram[(base + addrPtr) & 0x3FFF] = sat16 (val);
        }
    };

    struct AsicProgramROM
    {
        const char* name;
        bool isGated;
        uint16_t preDelayBase, combScaleQ12; // Échelle en virgule fixe Q12 (4096 = 1.0)
        int16_t feedbackQ15, dampQ15, diffQ15; // Coefficients entiers signés Q15 (32767 = 1.0)
        uint16_t gateSamples31k; // Durée de porte en cycles d'horloge 31.25 kHz
        uint8_t modShift;
    };

    static constexpr std::array<AsicProgramROM, 16> romTable {{
        { "SMALL 1 - Ambience",           false,  125, 1434, 13762,  8500, 19005,    0, 1 },
        { "SMALL 2 - Ambience Wide",      false,  250, 1720, 15728,  9500, 20316,    0, 1 },
        { "SMALL 3 - Small Room",         false,  312, 2048, 18350, 14500, 19660,    0, 1 },
        { "SMALL 4 - Small Plate",        false,   94, 2212, 20316,  6800, 23592,    0, 2 },
        { "MEDIUM 1 - Sm/Med Room 1",     false,  438, 2621, 21626, 15500, 20316,    0, 1 },
        { "MEDIUM 2 - Sm/Med Room 2",     false,  562, 2867, 22937, 16800, 20971,    0, 1 },
        { "MEDIUM 3 - Medium Room",       false,  688, 3195, 24576, 17800, 21299,    0, 2 },
        { "MEDIUM 4 - Med Plate Strong",  false,   62, 3113, 25559,  7400, 24576,    0, 2 },
        { "MEDIUM 5 - Med/Large Room",    false,  812, 3604, 26542, 18800, 20971,    0, 2 },
        { "MEDIUM 6 - Med Plate Soft",    false, 1188, 3522, 26869, 12200, 22937,    0, 2 },
        { "LARGE 1 - Low Diff Vocal",     false,  875, 3932, 27525, 16200, 12451,    0, 2 },
        { "LARGE 2 - Med/Large Hall",     false, 1062, 4424, 28508, 18200, 21299,    0, 2 },
        { "LARGE 3 - Large Room",         false, 1312, 4997, 29491, 20100, 21626,    0, 3 },
        { "LARGE 4 - Endless Space",      false, 1562, 5939, 31621, 19400, 22282,    0, 3 },
        { "GATE 1 - Powergate",           true,   125, 3031, 29163, 15200, 22937, 4844, 1 },
        { "GATE 2 - Brightgate",          true,   250, 3604, 29818,  7800, 23592, 7500, 1 }
    }};

    double currentSampleRate = 44100.0;
    OpAmpStage inputOpAmpL, inputOpAmpR, outputOpAmpL, outputOpAmpR;
    SallenKey3rdOrder antiAliasFilter, reconstructFilterL, reconstructFilterR;
    juce::dsp::IIR::Filter<float> dcCouplingHPF, preEmphasisFilter, deEmphasisFilterL, deEmphasisFilterR;

    AlesisAsicCore asic;
    double clockPhase = 0.0;
    float heldDacL = 0.0f, heldDacR = 0.0f;
    uint16_t gateCounter31k = 0;
    int32_t gateEnvQ15 = 0;

    int activeProgram = 0, pendingProgram = 0, muteSamplesRemaining = 0;
    float programFadeGain = 1.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothInputGain, smoothOutputGain, smoothMix;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicroVerbIIProcessor)
};
