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
    for (const auto& p : presets) names.add (p.name);
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("program", "Program", names, 0));
    return { params.begin(), params.end() };
}

void MicroVerbIIProcessor::clearReverbMemory()
{
    preDelayL.clear(); preDelayR.clear();
    for (size_t i = 0; i < 3; ++i) { allPassL[i].clear(); allPassR[i].clear(); }
    for (size_t i = 0; i < 4; ++i) { combL[i].clear(); combR[i].clear(); combFilterStateL[i] = combFilterStateR[i] = 0.0f; }
    tankCrossL = tankCrossR = 0.0f;
    gateEnvelope = 0.0f; gateHoldCounter = 0;
}

void MicroVerbIIProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    const double cutoff = std::min (15000.0, sampleRate * 0.45);
    auto lpCoeffs = juce::dsp::IIR::Coefficients<float>::makeLowPass (sampleRate, (float) cutoff, 0.707f);
    inputAntiAliasFilter.coefficients = lpCoeffs;
    outputReconstructFilterL.coefficients = lpCoeffs;
    outputReconstructFilterR.coefficients = lpCoeffs;
    inputAntiAliasFilter.reset(); outputReconstructFilterL.reset(); outputReconstructFilterR.reset();

    dcBlocker.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate, 15.0f, 0.707f);
    dcBlocker.reset();

    preEmphasisFilter.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 6500.0f, 0.707f, 1.41f);
    auto deCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 6500.0f, 0.707f, 1.0f / 1.41f);
    deEmphasisFilterL.coefficients = deCoeffs; deEmphasisFilterR.coefficients = deCoeffs;
    preEmphasisFilter.reset(); deEmphasisFilterL.reset(); deEmphasisFilterR.reset();

    clockPhase = 0.0; lfoPhase = 0.0; heldAdcIn = 0.0f;
    preDelayL.resize ((int) (sampleRate * 0.5)); preDelayR.resize ((int) (sampleRate * 0.5));
    for (size_t i = 0; i < 3; ++i) { allPassL[i].resize ((int) (sampleRate * 0.1)); allPassR[i].resize ((int) (sampleRate * 0.1)); }
    for (size_t i = 0; i < 4; ++i) { combL[i].resize ((int) (sampleRate * 0.3)); combR[i].resize ((int) (sampleRate * 0.3)); }
    clearReverbMemory();

    smoothInputGain.reset (sampleRate, 0.015);
    smoothOutputGain.reset (sampleRate, 0.015);
    smoothMix.reset (sampleRate, 0.015);

    activeProgram = pendingProgram = juce::jlimit (0, 15, (int) apvts.getRawParameterValue ("program")->load());
    muteSamplesRemaining = 0; programFadeGain = 1.0f;
}

void MicroVerbIIProcessor::releaseResources() { clearReverbMemory(); }

bool MicroVerbIIProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (l.getMainInputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainInputChannelSet() == juce::AudioChannelSet::mono());
}

float MicroVerbIIProcessor::quantize16Bit (float s)
{
    constexpr float scale = 32768.0f;
    float dither = (ditherDist (rng) + ditherDist (rng)) * (0.5f / scale);
    return std::round (juce::jlimit (-1.0f, 1.0f, s + dither) * scale) / scale;
}

void MicroVerbIIProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();

    smoothInputGain.setTargetValue  (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    smoothOutputGain.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    smoothMix.setTargetValue        (apvts.getRawParameterValue ("mix")->load());

    const int requestedProg = juce::jlimit (0, 15, (int) apvts.getRawParameterValue ("program")->load());
    if (requestedProg != pendingProgram) { pendingProgram = requestedProg; muteSamplesRemaining = (int) (0.035 * currentSampleRate); }

    const double sr = currentSampleRate / 44100.0;
    const float apL[3] = { (float)(142*sr), (float)(211*sr), (float)(313*sr) };
    const float apR[3] = { (float)(163*sr), (float)(233*sr), (float)(337*sr) };
    const float gateAttackCoeff  = 1.0f - std::exp (-1.0f / (0.001f * (float) currentSampleRate));
    const float gateReleaseCoeff = std::exp (-1.0f / (0.0045f * (float) currentSampleRate));
    const float fadeStep = 1.0f / std::max (1.0f, 0.008f * (float) currentSampleRate);
    const double lfoInc = (2.0 * juce::MathConstants<double>::pi * 0.78) / currentSampleRate;

    auto* L = buffer.getWritePointer (0);
    auto* R = (buffer.getNumChannels() > 1) ? buffer.getWritePointer (1) : L;
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        if (muteSamplesRemaining > 0) {
            --muteSamplesRemaining;
            programFadeGain = std::max (0.0f, programFadeGain - fadeStep);
            if (muteSamplesRemaining == 0 && activeProgram != pendingProgram) { activeProgram = pendingProgram; clearReverbMemory(); }
        } else if (programFadeGain < 1.0f) {
            programFadeGain = std::min (1.0f, programFadeGain + fadeStep);
        }

        const auto& preset = presets[(size_t) activeProgram];
        const int pdL = juce::jmax (1, (int) (preset.preDelayMs * 0.001 * currentSampleRate));
        const int pdR = juce::jmax (1, (int) ((preset.preDelayMs + 6.5f) * 0.001 * currentSampleRate));
        const int cbL[4] = { (int)(1557*sr*preset.roomScale), (int)(1617*sr*preset.roomScale), (int)(1491*sr*preset.roomScale), (int)(1422*sr*preset.roomScale) };
        const int cbR[4] = { (int)(1597*sr*preset.roomScale), (int)(1657*sr*preset.roomScale), (int)(1523*sr*preset.roomScale), (int)(1453*sr*preset.roomScale) };
        const float damp = std::exp (-2.0f * juce::MathConstants<float>::pi * preset.dampingFreq / (float) currentSampleRate);
        const int gateHold = (int) (preset.gateTimeMs * 0.001 * currentSampleRate);

        const float inGain = smoothInputGain.getNextValue(), outGain = smoothOutputGain.getNextValue(), mix = smoothMix.getNextValue();
        float dryL = L[i], dryR = (numIn > 1) ? R[i] : dryL;
        float drvL = dryL * inGain, drvR = dryR * inGain;
        peak = std::max ({ peak, std::abs (drvL), std::abs (drvR) });

        float monoSum = (numIn > 1) ? (0.5f * (drvL + drvR)) : drvL;
        float asymDrive = std::tanh (monoSum + 0.08f) - 0.0798f;
        float preEmph = preEmphasisFilter.processSample (inputAntiAliasFilter.processSample (dcBlocker.processSample (asymDrive)));

        clockPhase += 31250.0 / currentSampleRate;
        if (clockPhase >= 1.0) { clockPhase -= 1.0; heldAdcIn = quantize16Bit (preEmph); }

        preDelayL.push (heldAdcIn); preDelayR.push (heldAdcIn);

        lfoPhase += lfoInc;
        if (lfoPhase > juce::MathConstants<double>::twoPi) lfoPhase -= juce::MathConstants<double>::twoPi;
        const float modL = (float) std::sin (lfoPhase) * preset.modDepth * (float) sr;
        const float modR = (float) std::cos (lfoPhase) * preset.modDepth * (float) sr;

        float dL = preDelayL.read (pdL) + tankCrossR * 0.18f;
        float dR = preDelayR.read (pdR) + tankCrossL * 0.18f;

        const float diffGain = preset.diffusion;
        for (size_t a = 0; a < 3; ++a)
        {
            float lenL = apL[a] + (a == 1 ? modL : 0.0f);
            float oL = allPassL[a].readLinear (lenL);
            float iL = dL + oL * diffGain;
            allPassL[a].push (iL);
            dL = oL - iL * diffGain;

            float lenR = apR[a] + (a == 1 ? modR : 0.0f);
            float oR = allPassR[a].readLinear (lenR);
            float iR = dR + oR * diffGain;
            allPassR[a].push (iR);
            dR = oR - iR * diffGain;
        }

        float wetL = 0.0f, wetR = 0.0f;
        for (size_t c = 0; c < 4; ++c)
        {
            float oL = combL[c].read (cbL[c]); combFilterStateL[c] = oL * (1.0f - damp) + combFilterStateL[c] * damp;
            combL[c].push (dL + combFilterStateL[c] * preset.feedback); wetL += oL;
            float oR = combR[c].read (cbR[c]); combFilterStateR[c] = oR * (1.0f - damp) + combFilterStateR[c] * damp;
            combR[c].push (dR + combFilterStateR[c] * preset.feedback); wetR += oR;
        }
        wetL *= 0.25f * programFadeGain;
        wetR *= 0.25f * programFadeGain;
        tankCrossL = wetL; tankCrossR = wetR;

        if (preset.isGated) {
            if (std::abs (monoSum) > 0.02f) gateHoldCounter = gateHold;
            if (gateHoldCounter > 0) { --gateHoldCounter; gateEnvelope += gateAttackCoeff * (1.0f - gateEnvelope); }
            else { gateEnvelope *= gateReleaseCoeff; }
            wetL *= gateEnvelope; wetR *= gateEnvelope;
        }

        wetL = deEmphasisFilterL.processSample (outputReconstructFilterL.processSample (quantize16Bit (wetL)));
        wetR = deEmphasisFilterR.processSample (outputReconstructFilterR.processSample (quantize16Bit (wetR)));

        L[i] = ((dryL * (1.0f - mix)) + (wetL * mix)) * outGain;
        if (buffer.getNumChannels() > 1)
            R[i] = ((dryR * (1.0f - mix)) + (wetR * mix)) * outGain;
    }
    currentInputPeak.store (peak);
}

int MicroVerbIIProcessor::getCurrentProgram() { return (int) apvts.getRawParameterValue ("program")->load(); }
void MicroVerbIIProcessor::setCurrentProgram (int idx) { if (auto* p = apvts.getParameter ("program")) p->setValueNotifyingHost (p->convertTo0to1 ((float) idx)); }
const juce::String MicroVerbIIProcessor::getProgramName (int idx) { return (idx >= 0 && idx < 16) ? presets[(size_t) idx].name : juce::String(); }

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

