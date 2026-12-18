#include "PluginEditor.h"

namespace
{
    const juce::Colour ttBlack   (0xff000000);
    const juce::Colour ttYellow  (0xffffff00);
    const juce::Colour ttCyan    (0xff00ffff);
    const juce::Colour ttWhite   (0xffffffff);
    const juce::Colour ttBlue    (0xff0000ff);
    const juce::Colour ttRed     (0xffff0000);
    const juce::Colour ttGreen   (0xff00ff00);
    const juce::Colour ttMagenta (0xffff00ff);
    const juce::Colour ttNavy    (0xff202050);

    juce::FontOptions mono (float size) { return juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold); }
    using P = TelefaxBleepProcessor;

    constexpr int cellW = 76, ctlH = 80, labelH = 14, titleH = 16, rowGap = 6, contentTop = 84, margin = 10;
}

//============================================================================== grid
SeqGrid::SeqGrid (TelefaxBleepProcessor& p) : proc (p) { startTimerHz (30); }

juce::Rectangle<float> SeqGrid::cellArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft ((float) labelW).withTrimmedTop ((float) headerH).withTrimmedBottom ((float) rowH * 2.0f + 4.0f);
}
float SeqGrid::cellW() const { return cellArea().getWidth() / (float) P::maxSteps; }
float SeqGrid::cellH() const { return cellArea().getHeight() / (float) P::gridNotes; }

void SeqGrid::timerCallback()
{
    const int s = proc.currentStep.load(), b = proc.editBank();
    const int len = (int) proc.apvts.getRawParameterValue ("seqSteps")->load();
    if (s != lastShownStep || b != lastShownBank || len != lastShownLen)
    { lastShownStep = s; lastShownBank = b; lastShownLen = len; repaint(); }
}

void SeqGrid::paint (juce::Graphics& g)
{
    const auto area = cellArea();
    const float cw = cellW(), ch = cellH();
    const int len = (int) proc.apvts.getRawParameterValue ("seqSteps")->load();
    const int cur = proc.currentStep.load();
    const int b = proc.editBank();
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    g.fillAll (ttBlack);
    g.setFont (mono (11.0f));
    for (int r = 0; r < P::gridNotes; ++r)
    {
        const int note = P::gridNotes - 1 - r;
        const bool black = juce::String (names[note % 12]).contains ("#");
        const float y = area.getY() + r * ch;
        g.setColour (black ? juce::Colour (0xff101030) : ttNavy);
        g.fillRect (area.getX(), y, area.getWidth(), ch);
        g.setColour (note % 12 == 0 ? ttYellow : (black ? juce::Colours::grey : ttWhite));
        g.drawText (names[note % 12] + juce::String (note == 24 ? "+" : ""), 0, (int) y, labelW - 4, (int) ch, juce::Justification::centredRight);
    }
    const float tieY = area.getBottom() + 2.0f, accY = tieY + (float) rowH + 2.0f;
    for (int s = 0; s < P::maxSteps; ++s)
    {
        const float x = area.getX() + s * cw;
        const bool active = s < len;
        if (s == cur) { g.setColour (ttBlue.withAlpha (0.6f)); g.fillRect (x, area.getY(), cw, area.getHeight()); }
        g.setColour (s == cur ? ttYellow : (s % 4 == 0 ? ttCyan : juce::Colours::grey));
        g.drawText (juce::String (s + 1), (int) x, 0, (int) cw, headerH, juce::Justification::centred);
        if (proc.stepGate[b][s].load())
        {
            const int note = proc.stepNote[b][s].load();
            const float y = area.getY() + (P::gridNotes - 1 - note) * ch;
            const bool acc = proc.stepAccent[b][s].load();
            g.setColour (active ? (s == cur ? ttYellow : (acc ? ttWhite : ttCyan)) : juce::Colours::darkgrey);
            g.fillRect (x + 2.0f, y + 1.0f, cw - 4.0f, ch - 2.0f);
            if (proc.stepTie[b][s].load()) g.fillRect (x + cw - 2.0f, y + ch * 0.35f, 4.0f, ch * 0.3f);
        }
        g.setColour (juce::Colour (0xff202020));
        g.fillRect (x + 1.0f, tieY, cw - 2.0f, (float) rowH);
        g.fillRect (x + 1.0f, accY, cw - 2.0f, (float) rowH);
        if (proc.stepTie[b][s].load()) { g.setColour (active ? ttGreen : juce::Colours::darkgrey); g.fillRect (x + 2.0f, tieY + 4.0f, cw - 4.0f, (float) rowH - 8.0f); }
        if (proc.stepAccent[b][s].load()) { g.setColour (active ? ttMagenta : juce::Colours::darkgrey); g.fillRect (x + 2.0f, accY + 3.0f, cw - 4.0f, (float) rowH - 6.0f); }
        if (! active) { g.setColour (ttBlack.withAlpha (0.6f)); g.fillRect (x, area.getY(), cw, area.getHeight()); }
    }
    for (int s = 0; s <= P::maxSteps; ++s)
    {
        const float x = area.getX() + s * cw;
        g.setColour (s % 4 == 0 ? juce::Colour (0xff6060a0) : juce::Colour (0xff000040));
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
    }
    g.setColour (ttGreen);   g.drawText ("TIE", 0, (int) tieY, labelW - 4, rowH, juce::Justification::centredRight);
    g.setColour (ttMagenta); g.drawText ("ACC", 0, (int) accY, labelW - 4, rowH, juce::Justification::centredRight);
}

