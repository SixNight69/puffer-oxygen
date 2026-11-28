#pragma once

#include "PluginProcessor.h"

class PufferLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PufferLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    juce::Font font (float size) const;

private:
    juce::Typeface::Ptr round;
};

class PufferEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PufferEditor (PufferProcessor&);
    ~PufferEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void linkedMove (juce::Slider& moved, juce::Slider& other, double& lastMoved);
    void drawBubble (juce::Graphics&, juce::Point<float> c, float r, float alpha);

    struct Bubble { juce::Point<float> pos; float r, speed, phase, wobble, drift, life; bool front; };
    struct Mote   { juce::Point<float> pos; float phase, size; };

    PufferLookAndFeel lnf;                 // destroyed last
    PufferProcessor& proc;

    juce::Slider midKnob, highKnob;
    juce::ToggleButton etherButton, deessButton, linkButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> midAttach, highAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> etherAttach, deessAttach, linkAttach;
    double lastMid = 0.0, lastHigh = 0.0;
    bool linking = false;

    juce::Image solidOpen, solidSquint, glassOpen, glassSquint, logo, background, fishLayer, squintLayer;

    std::vector<Bubble> bubbles;
    std::vector<Mote> motes;
    juce::Random rng;

    float t = 0.0f;
    float vMid = 0, vHigh = 0, vEther = 0, vLevel = 0, vSquint = 0;
    float blinkTimer = 3.0f, blink = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PufferEditor)
};
