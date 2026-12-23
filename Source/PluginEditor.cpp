#include "PluginEditor.h"
#include <cmath>

void AlesisHardwareLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                                  float sliderPos, float rotaryStartAngle,
                                                  float rotaryEndAngle, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
    auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    auto cx = bounds.getCentreX();
    auto cy = bounds.getCentreY();
    auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const bool isProgram = (slider.getName() == "PROGRAM_DIAL");

    const int numTicks = isProgram ? 16 : 11;
    const float tickInner = radius * 0.76f;
    const float tickOuter = radius * 0.96f;

    g.setColour (juce::Colours::white.withAlpha (0.92f));
    for (int i = 0; i < numTicks; ++i)
    {
        float frac = (float) i / (float) (numTicks - 1);
        float a = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
        g.drawLine (cx + std::cos (a) * tickInner, cy + std::sin (a) * tickInner,
                    cx + std::cos (a) * tickOuter, cy + std::sin (a) * tickOuter, 1.6f);
    }

    const float knobR = radius * 0.66f;
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillEllipse (cx - knobR + 2.0f, cy - knobR + 3.0f, knobR * 2.0f, knobR * 2.0f);

    g.setColour (juce::Colour (0xff121316));
    g.fillEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

    for (int f = 0; f < 12; ++f)
    {
        float fa = angle + (float) f * (juce::MathConstants<float>::twoPi / 12.0f);
        g.setColour (juce::Colour (0xff2b2e36));
        g.fillEllipse (cx + std::cos (fa) * (knobR * 0.86f) - 2.6f,
                       cy + std::sin (fa) * (knobR * 0.86f) - 2.6f, 5.2f, 5.2f);
    }

    const float capR = knobR * 0.72f;
    juce::ColourGradient capGrad (juce::Colour (0xff262930), cx - capR * 0.4f, cy - capR * 0.4f,
                                  juce::Colour (0xff0d0e11), cx + capR * 0.6f, cy + capR * 0.6f, false);
    g.setGradientFill (capGrad);
    g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colour (0xff3a3e47));
    g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    juce::Path pointer;
    const float pw = 3.8f, ph = capR * 0.56f;
    pointer.addRoundedRectangle (-pw * 0.5f, -capR + 2.0f, pw, ph, 0.8f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (juce::Colour (0xfff4f6f8));
    g.fillPath (pointer);
}

MicroVerbIIEditor::MicroVerbIIEditor (MicroVerbIIProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&hardwareLook);

    const float startAng = juce::MathConstants<float>::pi * 1.25f;
    const float endAng   = juce::MathConstants<float>::pi * 2.75f;

    auto setupLevelKnob = [this, startAng, endAng] (juce::Slider& s, double defaultVal) {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (startAng, endAng, true);
        s.setDoubleClickReturnValue (true, defaultVal);
        addAndMakeVisible (s);
    };

    setupLevelKnob (inputSlider,  0.0);
    setupLevelKnob (mixSlider,    0.5);
    setupLevelKnob (outputSlider, 0.0);

    programKnob.setName ("PROGRAM_DIAL");
    programKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    programKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    programKnob.setRange (0.0, 15.0, 1.0);
    const float progStart = juce::MathConstants<float>::twoPi * 0.06f;
    const float progEnd   = progStart + juce::MathConstants<float>::twoPi * (15.0f / 16.0f);
    programKnob.setRotaryParameters (progStart, progEnd, true);
    programKnob.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (programKnob);

    statusDisplayLabel.setJustificationType (juce::Justification::centred);
    statusDisplayLabel.setColour (juce::Label::textColourId, juce::Colour (0xff8ab4f8));
    statusDisplayLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    addAndMakeVisible (statusDisplayLabel);

    inputAttach   = std::make_unique<SliderAttachment> (audioProcessor.apvts, "input",   inputSlider);
    mixAttach     = std::make_unique<SliderAttachment> (audioProcessor.apvts, "mix",     mixSlider);
    outputAttach  = std::make_unique<SliderAttachment> (audioProcessor.apvts, "output",  outputSlider);
    programAttach = std::make_unique<SliderAttachment> (audioProcessor.apvts, "program", programKnob);

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setResizeLimits (570, 161, 1520, 430);
    setSize (baseWidth, baseHeight);

    startTimerHz (30);
}

