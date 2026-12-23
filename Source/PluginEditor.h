#pragma once
#include "PluginProcessor.h"

class AlesisHardwareLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;
};

class MicroVerbIIEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MicroVerbIIEditor (MicroVerbIIProcessor&);
    ~MicroVerbIIEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void drawScrew (juce::Graphics& g, float cx, float cy);

    MicroVerbIIProcessor& audioProcessor;
    AlesisHardwareLookAndFeel hardwareLook;

    juce::Slider inputSlider, mixSlider, outputSlider, programKnob;
    juce::Label statusDisplayLabel;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> inputAttach, mixAttach, outputAttach, programAttach;

    float displayPeak = 0.0f;
    float smoothPeak = 0.0f;
    int clipHoldFrames = 0;

    static constexpr int baseWidth = 760;
    static constexpr int baseHeight = 215;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicroVerbIIEditor)
};