void SeqGrid::apply (juce::Point<float> p, bool isDown)
{
    const auto area = cellArea();
    if (p.x < area.getX()) return;
    const int col = (int) ((p.x - area.getX()) / cellW());
    if (col < 0 || col >= P::maxSteps) return;
    const int b = proc.editBank();
    const float tieY = area.getBottom() + 2.0f, accY = tieY + (float) rowH + 2.0f;
    if (isDown)
    {
        lastDragCol = -1;
        if (p.y >= accY) dragMode = proc.stepAccent[b][col].load() ? 6 : 5;
        else if (p.y > area.getBottom()) dragMode = proc.stepTie[b][col].load() ? 4 : 3;
        else
        {
            const int row = juce::jlimit (0, P::gridNotes - 1, (int) ((p.y - area.getY()) / cellH()));
            const int note = P::gridNotes - 1 - row;
            dragMode = (proc.stepGate[b][col].load() && proc.stepNote[b][col].load() == note) ? 2 : 1;
        }
    }
    if (dragMode == 3 || dragMode == 4) proc.stepTie[b][col].store (dragMode == 3);
    else if (dragMode == 5 || dragMode == 6) proc.stepAccent[b][col].store (dragMode == 5);
    else if (dragMode == 2) { if (! isDown && col == lastDragCol) return; proc.stepGate[b][col].store (false); }
    else if (dragMode == 1)
    {
        const int row = juce::jlimit (0, P::gridNotes - 1, (int) ((p.y - area.getY()) / cellH()));
        proc.stepNote[b][col].store (P::gridNotes - 1 - row);
        proc.stepGate[b][col].store (true);
    }
    lastDragCol = col;
    repaint();
}

void SeqGrid::mouseDown (const juce::MouseEvent& e) { apply (e.position, true); }
void SeqGrid::mouseDrag (const juce::MouseEvent& e) { apply (e.position, false); }

//============================================================================== lfo scope
void LfoScope::timerCallback()
{
    for (int k = 0; k < 4; ++k) hist[(size_t) k][(size_t) pos] = proc.lfoView[k].load();
    pos = (pos + 1) % 120;
    repaint();
}

