#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>
#include <initializer_list>

MicroVerbIIProcessor::MicroVerbIIProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout()) {}

juce::AudioProcessorValueTreeState::ParameterLayout MicroVerbIIProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("input", "Input", juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("mix", "Mix", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("output", "Output", juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f));
    juce::StringArray names;
    for (const auto& p : romTable) names.add (p.name);
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("program", "Program", names, 0));
    return { params.begin(), params.end() };
}

void MicroVerbIIProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    const float cutoff = (float) std::min (15000.0, sampleRate * 0.45);

    inputOpAmpL.reset(); inputOpAmpR.reset();
    outputOpAmpL.reset(); outputOpAmpR.reset();

    antiAliasFilter.prepare (sampleRate, cutoff);
    reconstructFilterL.prepare (sampleRate, cutoff);
    reconstructFilterR.prepare (sampleRate, cutoff);

    dcCouplingHPF.coefficients = juce::dsp::IIR::Coefficients<float>::makeFirstOrderHighPass (sampleRate, 14.0f);
    dcCouplingHPF.reset();

    preEmphasisFilter.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 6500.0f, 0.707f, 1.41f);
    auto deCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 6500.0f, 0.707f, 1.0f / 1.41f);
    deEmphasisFilterL.coefficients = deCoeffs; deEmphasisFilterR.coefficients = deCoeffs;
    preEmphasisFilter.reset(); deEmphasisFilterL.reset(); deEmphasisFilterR.reset();

    asic.clear();
    clockPhase = 0.0;
    heldDacL = heldDacR = 0.0f;
    gateCounter31k = 0;
    gateEnvQ15 = 0;

    smoothInputGain.reset (sampleRate, 0.015);
    smoothOutputGain.reset (sampleRate, 0.015);
    smoothMix.reset (sampleRate, 0.015);

    activeProgram = pendingProgram = juce::jlimit (0, 15, (int) apvts.getRawParameterValue ("program")->load());
    muteSamplesRemaining = 0;
    programFadeGain = 1.0f;
}

void MicroVerbIIProcessor::releaseResources() { asic.clear(); }

bool MicroVerbIIProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (l.getMainInputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainInputChannelSet() == juce::AudioChannelSet::mono());
}

void MicroVerbIIProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    const int numIn = getTotalNumInputChannels();
    const bool isStereoOut = (buffer.getNumChannels() > 1);

    smoothInputGain.setTargetValue  (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    smoothOutputGain.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    smoothMix.setTargetValue        (apvts.getRawParameterValue ("mix")->load());

    const int requestedProg = juce::jlimit (0, 15, (int) apvts.getRawParameterValue ("program")->load());
    if (requestedProg != pendingProgram) { pendingProgram = requestedProg; muteSamplesRemaining = (int) (0.035 * currentSampleRate); }

    const float maxSlewPerSample = (float) (220000.0 / currentSampleRate);
    const float fadeStep = 1.0f / std::max (1.0f, 0.008f * (float) currentSampleRate);
    const double clockInc = 31250.0 / currentSampleRate;

    constexpr uint16_t basePreDelay = 0;
    constexpr uint16_t baseApL[3]   = { 2048, 2304, 2688 };
    constexpr uint16_t baseApR[3]   = { 3072, 3328, 3712 };
    constexpr uint16_t baseCombL[4] = { 4096, 5632, 7168, 8704 };
    constexpr uint16_t baseCombR[4] = { 10240, 11776, 13312, 14848 };
    constexpr uint16_t baseCombLens[4] = { 1103, 1147, 1057, 1009 };
    constexpr uint16_t apLensL[3] = { 101, 149, 223 };
    constexpr uint16_t apLensR[3] = { 113, 167, 239 };

    uint16_t pdOffsetL = 0, pdOffsetR = 0, combLenL[4] {}, combLenR[4] {}, gateSamples31k = 0;
    int32_t oneMinusDamp = 0, dampQ15 = 0, feedbackQ15 = 0, diffQ15 = 0;
    uint8_t modShift = 1;
    bool isGated = false;

    auto updateCachedRom = [&] (int progIdx) {
        const auto& rom = romTable[(size_t) progIdx];
        pdOffsetL = rom.preDelayBase;
        pdOffsetR = (uint16_t) (rom.preDelayBase + 203);
        dampQ15 = rom.dampQ15;
        oneMinusDamp = 32767 - dampQ15;
        feedbackQ15 = rom.feedbackQ15;
        diffQ15 = rom.diffQ15;
        modShift = rom.modShift;
        isGated = rom.isGated;
        gateSamples31k = rom.gateSamples31k;
        for (int c = 0; c < 4; ++c) {
            combLenL[c] = (uint16_t) (((uint32_t) baseCombLens[c] * rom.combScaleQ12) >> 12);
            combLenR[c] = (uint16_t) (combLenL[c] + 29 + c * 7);
        }
    };
    updateCachedRom (activeProgram);

    auto* L = buffer.getWritePointer (0);
    auto* R = isStereoOut ? buffer.getWritePointer (1) : L;
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        if (muteSamplesRemaining > 0) {
            --muteSamplesRemaining;
            programFadeGain = std::max (0.0f, programFadeGain - fadeStep);
            if (muteSamplesRemaining == 0 && activeProgram != pendingProgram) {
                activeProgram = pendingProgram;
                asic.clear();
                updateCachedRom (activeProgram);
            }
        } else if (programFadeGain < 1.0f) {
            programFadeGain = std::min (1.0f, programFadeGain + fadeStep);
        }

        const float inGain = smoothInputGain.getNextValue();
        const float outGain = smoothOutputGain.getNextValue();
        const float mix = smoothMix.getNextValue();

        const float dryL = L[i];
        const float dryR = (numIn > 1) ? R[i] : dryL;

        const float drvL = inputOpAmpL.process (dryL * inGain, maxSlewPerSample);
        const float drvR = (numIn > 1) ? inputOpAmpR.process (dryR * inGain, maxSlewPerSample) : drvL;
        peak = std::max ({ peak, std::abs (drvL), std::abs (drvR) });

        const float monoSum = (numIn > 1) ? (0.5f * (drvL + drvR)) : drvL;
        const float condIn = preEmphasisFilter.processSample (antiAliasFilter.process (dcCouplingHPF.processSample (monoSum)));

        clockPhase += clockInc;
        if (clockPhase >= 1.0)
        {
            clockPhase -= 1.0;

            const int32_t adcSample = (int32_t) std::lrintf (juce::jlimit (-1.0f, 1.0f, condIn) * 32767.0f);

            asic.writeSram (basePreDelay, adcSample);
            int32_t dL = asic.readSram (basePreDelay, pdOffsetL) + ((asic.crossR * 5898) >> 15);
            int32_t dR = asic.readSram (basePreDelay, pdOffsetR) + ((asic.crossL * 5898) >> 15);

            asic.lfoAcc += 103079;
            const int16_t tri = (int16_t) ((asic.lfoAcc >> 16) ^ ((asic.lfoAcc & 0x80000000u) ? 0xFFFF : 0));
            const uint16_t modOffset = (uint16_t) (std::abs ((int) tri) >> (15 - modShift));

            for (int a = 0; a < 3; ++a)
            {
                const int32_t oL = asic.readSram (baseApL[a], (uint16_t) (apLensL[a] + (a == 1 ? modOffset : 0)));
                const int32_t iL = dL + ((oL * diffQ15) >> 15);
                asic.writeSram (baseApL[a], iL);
                dL = oL - ((iL * diffQ15) >> 15);

                const int32_t oR = asic.readSram (baseApR[a], (uint16_t) (apLensR[a] + (a == 2 ? modOffset : 0)));
                const int32_t iR = dR + ((oR * diffQ15) >> 15);
                asic.writeSram (baseApR[a], iR);
                dR = oR - ((iR * diffQ15) >> 15);
            }

            int32_t accL = 0, accR = 0;
            for (int c = 0; c < 4; ++c)
            {
                const int32_t oL = asic.readSram (baseCombL[c], combLenL[c]);
                asic.dampStateL[c] = (oL * oneMinusDamp + asic.dampStateL[c] * dampQ15) >> 15;
                asic.writeSram (baseCombL[c], dL + ((asic.dampStateL[c] * feedbackQ15) >> 15));
                accL += oL;

                const int32_t oR = asic.readSram (baseCombR[c], combLenR[c]);
                asic.dampStateR[c] = (oR * oneMinusDamp + asic.dampStateR[c] * dampQ15) >> 15;
                asic.writeSram (baseCombR[c], dR + ((asic.dampStateR[c] * feedbackQ15) >> 15));
                accR += oR;
            }

            accL >>= 2;
            accR >>= 2;
            asic.crossL = accL;
            asic.crossR = accR;

            if (isGated)
            {
                if (std::abs (adcSample) > 655) gateCounter31k = gateSamples31k;
                if (gateCounter31k > 0) { --gateCounter31k; gateEnvQ15 += (32767 - gateEnvQ15) >> 4; }
                else                    { gateEnvQ15 -= (gateEnvQ15 >> 7); }
                accL = (accL * gateEnvQ15) >> 15;
                accR = (accR * gateEnvQ15) >> 15;
            }

            asic.addrPtr = (asic.addrPtr + 1) & 0x3FFF;
            heldDacL = (float) AlesisAsicCore::sat16 (accL) * (1.0f / 32768.0f);
            heldDacR = (float) AlesisAsicCore::sat16 (accR) * (1.0f / 32768.0f);
        }

        const float wetL = outputOpAmpL.process (deEmphasisFilterL.processSample (reconstructFilterL.process (heldDacL * programFadeGain)), maxSlewPerSample);
        const float wetR = outputOpAmpR.process (deEmphasisFilterR.processSample (reconstructFilterR.process (heldDacR * programFadeGain)), maxSlewPerSample);

        L[i] = ((dryL * (1.0f - mix)) + (wetL * mix)) * outGain;
        if (isStereoOut)
            R[i] = ((dryR * (1.0f - mix)) + (wetR * mix)) * outGain;
    }
    currentInputPeak.store (peak);
}

int MicroVerbIIProcessor::getCurrentProgram() { return (int) apvts.getRawParameterValue ("program")->load(); }
void MicroVerbIIProcessor::setCurrentProgram (int idx) { if (auto* p = apvts.getParameter ("program")) p->setValueNotifyingHost (p->convertTo0to1 ((float) idx)); }
const juce::String MicroVerbIIProcessor::getProgramName (int idx) { return (idx >= 0 && idx < 16) ? romTable[(size_t) idx].name : juce::String(); }

void MicroVerbIIProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    std::unique_ptr<juce::XmlElement> xml (apvts.copyState().createXml());
    copyXmlToBinary (*xml, dest);
}

void MicroVerbIIProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MicroVerbIIProcessor::createEditor() { return new MicroVerbIIEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MicroVerbIIProcessor(); }
