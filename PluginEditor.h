#pragma once
#include "PluginProcessor.h"

// Glowing rotary knobs in the GLITCH colours
class GlitchLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto c = bounds.getCentre();
        const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);
        const float angle = startAngle + pos * (endAngle - startAngle);
        const float arcR = radius - 3.0f;

        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff1c1c26));
        g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (val, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float bodyR = radius - 11.0f;
        g.setColour (juce::Colour (0xff0b0b12));
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (accent.withAlpha (0.5f));
        g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.5f);

        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -bodyR + 3.0f, 3.0f, bodyR * 0.5f, 1.5f);
        pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (c.x, c.y));
        g.setColour (juce::Colours::white);
        g.fillPath (pointer);
    }
};

class GlitchEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit GlitchEditor (GlitchProcessor&);
    ~GlitchEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectSection (int k);
    void drawVisualizer (juce::Graphics& g, juce::Rectangle<float> area, float t);
    void drawMascot (juce::Graphics& g, juce::Point<float> centre, float scale, double t);
    void switchAB (int slot);

    static constexpr int kCtrlCount = 36;
    static constexpr int kSections = 6;

    GlitchLook lnf;
    juce::TooltipWindow tip { this, 400 };

    GlitchProcessor& proc;
    int currentSection = 0;
    int frame = 0;
    float act[6] {};
    float levelSmooth = 0.0f;

    juce::Slider sliders[kCtrlCount];
    juce::Label labels[kCtrlCount];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAtt[kCtrlCount];

    juce::TextButton sectionBtn[kSections];
    juce::ToggleButton enableBtn[kSections];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAtt[kSections];

    juce::ToggleButton syncBtn, bypassBtn, freezeBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAtt, bypassAtt, freezeAtt;

    juce::ComboBox presetBox, routingBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> routingAtt;

    juce::TextButton randomBtn, abA, abB;
    std::unique_ptr<juce::XmlElement> abState[2];
    int abSlot = 0;

    juce::Rectangle<int> viz, leftPanel, rightPanel, globalPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlitchEditor)
};