void LfoScope::paint (juce::Graphics& g)
{
    const juce::Colour cols[] = { ttCyan, ttYellow, ttMagenta, ttGreen };
    g.fillAll (ttBlack);
    const float w = (float) getWidth() / 4.0f, h = (float) getHeight();
    for (int k = 0; k < 4; ++k)
    {
        const float x0 = k * w + 4.0f, ww = w - 8.0f;
        g.setColour (ttNavy); g.fillRect (x0, 16.0f, ww, h - 20.0f);
        g.setColour (cols[k]); g.setFont (mono (12.0f));
        g.drawText ("LFO " + juce::String (k + 1), (int) x0, 0, (int) ww, 14, juce::Justification::centredLeft);
        juce::Path path;
        for (int i = 0; i < 120; ++i)
        {
            const float v = hist[(size_t) k][(size_t) ((pos + i) % 120)];
            const float x = x0 + ww * (float) i / 119.0f;
            const float y = 16.0f + (h - 20.0f) * (0.5f - 0.45f * juce::jlimit (-1.0f, 1.0f, v));
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.strokePath (path, juce::PathStrokeType (2.0f));
    }
}

//============================================================================== editor
TelefaxBleepEditor::Cell* TelefaxBleepEditor::makeCell (const juce::String& id, const juce::String& labelText, juce::Colour c)
{
    auto cell = std::make_unique<Cell>();
    cell->id = id;
    cell->label.setText (labelText, juce::dontSendNotification);
    cell->label.setJustificationType (juce::Justification::centred);
    cell->label.setColour (juce::Label::textColourId, c);
    cell->label.setFont (mono (11.0f));
    auto* prm = proc.apvts.getParameter (id);
    jassert (prm != nullptr);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (prm))
    {
        cell->box = std::make_unique<juce::ComboBox>();
        cell->box->addItemList (choice->choices, 1);
        cell->box->setColour (juce::ComboBox::backgroundColourId, ttBlue);
        cell->box->setColour (juce::ComboBox::textColourId, ttWhite);
        cell->box->setColour (juce::ComboBox::outlineColourId, c);
        cell->cAtt = std::make_unique<ComboAttachment> (proc.apvts, id, *cell->box);
    }
    else if (dynamic_cast<juce::AudioParameterBool*> (prm) != nullptr)
    {
        cell->tog = std::make_unique<juce::ToggleButton> ("ON");
        cell->tog->setColour (juce::ToggleButton::textColourId, ttWhite);
        cell->tog->setColour (juce::ToggleButton::tickColourId, c);
        cell->bAtt = std::make_unique<ButtonAttachment> (proc.apvts, id, *cell->tog);
    }
    else
    {
        cell->slider = std::make_unique<juce::Slider> (juce::Slider::RotaryVerticalDrag, juce::Slider::TextBoxBelow);
        cell->slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 14);
        cell->slider->setColour (juce::Slider::rotarySliderFillColourId, c);
        cell->slider->setColour (juce::Slider::rotarySliderOutlineColourId, ttNavy);
        cell->slider->setColour (juce::Slider::thumbColourId, ttWhite);
        cell->slider->setColour (juce::Slider::textBoxTextColourId, ttWhite);
        cell->slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        cell->sAtt = std::make_unique<SliderAttachment> (proc.apvts, id, *cell->slider);
        cell->slider->setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
    }
    addChildComponent (cell->label);
    addChildComponent (cell->comp());
    ++controlCount;
    cells.push_back (std::move (cell));
    return cells.back().get();
}

void TelefaxBleepEditor::addSection (Page& p, const juce::String& title, juce::Colour c,
                                     std::initializer_list<std::pair<juce::String, juce::String>> ids)
{
    Section s { title, c, {}, {} };
    for (auto& [id, label] : ids) s.cells.push_back (makeCell (id, label, c));
    p.sections.push_back (std::move (s));
}

