#include "PluginProcessor.h"
#include "PluginEditor.h"

TelefaxBleepProcessor::TelefaxBleepProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    demoPattern();
}

void TelefaxBleepProcessor::clearPattern()
{
    for (int s = 0; s < maxSteps; ++s) { stepNote[s].store (12); stepGate[s].store (false); stepTie[s].store (false); }
}

void TelefaxBleepProcessor::demoPattern()
{
    const int notes[maxSteps] = { 0, 12, 7, 12, 3, 12, 7, 15, 0, 12, 7, 12, 5, 10, 7, 19 };
    for (int s = 0; s < maxSteps; ++s) { stepNote[s].store (notes[s]); stepGate[s].store (true); stepTie[s].store (false); }
}

void TelefaxBleepProcessor::randomPattern()
{
    const int scale[] = { 0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24 };
    auto& r = juce::Random::getSystemRandom();
    for (int s = 0; s < maxSteps; ++s)
    {
        stepNote[s].store (scale[r.nextInt (11)]);
        stepGate[s].store (s == 0 || r.nextFloat() < 0.7f);
        stepTie[s].store (r.nextFloat() < 0.12f);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout TelefaxBleepProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "wave", 1 }, "Wave", StringArray { "Pulse", "Triangle", "Noise" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "duty", 1 }, "Pulse Width", NormalisableRange<float> (0.05f, 0.5f), 0.25f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", NormalisableRange<float> (0.001f, 1.0f, 0.0f, 0.4f), 0.002f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (0.01f, 2.0f, 0.0f, 0.4f), 0.15f));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "bits", 1 }, "Bit Depth", 2, 16, 16));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "rate", 1 }, "Sample Crush", NormalisableRange<float> (1.0f, 32.0f, 0.0f, 0.5f), 1.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "arp", 1 }, "Arp", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "arpRate", 1 }, "Arp Speed (Hz)", NormalisableRange<float> (2.0f, 40.0f), 16.0f));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "octaves", 1 }, "Arp Octaves", 1, 3, 1));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "seq", 1 }, "Sequencer", true));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "seqSteps", 1 }, "Steps", 1, 16, 16));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "seqRes", 1 }, "Step Length", StringArray { "1/4", "1/8", "1/16", "1/32" }, 2));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "seqGate", 1 }, "Gate Length", NormalisableRange<float> (0.05f, 1.0f), 0.5f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "seqOct", 1 }, "Octave", StringArray { "Oct 1", "Oct 2", "Oct 3", "Oct 4", "Oct 5" }, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (0.0f, 1.0f), 0.6f));
    return l;
}

void TelefaxBleepProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& v : voices) v = Voice();
    heldNotes.clear();
    arpNote = -1;
    arpSamplesLeft = 0.0;
    lastStepIdx = -1;
    seqNote = -1;
    seqGateOpen = false;
    currentStep.store (-1);
}

bool TelefaxBleepProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void TelefaxBleepProcessor::noteOn (int note, float vel)
{
    Voice* target = nullptr;
    for (auto& v : voices) if (v.note == note) { target = &v; break; }
    if (target == nullptr)
        for (auto& v : voices) if (! v.gate && v.env < 0.0005f) { target = &v; break; }
    if (target == nullptr)
    {
        target = &voices[0];
        for (auto& v : voices) if (v.age < target->age) target = &v;
    }
    target->note = note;
    target->velocity = vel;
    target->gate = true;
    target->age = ++ageCounter;
    target->phase = 0.0;
}

void TelefaxBleepProcessor::noteOff (int note)
{
    for (auto& v : voices) if (v.note == note) v.gate = false;
}

