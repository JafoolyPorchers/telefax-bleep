#include "PluginEditor.h"

namespace
{
    const juce::Colour ttBlack  (0xff000000);
    const juce::Colour ttYellow (0xffffff00);
    const juce::Colour ttCyan   (0xff00ffff);
    const juce::Colour ttWhite  (0xffffffff);
    const juce::Colour ttBlue   (0xff0000ff);
    const juce::Colour ttRed    (0xffff0000);
    const juce::Colour ttGreen  (0xff00ff00);

    juce::FontOptions mono (float size) { return juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold); }
}

//==============================================================================
SeqGrid::SeqGrid (TelefaxBleepProcessor& p) : proc (p) { startTimerHz (30); }

juce::Rectangle<float> SeqGrid::cellArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft ((float) labelW).withTrimmedTop ((float) headerH).withTrimmedBottom ((float) tieH);
}
float SeqGrid::cellW() const { return cellArea().getWidth() / (float) TelefaxBleepProcessor::maxSteps; }
float SeqGrid::cellH() const { return cellArea().getHeight() / (float) TelefaxBleepProcessor::gridNotes; }

void SeqGrid::timerCallback()
{
    const int s = proc.currentStep.load();
    if (s != lastShownStep) { lastShownStep = s; repaint(); }
}

void SeqGrid::paint (juce::Graphics& g)
{
    const auto area = cellArea();
    const float cw = cellW(), ch = cellH();
    const int len = (int) proc.apvts.getRawParameterValue ("seqSteps")->load();
    const int cur = proc.currentStep.load();
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    g.fillAll (ttBlack);
    g.setFont (mono (11.0f));

    // note rows, highest note at the top
    for (int r = 0; r < TelefaxBleepProcessor::gridNotes; ++r)
    {
        const int note = TelefaxBleepProcessor::gridNotes - 1 - r;
        const bool black = juce::String (names[note % 12]).contains ("#");
        const float y = area.getY() + r * ch;
        g.setColour (black ? juce::Colour (0xff101030) : juce::Colour (0xff202050));
        g.fillRect (area.getX(), y, area.getWidth(), ch);
        g.setColour (note % 12 == 0 ? ttYellow : (black ? juce::Colours::grey : ttWhite));
        g.drawText (names[note % 12] + juce::String (note == 24 ? "+" : ""), 0, (int) y, labelW - 4, (int) ch, juce::Justification::centredRight);
    }

    for (int s = 0; s < TelefaxBleepProcessor::maxSteps; ++s)
    {
        const float x = area.getX() + s * cw;
        const bool active = s < len;

        // playhead column and step numbers
        if (s == cur)
        {
            g.setColour (ttBlue.withAlpha (0.6f));
            g.fillRect (x, area.getY(), cw, area.getHeight());
        }
        g.setColour (s == cur ? ttYellow : (s % 4 == 0 ? ttCyan : juce::Colours::grey));
        g.drawText (juce::String (s + 1), (int) x, 0, (int) cw, headerH, juce::Justification::centred);

        // the note block
        if (proc.stepGate[s].load())
        {
            const int note = proc.stepNote[s].load();
            const float y = area.getY() + (TelefaxBleepProcessor::gridNotes - 1 - note) * ch;
            g.setColour (active ? (s == cur ? ttYellow : ttCyan) : juce::Colours::darkgrey);
            g.fillRect (x + 2.0f, y + 1.0f, cw - 4.0f, ch - 2.0f);
        }

        // tie row
        const float ty = area.getBottom() + 2.0f;
        g.setColour (juce::Colour (0xff202020));
        g.fillRect (x + 1.0f, ty, cw - 2.0f, (float) tieH - 4.0f);
        if (proc.stepTie[s].load())
        {
            g.setColour (active ? ttGreen : juce::Colours::darkgrey);
            g.fillRect (x + 1.0f, ty + 4.0f, cw - 2.0f, (float) tieH - 12.0f);
        }

        // dim steps past the pattern length
        if (! active)
        {
            g.setColour (ttBlack.withAlpha (0.6f));
            g.fillRect (x, area.getY(), cw, area.getHeight());
        }
    }

    // grid lines
    g.setColour (juce::Colour (0xff000040));
    for (int s = 0; s <= TelefaxBleepProcessor::maxSteps; ++s)
    {
        const float x = area.getX() + s * cw;
        g.setColour (s % 4 == 0 ? juce::Colour (0xff6060a0) : juce::Colour (0xff000040));
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
    }
    g.setColour (ttGreen);
    g.drawText ("TIE", 0, (int) area.getBottom(), labelW - 4, tieH, juce::Justification::centredRight);
}

void SeqGrid::apply (juce::Point<float> p, bool isDown)
{
    const auto area = cellArea();
    if (p.x < area.getX()) return;
    const int col = (int) ((p.x - area.getX()) / cellW());
    if (col < 0 || col >= TelefaxBleepProcessor::maxSteps) return;

    if (isDown)
    {
        lastDragCol = -1;
        if (p.y > area.getBottom())
            dragMode = proc.stepTie[col].load() ? 4 : 3;
        else
        {
            const int row = juce::jlimit (0, TelefaxBleepProcessor::gridNotes - 1, (int) ((p.y - area.getY()) / cellH()));
            const int note = TelefaxBleepProcessor::gridNotes - 1 - row;
            dragMode = (proc.stepGate[col].load() && proc.stepNote[col].load() == note) ? 2 : 1;
        }
    }

    if (dragMode == 3 || dragMode == 4)
        proc.stepTie[col].store (dragMode == 3);
    else if (dragMode == 2)
    {
        if (! isDown && col == lastDragCol) return;
        proc.stepGate[col].store (false);
    }
    else if (dragMode == 1)
    {
        const int row = juce::jlimit (0, TelefaxBleepProcessor::gridNotes - 1, (int) ((p.y - area.getY()) / cellH()));
        proc.stepNote[col].store (TelefaxBleepProcessor::gridNotes - 1 - row);
        proc.stepGate[col].store (true);
    }
    lastDragCol = col;
    repaint();
}

