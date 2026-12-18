#include "PluginEditor.h"

namespace
{
    const juce::Colour ttBlack  (0xff000000);
    const juce::Colour ttYellow (0xffffff00);
    const juce::Colour ttCyan   (0xff00ffff);
    const juce::Colour ttWhite  (0xffffffff);
    const juce::Colour ttBlue   (0xff0000ff);
}

TelefaxBleepEditor::TelefaxBleepEditor (TelefaxBleepProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    const char* ids[]   = { "duty", "attack", "release", "bits", "rate", "arpRate", "octaves", "volume" };
    const char* names[] = { "PULSE", "ATTACK", "RELEASE", "BITS", "CRUSH", "ARP SPD", "OCTAVES", "VOLUME" };

    for (int i = 0; i < 8; ++i)
    {
        auto k = std::make_unique<Knob>();
        k->slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, ttCyan);
        k->slider.setColour (juce::Slider::thumbColourId, ttYellow);
        k->slider.setColour (juce::Slider::textBoxTextColourId, ttWhite);
        k->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        k->label.setText (names[i], juce::dontSendNotification);
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setColour (juce::Label::textColourId, ttYellow);
        k->label.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::bold));
        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);
        k->att = std::make_unique<SliderAttachment> (proc.apvts, ids[i], k->slider);
        knobs.push_back (std::move (k));
    }

    waveBox.addItemList ({ "Pulse", "Triangle", "Noise" }, 1);
    waveBox.setColour (juce::ComboBox::backgroundColourId, ttBlue);
    waveBox.setColour (juce::ComboBox::textColourId, ttWhite);
    addAndMakeVisible (waveBox);
    waveAtt = std::make_unique<ComboAttachment> (proc.apvts, "wave", waveBox);

    arpButton.setColour (juce::ToggleButton::textColourId, ttYellow);
    arpButton.setColour (juce::ToggleButton::tickColourId, ttCyan);
    addAndMakeVisible (arpButton);
    arpAtt = std::make_unique<ButtonAttachment> (proc.apvts, "arp", arpButton);

    setSize (560, 330);
}

void TelefaxBleepEditor::paint (juce::Graphics& g)
{
    g.fillAll (ttBlack);
    g.setColour (ttBlue);
    g.fillRect (0, 0, getWidth(), 40);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold));
    g.setColour (ttYellow);
    g.drawText ("P888  TELEFAX BLEEP", 12, 0, 360, 40, juce::Justification::centredLeft);
    g.setColour (ttWhite);
    g.drawText ("v0.1", getWidth() - 80, 0, 68, 40, juce::Justification::centredRight);
}

void TelefaxBleepEditor::resized()
{
    waveBox.setBounds (16, 52, 140, 26);
    arpButton.setBounds (176, 52, 80, 26);

    const int top = 92, w = 130, h = 115;
    for (int i = 0; i < (int) knobs.size(); ++i)
    {
        const int col = i % 4, row = i / 4;
        const int x = 10 + col * (w + 5), y = top + row * (h + 3);
        knobs[(size_t) i]->label.setBounds (x, y, w, 18);
        knobs[(size_t) i]->slider.setBounds (x, y + 18, w, h - 20);
    }
}