float TelefaxBleepProcessor::renderVoice (Voice& v, float duty, float attackCoef, float releaseCoef, int wave)
{
    if (v.note < 0) return 0.0f;
    if (v.gate) v.env += (1.0f - v.env) * attackCoef;
    else        v.env -= v.env * releaseCoef;
    if (! v.gate && v.env < 0.0001f) { v.env = 0.0f; v.note = -1; return 0.0f; }

    const double freq = 440.0 * std::pow (2.0, (v.note - 69) / 12.0);
    v.phase += freq / sr;
    if (v.phase >= 1.0) v.phase -= std::floor (v.phase);

    float s = 0.0f;
    if (wave == 0)      s = v.phase < duty ? 1.0f : -1.0f;
    else if (wave == 1) { float t = (float) v.phase; s = 4.0f * std::abs (t - 0.5f) - 1.0f;
                          s = std::round (s * 8.0f) / 8.0f; } // stepped, chip style
    else                s = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;

    return s * v.env * v.velocity;
}

void TelefaxBleepProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int wave       = (int) apvts.getRawParameterValue ("wave")->load();
    const float duty     = apvts.getRawParameterValue ("duty")->load();
    const float attack   = apvts.getRawParameterValue ("attack")->load();
    const float release  = apvts.getRawParameterValue ("release")->load();
    const int bits       = (int) apvts.getRawParameterValue ("bits")->load();
    const float crush    = apvts.getRawParameterValue ("rate")->load();
    const bool arpOn     = apvts.getRawParameterValue ("arp")->load() > 0.5f;
    const float arpRate  = apvts.getRawParameterValue ("arpRate")->load();
    const int octaves    = (int) apvts.getRawParameterValue ("octaves")->load();
    const float volume   = apvts.getRawParameterValue ("volume")->load();

    const float attackCoef  = 1.0f - std::exp (-1.0f / (float) (attack * sr));
    const float releaseCoef = 1.0f - std::exp (-1.0f / (float) (release * sr));
    const double arpStep    = sr / arpRate;
    const float levels      = std::pow (2.0f, (float) bits - 1.0f);

    // sequencer setup: follow the host's tempo and transport
    const bool seqOn      = apvts.getRawParameterValue ("seq")->load() > 0.5f;
    const int seqLen      = juce::jlimit (1, maxSteps, (int) apvts.getRawParameterValue ("seqSteps")->load());
    const int resIdx      = juce::jlimit (0, 3, (int) apvts.getRawParameterValue ("seqRes")->load());
    const float gateLen   = apvts.getRawParameterValue ("seqGate")->load();
    const int baseNote    = 36 + 12 * (int) apvts.getRawParameterValue ("seqOct")->load();
    const double stepsPerBeatTable[] = { 1.0, 2.0, 4.0, 8.0 };
    const double stepsPerBeat = stepsPerBeatTable[resIdx];

    double bpm = 120.0, ppqStart = internalPpq;
    bool hasHost = false, playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hasHost = true;
            if (auto b = pos->getBpm()) bpm = *b;
            playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) ppqStart = *p;
        }
    const bool runSeq = seqOn && (playing || ! hasHost);
    const double ppqPerSample = bpm / (60.0 * sr);

    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    auto it = midi.cbegin();
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        while (it != midi.cend() && (*it).samplePosition <= i)
        {
            const auto m = (*it).getMessage();
            if (m.isNoteOn())
            {
                const int n = m.getNoteNumber();
                if (std::find (heldNotes.begin(), heldNotes.end(), n) == heldNotes.end())
                {
                    heldNotes.push_back (n);
                    std::sort (heldNotes.begin(), heldNotes.end());
                }
                arpVelocity = m.getFloatVelocity();
                if (! arpOn) noteOn (n, m.getFloatVelocity());
            }
            else if (m.isNoteOff())
            {
                const int n = m.getNoteNumber();
                heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), n), heldNotes.end());
                if (! arpOn) noteOff (n);
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff())
            {
                heldNotes.clear();
                for (auto& v : voices) v.gate = false;
            }
            ++it;
        }

        if (runSeq)
        {
            const double stepPos = (ppqStart + i * ppqPerSample) * stepsPerBeat;
            if (stepPos >= 0.0)
            {
                const long long idx = (long long) std::floor (stepPos);
                const double frac = stepPos - (double) idx;
                const int step = (int) (idx % seqLen);
                if (idx != lastStepIdx)
                {
                    const int prev = lastStepIdx >= 0 ? (int) (lastStepIdx % seqLen) : -1;
                    const bool tied = prev >= 0 && stepTie[prev].load() && seqNote >= 0;
                    lastStepIdx = idx;
                    currentStep.store (step);
                    if (stepGate[step].load())
                    {
                        const int n = juce::jlimit (0, 127, baseNote + stepNote[step].load());
                        if (! (tied && n == seqNote))
                        {
                            if (seqNote >= 0) noteOff (seqNote);
                            seqNote = n;
                            noteOn (n, 0.8f);
                        }
                        seqGateOpen = true;
                    }
                    else
                    {
                        if (seqNote >= 0) { noteOff (seqNote); seqNote = -1; }
                        seqGateOpen = false;
                    }
                }
                if (seqGateOpen && ! stepTie[step].load() && frac >= gateLen && seqNote >= 0)
                {
                    noteOff (seqNote);
                    seqNote = -1;
                    seqGateOpen = false;
                }
            }
        }
        else if (seqNote >= 0 || lastStepIdx >= 0)
        {
            if (seqNote >= 0) noteOff (seqNote);
            seqNote = -1;
            seqGateOpen = false;
            lastStepIdx = -1;
            currentStep.store (-1);
        }

        if (arpOn)
        {
            if (heldNotes.empty())
            {
                if (arpNote >= 0) { noteOff (arpNote); arpNote = -1; }
                arpSamplesLeft = 0.0;
            }
            else
            {
                arpSamplesLeft -= 1.0;
                if (arpSamplesLeft <= 0.0)
                {
                    if (arpNote >= 0) noteOff (arpNote);
                    const int count = (int) heldNotes.size() * octaves;
                    arpIndex = (arpIndex + 1) % juce::jmax (1, count);
                    const int n = heldNotes[(size_t) (arpIndex % (int) heldNotes.size())]
                                  + 12 * (arpIndex / (int) heldNotes.size());
                    arpNote = juce::jlimit (0, 127, n);
                    noteOn (arpNote, arpVelocity);
                    arpSamplesLeft += arpStep;
                }
            }
        }

        float s = 0.0f;
        for (auto& v : voices) s += renderVoice (v, duty, attackCoef, releaseCoef, wave);
        s *= 0.25f;

        // sample-rate crush
        crushCounter += 1.0;
        if (crushCounter >= crush) { crushCounter -= crush; holdL = s; }
        s = holdL;

        // bit crush
        if (bits < 16) s = std::round (s * levels) / levels;

        s = std::tanh (s * 1.2f) * volume;
        left[i] = s;
        if (right != nullptr) right[i] = s;
    }
    juce::ignoreUnused (holdR);
    if (! hasHost) internalPpq += buffer.getNumSamples() * ppqPerSample;
}

void TelefaxBleepProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::String pat;
    for (int s = 0; s < maxSteps; ++s)
        pat << stepNote[s].load() << "," << (stepGate[s].load() ? 1 : 0) << "," << (stepTie[s].load() ? 1 : 0) << ";";
    state.setProperty ("pattern", pat, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TelefaxBleepProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            const auto pat = apvts.state.getProperty ("pattern").toString();
            if (pat.isNotEmpty())
            {
                auto steps = juce::StringArray::fromTokens (pat, ";", "");
                for (int s = 0; s < maxSteps && s < steps.size(); ++s)
                {
                    auto f = juce::StringArray::fromTokens (steps[s], ",", "");
                    if (f.size() < 3) continue;
                    stepNote[s].store (juce::jlimit (0, gridNotes - 1, f[0].getIntValue()));
                    stepGate[s].store (f[1].getIntValue() != 0);
                    stepTie[s].store (f[2].getIntValue() != 0);
                }
            }
        }
}

juce::AudioProcessorEditor* TelefaxBleepProcessor::createEditor()
{
    return new TelefaxBleepEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TelefaxBleepProcessor();
}