void SeqGrid::mouseDown (const juce::MouseEvent& e) { apply (e.position, true); }
void SeqGrid::mouseDrag (const juce::MouseEvent& e) { apply (e.position, false); }

//==============================================================================
TelefaxBleepEditor::TelefaxBleepEditor (TelefaxBleepProcessor& p)
    : AudioProcessorEditor (&p), proc (p), grid (p)
{
    const char* ids[]   = { "duty", "attack", "release", "bits", "rate", "arpRate", "octaves", "seqSteps", "seqGate", "volume" };
    const char* names[] = { "PULSE", "ATTACK", "RELEASE", "BITS", "CRUSH", "ARP SPD", "ARP OCT", "STEPS", "GATE", "VOLUME" };

    for (int i = 0; i < 10; ++i)
    {
        auto k = std::make_unique<Knob>();
        k->slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, ttCyan);
        k->slider.setColour (juce::Slider::thumbColourId, ttYellow);
        k->slider.setColour (juce::Slider::textBoxTextColourId, ttWhite);
        k->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        k->label.setText (names[i], juce::dontSendNotification);
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setColour (juce::Label::textColourId, ttYellow);
        k->label.setFont (mono (13.0f));
        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);
        k->att = std::make_unique<SliderAttachment> (proc.apvts, ids[i], k->slider);
        knobs.push_back (std::move (k));
    }

    auto setupBox = [this] (juce::ComboBox& b, const juce::StringArray& items, const char* id, std::unique_ptr<ComboAttachment>& att)
    {
        b.addItemList (items, 1);
        b.setColour (juce::ComboBox::backgroundColourId, ttBlue);
        b.setColour (juce::ComboBox::textColourId, ttWhite);
        addAndMakeVisible (b);
        att = std::make_unique<ComboAttachment> (proc.apvts, id, b);
    };
    setupBox (waveBox, { "Pulse", "Triangle", "Noise" }, "wave", waveAtt);
    setupBox (resBox, { "1/4", "1/8", "1/16", "1/32" }, "seqRes", resAtt);
    setupBox (octBox, { "Oct 1", "Oct 2", "Oct 3", "Oct 4", "Oct 5" }, "seqOct", octAtt);

    for (auto* b : { &arpButton, &seqButton })
    {
        b->setColour (juce::ToggleButton::textColourId, ttYellow);
        b->setColour (juce::ToggleButton::tickColourId, ttCyan);
        addAndMakeVisible (*b);
    }
    arpAtt = std::make_unique<ButtonAttachment> (proc.apvts, "arp", arpButton);
    seqAtt = std::make_unique<ButtonAttachment> (proc.apvts, "seq", seqButton);

    for (auto* b : { &clearButton, &randomButton })
    {
        b->setColour (juce::TextButton::buttonColourId, ttRed);
        b->setColour (juce::TextButton::textColourOffId, ttWhite);
        addAndMakeVisible (*b);
    }
    clearButton.onClick  = [this] { proc.clearPattern();  grid.repaint(); };
    randomButton.onClick = [this] { proc.randomPattern(); grid.repaint(); };

    addAndMakeVisible (grid);
    setSize (760, 720);
}

void TelefaxBleepEditor::paint (juce::Graphics& g)
{
    g.fillAll (ttBlack);
    g.setColour (ttBlue);
    g.fillRect (0, 0, getWidth(), 40);
    g.setFont (mono (22.0f));
    g.setColour (ttYellow);
    g.drawText ("P888  TELEFAX BLEEP", 12, 0, 360, 40, juce::Justification::centredLeft);
    g.setColour (ttWhite);
    g.drawText ("v0.2", getWidth() - 80, 0, 68, 40, juce::Justification::centredRight);

    g.setFont (mono (13.0f));
    g.setColour (ttCyan);
    g.drawText ("MATRIX: click a square to set a step, click it again to clear. Press play in your DAW.",
                10, 312, getWidth() - 20, 18, juce::Justification::centredLeft);
}

void TelefaxBleepEditor::resized()
{
    waveBox.setBounds (12, 50, 110, 26);
    arpButton.setBounds (130, 50, 64, 26);
    seqButton.setBounds (200, 50, 64, 26);
    resBox.setBounds (272, 50, 80, 26);
    octBox.setBounds (360, 50, 90, 26);
    clearButton.setBounds (560, 50, 90, 26);
    randomButton.setBounds (658, 50, 90, 26);

    const int top = 84, w = 148, h = 110;
    for (int i = 0; i < (int) knobs.size(); ++i)
    {
        const int col = i % 5, row = i / 5;
        const int x = 6 + col * (w + 2), y = top + row * (h + 2);
        knobs[(size_t) i]->label.setBounds (x, y, w, 16);
        knobs[(size_t) i]->slider.setBounds (x, y + 16, w, h - 18);
    }

    grid.setBounds (10, 334, getWidth() - 20, getHeight() - 344);
}