MicroVerbIIEditor::~MicroVerbIIEditor() { setLookAndFeel (nullptr); }

void MicroVerbIIEditor::timerCallback()
{
    displayPeak = audioProcessor.currentInputPeak.load();

    if (inputSlider.isMouseOverOrDragging())
        statusDisplayLabel.setText ("INPUT: " + juce::String (inputSlider.getValue(), 1) + " dB", juce::dontSendNotification);
    else if (mixSlider.isMouseOverOrDragging())
        statusDisplayLabel.setText ("MIX: " + juce::String (juce::roundToInt (mixSlider.getValue() * 100.0)) + " %", juce::dontSendNotification);
    else if (outputSlider.isMouseOverOrDragging())
        statusDisplayLabel.setText ("OUTPUT: " + juce::String (outputSlider.getValue(), 1) + " dB", juce::dontSendNotification);
    else
        statusDisplayLabel.setText (audioProcessor.getProgramName (audioProcessor.getCurrentProgram()), juce::dontSendNotification);

    repaint();
}

void MicroVerbIIEditor::mouseDown (const juce::MouseEvent& e)
{
    const float scaleX = (float) getWidth() / (float) baseWidth;
    const float scaleY = (float) getHeight() / (float) baseHeight;
    const float mx = (float) e.x / scaleX;
    const float my = (float) e.y / scaleY;

    const float cx = 536.0f + 48.0f;
    const float cy = 62.0f + 48.0f;
    const float progStart = juce::MathConstants<float>::twoPi * 0.06f;
    const float step = juce::MathConstants<float>::twoPi / 16.0f;

    for (int i = 0; i < 16; ++i)
    {
        float a = progStart + (float) i * step - juce::MathConstants<float>::halfPi;
        float tx = cx + std::cos (a) * 58.0f;
        float ty = cy + std::sin (a) * 58.0f;
        if (std::hypot (mx - tx, my - ty) < 13.0f)
        {
            programKnob.setValue ((double) i, juce::sendNotificationSync);
            break;
        }
    }
}

void MicroVerbIIEditor::drawScrew (juce::Graphics& g, float cx, float cy)
{
    g.setColour (juce::Colour (0xff090a0c));
    g.fillEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f);
    g.setColour (juce::Colour (0xff2c3038));
    g.drawEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f, 1.2f);
    g.setColour (juce::Colour (0xff1c1e24));
    g.drawLine (cx - 4.5f, cy, cx + 4.5f, cy, 2.0f);
    g.drawLine (cx, cy - 4.5f, cx, cy + 4.5f, 2.0f);
}

