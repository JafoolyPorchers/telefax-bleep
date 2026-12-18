#pragma once
#include "PluginProcessor.h"

// Matrix-style grid (unchanged behaviour from v0.3: notes, TIE row, ACC row)
class SeqGrid : public juce::Component, private juce::Timer
{
public:
    explicit SeqGrid (TelefaxBleepProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    TelefaxBleepProcessor& proc;
    int lastShownStep = -2, lastShownBank = -1, lastShownLen = -1;
    int dragMode = 0, lastDragCol = -1;
    static constexpr int labelW = 40, headerH = 16, rowH = 16;
    juce::Rectangle<float> cellArea() const;
    float cellW() const;
    float cellH() const;
    void apply (juce::Point<float> p, bool isDown);
    void timerCallback() override;
};

// small live scope for the four LFOs
class LfoScope : public juce::Component, private juce::Timer
{
public:
    explicit LfoScope (TelefaxBleepProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    TelefaxBleepProcessor& proc;
    std::array<std::array<float, 120>, 4> hist {};
    int pos = 0;
    void timerCallback() override;
};

class TelefaxBleepEditor : public juce::AudioProcessorEditor, private juce::Timer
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

    // one control cell: a knob, a dropdown or a switch, with its label
    struct Cell
    {
        juce::String id;
        juce::Label label;
        std::unique_ptr<juce::Slider> slider;     std::unique_ptr<SliderAttachment> sAtt;
        std::unique_ptr<juce::ComboBox> box;      std::unique_ptr<ComboAttachment>  cAtt;
        std::unique_ptr<juce::ToggleButton> tog;  std::unique_ptr<ButtonAttachment> bAtt;
        juce::Component* comp() { return slider ? (juce::Component*) slider.get() : box ? (juce::Component*) box.get() : (juce::Component*) tog.get(); }
    };
    struct Section { juce::String title; juce::Colour colour; std::vector<Cell*> cells; juce::Rectangle<int> titleArea; };
    struct Page { juce::String name; std::vector<Section> sections; bool showGrid = false, showScope = false; };

    std::vector<std::unique_ptr<Cell>> cells;
    std::vector<Page> pages;
    int currentPage = 0;
    std::vector<std::unique_ptr<juce::TextButton>> pageButtons;
    std::vector<std::unique_ptr<juce::TextButton>> actions;
    juce::TextButton bankButtons[TelefaxBleepProcessor::numBanks];
    juce::ComboBox presetBox;
    SeqGrid grid;
    LfoScope scope;
    int controlCount = 0;

    Cell* makeCell (const juce::String& id, const juce::String& label, juce::Colour c);
    void addSection (Page& p, const juce::String& title, juce::Colour c, std::initializer_list<std::pair<juce::String, juce::String>> ids);
    void showPage (int index);
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TelefaxBleepEditor)
};