TelefaxBleepEditor::TelefaxBleepEditor (TelefaxBleepProcessor& p)
    : AudioProcessorEditor (&p), proc (p), grid (p), scope (p)
{
    // ---- P100 oscillators
    {
        Page pg { "P100 OSC", {}, false, false };
        const juce::Colour oc[] = { ttCyan, ttYellow, ttMagenta };
        for (int o = 0; o < 3; ++o)
        {
            const juce::String n = "o" + juce::String (o + 1);
            addSection (pg, "OSC " + juce::String (o + 1), oc[o], { { n + "wave", "WAVE" }, { n + "oct", "OCTAVE" }, { n + "semi", "SEMI" },
                        { n + "fine", "FINE" }, { n + "level", "LEVEL" }, { n + "pw", "PULSE W" }, { n + "pan", "PAN" }, { n + "rphase", "RND PHS" } });
        }
        addSection (pg, "SUB + NOISE + MOD", ttGreen, { { "sub", "SUB" }, { "subWave", "SUB WAVE" }, { "noise", "NOISE" }, { "noiseCol", "COLOUR" },
                    { "ring", "RING 1x2" }, { "fm", "FM 3>1" }, { "sync", "SYNC 2>1" } });
        addSection (pg, "UNISON", ttWhite, { { "unison", "VOICES" }, { "uniDetune", "DETUNE" }, { "uniSpread", "SPREAD" } });
        addSection (pg, "VOICING", ttRed, { { "glide", "GLIDE" }, { "mono", "MONO" }, { "legato", "LEGATO" }, { "voices", "POLY" },
                    { "bendRange", "BEND" }, { "velSens", "VELOCITY" }, { "tune", "TUNE" } });
        pages.push_back (std::move (pg));
    }
    // ---- P200 filters + envelopes
    {
        Page pg { "P200 FILTER/ENV", {}, false, false };
        for (int k = 0; k < 2; ++k)
        {
            const juce::String n = k == 0 ? "f1" : "f2";
            addSection (pg, "FILTER " + juce::String (k + 1), k == 0 ? ttYellow : ttCyan, { { n + "type", "TYPE" }, { n + "cut", "CUTOFF" }, { n + "res", "RESO" },
                        { n + "drive", "DRIVE" }, { n + "env", "ENV AMT" }, { n + "key", "KEY TRK" }, { n + "vel", "VEL" } });
        }
        addSection (pg, "ROUTING", ttWhite, { { "fRoute", "ROUTE" }, { "fMix", "F1 > F2" } });
        addSection (pg, "AMP ENVELOPE", ttGreen, { { "ampA", "ATTACK" }, { "ampD", "DECAY" }, { "ampS", "SUSTAIN" }, { "ampR", "RELEASE" } });
        addSection (pg, "FILTER ENVELOPE", ttYellow, { { "fenvA", "ATTACK" }, { "fenvD", "DECAY" }, { "fenvS", "SUSTAIN" }, { "fenvR", "RELEASE" } });
        addSection (pg, "MOD ENVELOPE", ttMagenta, { { "menvA", "ATTACK" }, { "menvD", "DECAY" }, { "menvS", "SUSTAIN" }, { "menvR", "RELEASE" } });
        pages.push_back (std::move (pg));
    }
    // ---- P300/P400 LFOs
    const juce::Colour lc[] = { ttCyan, ttYellow, ttMagenta, ttGreen };
    for (int half = 0; half < 2; ++half)
    {
        Page pg { half == 0 ? "P300 LFO 1-2" : "P400 LFO 3-4", {}, false, true };
        for (int k = half * 2; k < half * 2 + 2; ++k)
        {
            const juce::String n = "lfo" + juce::String (k + 1);
            addSection (pg, "LFO " + juce::String (k + 1), lc[k], { { n + "wave", "SHAPE" }, { n + "sync", "SYNC" }, { n + "rate", "RATE HZ" },
                        { n + "div", "SYNC RATE" }, { n + "trig", "TRIGGER" }, { n + "phase", "PHASE" }, { n + "fade", "FADE IN" },
                        { n + "smooth", "SMOOTH" }, { n + "uni", "UNIPOLAR" }, { n + "destA", "TARGET A" }, { n + "amtA", "AMOUNT A" },
                        { n + "destB", "TARGET B" }, { n + "amtB", "AMOUNT B" } });
        }
        pages.push_back (std::move (pg));
    }
    // ---- P500 mod matrix
    {
        Page pg { "P500 MOD MATRIX", {}, false, false };
        for (int g4 = 0; g4 < 4; ++g4)
        {
            Section s { "SLOTS " + juce::String (g4 * 4 + 1) + "-" + juce::String (g4 * 4 + 4), lc[g4], {}, {} };
            for (int m = g4 * 4; m < g4 * 4 + 4; ++m)
            {
                const juce::String n = "m" + juce::String (m + 1);
                s.cells.push_back (makeCell (n + "src", juce::String (m + 1) + " FROM", lc[g4]));
                s.cells.push_back (makeCell (n + "dst", juce::String (m + 1) + " TO", lc[g4]));
                s.cells.push_back (makeCell (n + "amt", juce::String (m + 1) + " AMT", lc[g4]));
            }
            pg.sections.push_back (std::move (s));
        }
        pages.push_back (std::move (pg));
    }
    // ---- P600 FX
    {
        Page pg { "P600 FX RACK", {}, false, false };
        addSection (pg, "DISTORTION", ttRed, { { "distType", "TYPE" }, { "distAmt", "DRIVE" }, { "distMix", "MIX" } });
        addSection (pg, "CRUSH", ttMagenta, { { "bits", "BITS" }, { "rate", "S.RATE" } });
        addSection (pg, "EQ", ttWhite, { { "lowCut", "LOW CUT" }, { "highCut", "HIGH CUT" } });
        addSection (pg, "CHORUS", ttCyan, { { "chRate", "RATE" }, { "chDepth", "DEPTH" }, { "chMix", "MIX" } });
        addSection (pg, "PHASER", ttYellow, { { "phRate", "RATE" }, { "phDepth", "DEPTH" }, { "phFb", "FEEDBACK" }, { "phMix", "MIX" } });
        addSection (pg, "DELAY", ttGreen, { { "dlyTime", "TIME" }, { "dlyFb", "FEEDBACK" }, { "dlyTone", "TONE" }, { "dlyMix", "MIX" }, { "dlyPing", "PING PONG" } });
        addSection (pg, "REVERB", ttMagenta, { { "rvSize", "SIZE" }, { "rvDamp", "DAMP" }, { "rvWidth", "WIDTH" }, { "rvMix", "MIX" } });
        addSection (pg, "MASTER", ttWhite, { { "width", "WIDTH" }, { "pan", "PAN" }, { "volume", "VOLUME" } });
        pages.push_back (std::move (pg));
    }
    // ---- P700 arp + sequencer
    {
        Page pg { "P700 SEQ/ARP", {}, true, false };
        addSection (pg, "SEQUENCER", ttCyan, { { "seq", "SEQ" }, { "seqSteps", "STEPS" }, { "seqRes", "STEP LEN" }, { "seqGate", "GATE" },
                    { "seqOct", "OCTAVE" }, { "seqDir", "DIRECTION" }, { "swing", "SWING" }, { "transpose", "TRANSP" },
                    { "accent", "ACCENT" }, { "chance", "CHANCE" } });
        addSection (pg, "ARPEGGIATOR", ttGreen, { { "arp", "ARP" }, { "arpMode", "MODE" }, { "arpSync", "SYNC" }, { "arpRate", "RATE HZ" },
                    { "arpDiv", "SYNC RATE" }, { "octaves", "OCTAVES" }, { "arpGate", "GATE" } });
        pages.push_back (std::move (pg));
    }

    for (int i = 0; i < (int) pages.size(); ++i)
    {
        auto b = std::make_unique<juce::TextButton> (pages[(size_t) i].name);
        b->setColour (juce::TextButton::buttonColourId, ttNavy);
        b->setColour (juce::TextButton::buttonOnColourId, ttYellow);
        b->setColour (juce::TextButton::textColourOffId, ttWhite);
        b->setColour (juce::TextButton::textColourOnId, ttBlack);
        b->onClick = [this, i] { showPage (i); };
        addAndMakeVisible (*b);
        pageButtons.push_back (std::move (b));
    }

    auto addAction = [this] (const char* name, juce::Colour c, std::function<void()> fn)
    {
        auto b = std::make_unique<juce::TextButton> (name);
        b->setColour (juce::TextButton::buttonColourId, c);
        b->setColour (juce::TextButton::textColourOffId, (c == ttYellow || c == ttCyan || c == ttGreen) ? ttBlack : ttWhite);
        b->onClick = [this, fn] { fn(); grid.repaint(); };
        addChildComponent (*b);
        actions.push_back (std::move (b));
    };
    // seq page actions 0..6
    addAction ("CLEAR",  ttRed,     [this] { proc.clearPattern(); });
    addAction ("RANDOM", ttMagenta, [this] { proc.randomPattern(); });
    addAction ("<",      ttBlue,    [this] { proc.shiftPattern (-1); });
    addAction (">",      ttBlue,    [this] { proc.shiftPattern (1); });
    addAction ("-1",     ttBlue,    [this] { proc.transposePattern (-1); });
    addAction ("+1",     ttBlue,    [this] { proc.transposePattern (1); });
    addAction ("COPY >", ttGreen,   [this] { proc.copyToNextBank(); });
    // always-visible action 7
    addAction ("RND PATCH", ttMagenta, [this] { proc.randomPatch(); });
    actions[7]->setVisible (true);

    for (int i = 0; i < P::numBanks; ++i)
    {
        auto& b = bankButtons[i];
        b.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        b.setColour (juce::TextButton::buttonColourId, ttNavy);
        b.setColour (juce::TextButton::buttonOnColourId, ttYellow);
        b.setColour (juce::TextButton::textColourOffId, ttWhite);
        b.setColour (juce::TextButton::textColourOnId, ttBlack);
        b.onClick = [this, i]
        {
            if (auto* prm = proc.apvts.getParameter ("bank")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
            grid.repaint();
        };
        addAndMakeVisible (b);
    }

    presetBox.addItemList (P::presetNames(), 1);
    presetBox.setTextWhenNothingSelected ("PRESETS");
    presetBox.setColour (juce::ComboBox::backgroundColourId, ttRed);
    presetBox.setColour (juce::ComboBox::textColourId, ttWhite);
    presetBox.onChange = [this] { const int idx = presetBox.getSelectedItemIndex(); if (idx >= 0) proc.applyPreset (idx); };
    addAndMakeVisible (presetBox);

    addChildComponent (grid);
    addChildComponent (scope);
    startTimerHz (10);
    setSize (1120, 820);
    showPage (0);
}

void TelefaxBleepEditor::showPage (int index)
{
    currentPage = juce::jlimit (0, (int) pages.size() - 1, index);
    for (int i = 0; i < (int) pages.size(); ++i)
    {
        const bool on = i == currentPage;
        pageButtons[(size_t) i]->setToggleState (on, juce::dontSendNotification);
        for (auto& s : pages[(size_t) i].sections)
            for (auto* c : s.cells) { c->label.setVisible (on); c->comp()->setVisible (on); }
    }
    const auto& pg = pages[(size_t) currentPage];
    grid.setVisible (pg.showGrid);
    scope.setVisible (pg.showScope);
    for (int a = 0; a < 7; ++a) actions[(size_t) a]->setVisible (pg.showGrid);
    resized();
    repaint();
}

void TelefaxBleepEditor::timerCallback()
{
    const int b = proc.editBank();
    for (int i = 0; i < P::numBanks; ++i) bankButtons[i].setToggleState (i == b, juce::dontSendNotification);
}

void TelefaxBleepEditor::paint (juce::Graphics& g)
{
    g.fillAll (ttBlack);
    g.setColour (ttBlue);
    g.fillRect (0, 0, getWidth(), 40);
    g.setFont (mono (22.0f));
    g.setColour (ttYellow);
    g.drawText ("P888  TELEFAX BLEEP", 12, 0, 330, 40, juce::Justification::centredLeft);
    g.setFont (mono (13.0f));
    g.setColour (ttWhite);
    g.drawText ("v0.4  " + juce::String (controlCount) + " CONTROLS", getWidth() - 220, 0, 208, 40, juce::Justification::centredRight);

    // section titles
    g.setFont (mono (11.0f));
    for (auto& s : pages[(size_t) currentPage].sections)
    {
        const auto r = s.titleArea;
        g.setColour (s.colour);
        g.fillRect (r.getX() + 2, r.getCentreY(), r.getWidth() - 4, 2);
        const int tw = (int) (s.title.length() * 7 + 10);
        g.setColour (ttBlack);
        g.fillRect (r.getX() + 6, r.getY(), tw, r.getHeight());
        g.setColour (s.colour);
        g.drawText (s.title, r.getX() + 9, r.getY(), tw, r.getHeight(), juce::Justification::centredLeft);
    }
    if (pages[(size_t) currentPage].showGrid)
    {
        g.setFont (mono (12.0f));
        g.setColour (ttCyan);
        g.drawText ("MATRIX: click a square for a note, again to clear. TIE joins steps, ACC = louder. Pattern A-D at the top.",
                    margin, grid.getY() - 18, getWidth() - 2 * margin, 16, juce::Justification::centredLeft);
    }
}

void TelefaxBleepEditor::resized()
{
    // top bar
    presetBox.setBounds (350, 8, 180, 24);
    actions[7]->setBounds (536, 8, 90, 24);
    for (int i = 0; i < P::numBanks; ++i) bankButtons[i].setBounds (636 + i * 32, 8, 28, 24);

    // page tabs
    const int tabW = (getWidth() - 2 * margin) / juce::jmax (1, (int) pageButtons.size());
    for (int i = 0; i < (int) pageButtons.size(); ++i)
        pageButtons[(size_t) i]->setBounds (margin + i * tabW, 46, tabW - 4, 28);

    // flow the current page's sections
    auto& pg = pages[(size_t) currentPage];
    const int maxX = getWidth() - margin;
    const int rowH = titleH + labelH + ctlH + rowGap;
    int x = margin, y = contentTop;
    for (auto& s : pg.sections)
    {
        const int need = (int) s.cells.size() * cellW;
        if (x > margin && x + need > maxX) { x = margin; y += rowH; }
        int titleRowY = y, titleX = x, titleEnd = x;
        bool titled = false;
        for (auto* c : s.cells)
        {
            if (x + cellW > maxX)
            {
                if (! titled) { s.titleArea = { titleX, titleRowY, titleEnd - titleX, titleH }; titled = true; }
                x = margin; y += rowH;
            }
            const int cy = y + titleH;
            c->label.setBounds (x, cy, cellW, labelH);
            if (c->slider)   c->slider->setBounds (x + 2, cy + labelH, cellW - 4, ctlH);
            else if (c->box) c->box->setBounds (x + 3, cy + labelH + ctlH / 2 - 14, cellW - 6, 26);
            else             c->tog->setBounds (x + 10, cy + labelH + ctlH / 2 - 14, cellW - 14, 26);
            x += cellW;
            if (! titled) titleEnd = x;
        }
        if (! titled) s.titleArea = { titleX, titleRowY, titleEnd - titleX, titleH };
        x += 8;
    }
    const int below = y + rowH;

    if (pg.showScope) scope.setBounds (margin, below + 4, getWidth() - 2 * margin, juce::jmin (180, getHeight() - below - 14));
    if (pg.showGrid)
    {
        int ax = margin;
        const int ay = below;
        for (int a = 0; a < 7; ++a)
        {
            const int w = a < 2 ? 80 : (a == 6 ? 80 : 36);
            actions[(size_t) a]->setBounds (ax, ay, w, 24);
            ax += w + 6;
        }
        const int gridTop = ay + 50;
        grid.setBounds (margin, gridTop, getWidth() - 2 * margin, getHeight() - gridTop - margin);
    }
}