void MicroVerbIIEditor::paint (juce::Graphics& g)
{
    const float scaleX = (float) getWidth() / (float) baseWidth;
    const float scaleY = (float) getHeight() / (float) baseHeight;
    g.addTransform (juce::AffineTransform::scale (scaleX, scaleY));

    g.fillAll (juce::Colour (0xff141518));
    g.setColour (juce::Colour (0xff0a0b0d));
    g.drawRect (0, 0, baseWidth, baseHeight, 2);

    drawScrew (g, 22.0f, baseHeight * 0.5f);
    drawScrew (g, baseWidth - 22.0f, baseHeight * 0.5f);

    const juce::Colour alesisBlue (0xff1976d2);
    g.setColour (alesisBlue);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("ALESIS", 42, 12, 110, 24, juce::Justification::left);
    g.fillRect (42, 36, 155, 2);

    g.setFont (juce::FontOptions (25.0f, juce::Font::bold));
    g.drawText ("MICROVERB II", 198, 12, 245, 28, juce::Justification::left);

    const float ledX = 452.0f, ledY = 34.0f;
    g.setColour (juce::Colour (0xff090a0c));
    g.fillEllipse (ledX - 3.5f, ledY - 3.5f, 17.0f, 17.0f);

    if (displayPeak >= 0.707f) clipHoldFrames = 5;
    if (clipHoldFrames > 0) { --clipHoldFrames; smoothPeak = juce::jmax (displayPeak, 0.95f); }
    else { smoothPeak = (displayPeak > smoothPeak) ? displayPeak : (smoothPeak * 0.82f); }

    const float db = juce::Decibels::gainToDecibels (smoothPeak, -60.0f);
    juce::Colour ledCol (0xff23272e);
    if (db > -48.0f)
    {
        if (db < -12.0f)      ledCol = juce::Colour (0xff004d26).interpolatedWith (juce::Colour (0xff00e676), 0.30f + 0.70f * juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 36.0f));
        else if (db < -3.0f)  ledCol = juce::Colour (0xff00e676).interpolatedWith (juce::Colour (0xffffab00), juce::jlimit (0.0f, 1.0f, (db + 12.0f) / 9.0f));
        else                  ledCol = juce::Colour (0xffff1744);

        g.setColour (ledCol.withAlpha (0.32f));
        g.fillEllipse (ledX - 5.0f, ledY - 5.0f, 20.0f, 20.0f);
    }
    g.setColour (ledCol);
    g.fillEllipse (ledX, ledY, 10.0f, 10.0f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
    g.drawText ("INPUT",  68,  176, 86, 18, juce::Justification::centred);
    g.drawText ("MIX",    183, 176, 86, 18, juce::Justification::centred);
    g.drawText ("OUTPUT", 298, 176, 86, 18, juce::Justification::centred);

    const float cx = 536.0f + 48.0f, cy = 62.0f + 48.0f;
    const float progStart = juce::MathConstants<float>::twoPi * 0.06f;
    const float step = juce::MathConstants<float>::twoPi / 16.0f;
    const char* labels[] = { "1","2","3","4", "1","2","3","4","5","6", "1","2","3","4", "1","2" };

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    for (int i = 0; i < 16; ++i)
    {
        float a = progStart + (float) i * step - juce::MathConstants<float>::halfPi;
        float tx = cx + std::cos (a) * 58.0f;
        float ty = cy + std::sin (a) * 58.0f;
        g.setColour (i == audioProcessor.getCurrentProgram() ? juce::Colour (0xff4fc3f7) : juce::Colours::white);
        g.drawText (labels[i], (int) (tx - 9), (int) (ty - 8), 18, 16, juce::Justification::centred);
    }

    g.setColour (juce::Colours::white.withAlpha (0.85f));
    auto drawGroupArc = [&] (int idxFrom, int idxTo) {
        juce::Path arc;
        arc.addCentredArc (cx, cy, 70.0f, 70.0f, 0.0f, progStart + (float) idxFrom * step - 0.12f, progStart + (float) idxTo * step + 0.12f, true);
        g.strokePath (arc, juce::PathStrokeType (1.5f));
    };
    drawGroupArc (0, 3); drawGroupArc (4, 9); drawGroupArc (10, 13); drawGroupArc (14, 15);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("SMALL",  (int) cx + 68,  (int) cy - 36, 58, 16, juce::Justification::left);
    g.drawText ("MEDIUM", (int) cx + 60,  (int) cy + 42, 65, 16, juce::Justification::left);
    g.drawText ("LARGE",  (int) cx - 126, (int) cy - 32, 56, 16, juce::Justification::right);
    g.drawText ("GATE",   (int) cx - 86,  (int) cy - 84, 52, 16, juce::Justification::right);
}

void MicroVerbIIEditor::resized()
{
    const float sx = (float) getWidth() / (float) baseWidth;
    const float sy = (float) getHeight() / (float) baseHeight;
    auto sRect = [sx, sy] (int x, int y, int w, int h) {
        return juce::Rectangle<int> (juce::roundToInt (x * sx), juce::roundToInt (y * sy),
                                     juce::roundToInt (w * sx), juce::roundToInt (h * sy));
    };

    inputSlider.setBounds        (sRect (63,  76, 96, 96));
    mixSlider.setBounds          (sRect (178, 76, 96, 96));
    outputSlider.setBounds       (sRect (293, 76, 96, 96));
    programKnob.setBounds        (sRect (536, 62, 96, 96));
    statusDisplayLabel.setBounds (sRect (425, 193, 310, 16));
    statusDisplayLabel.setFont   (juce::FontOptions (11.0f * sy, juce::Font::bold));
}
