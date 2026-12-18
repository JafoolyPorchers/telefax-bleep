#pragma once
#include "PluginProcessor.h"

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
    juce::ComboBox waveBox;
    std::unique_ptr<ComboAttachment> waveAtt;
    juce::ToggleButton arpButton { "ARP" };
    std::unique_ptr<ButtonAttachment> arpAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TelefaxBleepEditor)
};
