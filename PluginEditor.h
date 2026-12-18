#pragma once
#include "PluginProcessor.h"

// Reason Matrix-style grid: click a square to set that step's note,
// click a lit square to switch the step off, bottom row ties steps together.
class SeqGrid : public juce::Component, private juce::Timer
{
public:
    explicit SeqGrid (TelefaxBleepProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    TelefaxBleepProcessor& proc;
    int lastShownStep = -2;
    int dragMode = 0;      // 1 = paint notes, 2 = erase, 3 = tie on, 4 = tie off
    int lastDragCol = -1;
    static constexpr int labelW = 36, headerH = 16, tieH = 18;
    juce::Rectangle<float> cellArea() const;
    float cellW() const;
    float cellH() const;
    void apply (juce::Point<float> p, bool isDown);
    void timerCallback() override;
};

class TelefaxBleepEditor : public juce::AudioProcessorEditor
{
public:
    explicit TelefaxBleepEditor (TelefaxBleepProcessor&);
    ~TelefaxBleepEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    TelefaxBleepProcessor& proc;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<SliderAttachment> att; };
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox waveBox, resBox, octBox;
    std::unique_ptr<ComboAttachment> waveAtt, resAtt, octAtt;
    juce::ToggleButton arpButton { "ARP" }, seqButton { "SEQ" };
    std::unique_ptr<ButtonAttachment> arpAtt, seqAtt;
    juce::TextButton clearButton { "CLEAR" }, randomButton { "RANDOM" };
    SeqGrid grid;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TelefaxBleepEditor)
};
