#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    using juce::String;
    const juce::StringArray oscWaves { "Off", "Pulse", "Square", "Triangle", "Saw", "Sine", "Noise", "Bleep" };
    const juce::StringArray filterTypes { "Off", "LP 12", "LP 24", "HP 12", "HP 24", "Band", "Notch", "Peak" };
    const juce::StringArray lfoWaves { "Sine", "Triangle", "Saw up", "Saw down", "Square", "S&H", "Smooth rnd", "Bleep" };
    const juce::StringArray syncDivs { "4 bars", "2 bars", "1 bar", "1/2", "1/2 dot", "1/2 trip", "1/4", "1/4 dot", "1/4 trip",
                                       "1/8", "1/8 dot", "1/8 trip", "1/16", "1/16 dot", "1/16 trip", "1/32" };
    const double syncBeats[] = { 16.0, 8.0, 4.0, 2.0, 3.0, 4.0 / 3.0, 1.0, 1.5, 2.0 / 3.0,
                                 0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125 };

    enum Src { S_None, S_L1, S_L2, S_L3, S_L4, S_EnvAmp, S_EnvF, S_EnvM, S_Vel, S_Note, S_Wheel, S_Touch, S_Rand, NSRC };
    enum Dst { D_None, D_Pitch, D_O1P, D_O2P, D_O3P, D_PW, D_O1L, D_O2L, D_O3L, D_Sub, D_Noise, D_Uni, D_FM,
               D_C1, D_R1, D_C2, D_R2, D_FMix, D_Amp, D_Pan, D_L1R, D_L2R, D_L3R, D_L4R,
               D_Drive, D_Crush, D_Chorus, D_Delay, D_Reverb, NDST };

    String lid (int i, const char* s) { return "lfo" + String (i + 1) + s; }
    String oid (int i, const char* s) { return "o" + String (i + 1) + s; }
    String mid (int i, const char* s) { return "m" + String (i + 1) + s; }

    float waveSample (int wave, double phase, float duty, float& noiseHold, double& noisePhase, double freq, double sr)
    {
        switch (wave)
        {
            case 1: return phase < duty ? 1.0f : -1.0f;
            case 2: return phase < 0.5 ? 1.0f : -1.0f;
            case 3: return 4.0f * std::abs ((float) phase - 0.5f) - 1.0f;
            case 4: return 2.0f * (float) phase - 1.0f;
            case 5: return (float) std::sin (phase * juce::MathConstants<double>::twoPi);
            case 6:
                noisePhase += freq * 8.0 / sr;
                if (noisePhase >= 1.0) { noisePhase -= std::floor (noisePhase); noiseHold = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f; }
                return noiseHold;
            case 7: { float s = 4.0f * std::abs ((float) phase - 0.5f) - 1.0f; return std::round (s * 8.0f) / 8.0f; }
            default: return 0.0f;
        }
    }
}

const juce::StringArray& TelefaxBleepProcessor::sourceNames()
{
    static const juce::StringArray s { "None", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Amp env", "Filter env", "Mod env",
                                       "Velocity", "Note", "Mod wheel", "Aftertouch", "Random" };
    return s;
}

const juce::StringArray& TelefaxBleepProcessor::destNames()
{
    static const juce::StringArray d { "None", "Pitch", "Osc 1 pitch", "Osc 2 pitch", "Osc 3 pitch", "Pulse width",
                                       "Osc 1 level", "Osc 2 level", "Osc 3 level", "Sub level", "Noise level", "Unison detune", "FM amount",
                                       "Cutoff 1", "Reso 1", "Cutoff 2", "Reso 2", "Filter mix", "Volume", "Pan",
                                       "LFO 1 rate", "LFO 2 rate", "LFO 3 rate", "LFO 4 rate",
                                       "Drive", "Crush", "Chorus mix", "Delay mix", "Reverb mix" };
    return d;
}

TelefaxBleepProcessor::TelefaxBleepProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int b = 0; b < numBanks; ++b) demoPattern (b);
}

int TelefaxBleepProcessor::editBank() const
{
    return juce::jlimit (0, numBanks - 1, (int) apvts.getRawParameterValue ("bank")->load());
}

//============================================================================== patterns
void TelefaxBleepProcessor::clearPattern()
{
    const int b = editBank();
    for (int s = 0; s < maxSteps; ++s)
    { stepNote[b][s].store (12); stepGate[b][s].store (false); stepTie[b][s].store (false); stepAccent[b][s].store (false); }
}

void TelefaxBleepProcessor::demoPattern (int b)
{
    static const int demos[numBanks][16] = {
        { 0, 12, 7, 12, 3, 12, 7, 15, 0, 12, 7, 12, 5, 10, 7, 19 },
        { 0, 0, 12, 0, 3, 0, 15, 0, 5, 5, 17, 5, 7, 7, 19, 10 },
        { 12, 15, 19, 24, 19, 15, 12, 7, 10, 14, 17, 22, 17, 14, 10, 5 },
        { 0, 7, 0, 10, 0, 7, 12, 10, 0, 7, 0, 10, 3, 5, 7, 12 } };
    for (int s = 0; s < maxSteps; ++s)
    {
        stepNote[b][s].store (demos[b][s % 16]);
        stepGate[b][s].store (b == 3 ? (s % 4 != 3) : true);
        stepTie[b][s].store (false);
        stepAccent[b][s].store (s % 4 == 0);
    }
}

void TelefaxBleepProcessor::randomPattern()
{
    const int b = editBank();
    const int scale[] = { 0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24 };
    auto& r = juce::Random::getSystemRandom();
    for (int s = 0; s < maxSteps; ++s)
    {
        stepNote[b][s].store (scale[r.nextInt (11)]);
        stepGate[b][s].store (s == 0 || r.nextFloat() < 0.7f);
        stepTie[b][s].store (r.nextFloat() < 0.12f);
        stepAccent[b][s].store (r.nextFloat() < 0.25f);
    }
}

void TelefaxBleepProcessor::shiftPattern (int dir)
{
    const int b = editBank();
    const int len = juce::jlimit (1, maxSteps, (int) apvts.getRawParameterValue ("seqSteps")->load());
    int n[maxSteps]; bool g[maxSteps], t[maxSteps], a[maxSteps];
    for (int s = 0; s < len; ++s) { n[s] = stepNote[b][s]; g[s] = stepGate[b][s]; t[s] = stepTie[b][s]; a[s] = stepAccent[b][s]; }
    for (int s = 0; s < len; ++s)
    {
        const int src = ((s - dir) % len + len) % len;
        stepNote[b][s].store (n[src]); stepGate[b][s].store (g[src]); stepTie[b][s].store (t[src]); stepAccent[b][s].store (a[src]);
    }
}

void TelefaxBleepProcessor::transposePattern (int semis)
{
    const int b = editBank();
    for (int s = 0; s < maxSteps; ++s)
        stepNote[b][s].store (juce::jlimit (0, gridNotes - 1, stepNote[b][s].load() + semis));
}

void TelefaxBleepProcessor::copyToNextBank()
{
    const int b = editBank(), d = (b + 1) % numBanks;
    for (int s = 0; s < maxSteps; ++s)
    {
        stepNote[d][s].store (stepNote[b][s].load()); stepGate[d][s].store (stepGate[b][s].load());
        stepTie[d][s].store (stepTie[b][s].load());   stepAccent[d][s].store (stepAccent[b][s].load());
    }
}

//============================================================================== parameters
juce::AudioProcessorValueTreeState::ParameterLayout TelefaxBleepProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto f = [&l] (const String& id, const String& name, float lo, float hi, float def, float skew = 1.0f)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.0f, skew), def)); };
    auto c = [&l] (const String& id, const String& name, const StringArray& items, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto i = [&l] (const String& id, const String& name, int lo, int hi, int def)
    { l.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };
    auto b = [&l] (const String& id, const String& name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    // oscillators
    for (int o = 0; o < 3; ++o)
    {
        const String n = "Osc " + String (o + 1) + " ";
        c (oid (o, "wave"), n + "Wave", oscWaves, o == 0 ? 1 : 0);
        i (oid (o, "oct"), n + "Octave", -3, 3, 0);
        i (oid (o, "semi"), n + "Semitones", -12, 12, o == 1 ? 7 : 0);
        f (oid (o, "fine"), n + "Fine", -100.0f, 100.0f, 0.0f);
        f (oid (o, "level"), n + "Level", 0.0f, 1.0f, o == 0 ? 0.8f : 0.5f);
        f (oid (o, "pw"), n + "Pulse Width", 0.03f, 0.5f, 0.25f);
        f (oid (o, "pan"), n + "Pan", -1.0f, 1.0f, 0.0f);
        b (oid (o, "rphase"), n + "Random Phase", false);
    }
    f ("sub", "Sub Level", 0.0f, 1.0f, 0.0f);
    c ("subWave", "Sub Wave", StringArray { "Square", "Sine", "Triangle" }, 0);
    f ("noise", "Noise Level", 0.0f, 1.0f, 0.0f);
    c ("noiseCol", "Noise Colour", StringArray { "White", "Chip", "Dark" }, 0);
    f ("ring", "Ring Mod 1x2", 0.0f, 1.0f, 0.0f);
    f ("fm", "FM 3 > 1", 0.0f, 1.0f, 0.0f);
    b ("sync", "Sync 2 > 1", false);
    i ("unison", "Unison Voices", 1, maxUnison, 1);
    f ("uniDetune", "Unison Detune", 0.0f, 50.0f, 12.0f);
    f ("uniSpread", "Unison Spread", 0.0f, 1.0f, 0.6f);
    // voicing
    f ("glide", "Glide", 0.0f, 1.0f, 0.0f, 0.4f);
    b ("mono", "Mono", false);
    b ("legato", "Legato", false);
    i ("voices", "Voices", 1, numVoices, numVoices);
    i ("bendRange", "Bend Range", 0, 24, 2);
    f ("velSens", "Velocity Amount", 0.0f, 1.0f, 0.7f);
    f ("tune", "Master Tune", -100.0f, 100.0f, 0.0f);
    // filters
    for (int k = 0; k < 2; ++k)
    {
        const String p = k == 0 ? "f1" : "f2", n = "Filter " + String (k + 1) + " ";
        c (p + "type", n + "Type", filterTypes, k == 0 ? 2 : 0);
        f (p + "cut", n + "Cutoff", 30.0f, 18000.0f, k == 0 ? 18000.0f : 1200.0f, 0.25f);
        f (p + "res", n + "Resonance", 0.0f, 0.97f, 0.1f);
        f (p + "drive", n + "Drive", 1.0f, 10.0f, 1.0f, 0.5f);
        f (p + "env", n + "Env Amount", -1.0f, 1.0f, 0.0f);
        f (p + "key", n + "Key Track", 0.0f, 1.0f, 0.0f);
        f (p + "vel", n + "Velocity", 0.0f, 1.0f, 0.0f);
    }
    c ("fRoute", "Filter Routing", StringArray { "Serial", "Parallel" }, 0);
    f ("fMix", "Filter Mix", 0.0f, 1.0f, 1.0f);
    // envelopes
    const char* envIds[] = { "amp", "fenv", "menv" };
    const char* envNames[] = { "Amp", "Filter Env", "Mod Env" };
    for (int e = 0; e < 3; ++e)
    {
        const String p = envIds[e], n = String (envNames[e]) + " ";
        f (p + "A", n + "Attack", 0.001f, 4.0f, e == 0 ? 0.002f : 0.01f, 0.3f);
        f (p + "D", n + "Decay", 0.005f, 4.0f, e == 0 ? 0.2f : 0.3f, 0.3f);
        f (p + "S", n + "Sustain", 0.0f, 1.0f, e == 0 ? 0.7f : 0.0f);
        f (p + "R", n + "Release", 0.005f, 6.0f, 0.15f, 0.3f);
    }
    // lfos
    for (int k = 0; k < numLfos; ++k)
    {
        const String n = "LFO " + String (k + 1) + " ";
        c (lid (k, "wave"), n + "Wave", lfoWaves, 0);
        b (lid (k, "sync"), n + "Tempo Sync", k >= 2);
        f (lid (k, "rate"), n + "Rate", 0.02f, 40.0f, k == 0 ? 5.0f : 1.0f, 0.3f);
        c (lid (k, "div"), n + "Sync Rate", syncDivs, 9);
        c (lid (k, "trig"), n + "Trigger", StringArray { "Free", "Note", "One shot" }, 0);
        f (lid (k, "phase"), n + "Phase", 0.0f, 1.0f, 0.0f);
        f (lid (k, "fade"), n + "Fade In", 0.0f, 5.0f, 0.0f, 0.5f);
        f (lid (k, "smooth"), n + "Smooth", 0.0f, 1.0f, 0.0f);
        b (lid (k, "uni"), n + "Unipolar", false);
        c (lid (k, "destA"), n + "Target A", destNames(), k == 0 ? (int) D_Pitch : 0);
        f (lid (k, "amtA"), n + "Amount A", -1.0f, 1.0f, 0.0f);
        c (lid (k, "destB"), n + "Target B", destNames(), 0);
        f (lid (k, "amtB"), n + "Amount B", -1.0f, 1.0f, 0.0f);
    }
    // mod matrix
    for (int m = 0; m < numSlots; ++m)
    {
        const String n = "Mod " + String (m + 1) + " ";
        c (mid (m, "src"), n + "Source", sourceNames(), 0);
        c (mid (m, "dst"), n + "Target", destNames(), 0);
        f (mid (m, "amt"), n + "Amount", -1.0f, 1.0f, 0.0f);
    }
    // fx
    c ("distType", "Distortion Type", StringArray { "Soft", "Hard", "Fold", "Tube", "Telly" }, 0);
    f ("distAmt", "Distortion", 0.0f, 1.0f, 0.0f);
    f ("distMix", "Distortion Mix", 0.0f, 1.0f, 1.0f);
    i ("bits", "Bit Depth", 2, 16, 16);
    f ("rate", "Sample Crush", 1.0f, 32.0f, 1.0f, 0.5f);
    f ("lowCut", "Low Cut", 10.0f, 2000.0f, 10.0f, 0.3f);
    f ("highCut", "High Cut", 500.0f, 20000.0f, 20000.0f, 0.3f);
    f ("chRate", "Chorus Rate", 0.05f, 8.0f, 0.8f, 0.5f);
    f ("chDepth", "Chorus Depth", 0.0f, 1.0f, 0.3f);
    f ("chMix", "Chorus Mix", 0.0f, 1.0f, 0.0f);
    f ("phRate", "Phaser Rate", 0.05f, 8.0f, 0.5f, 0.5f);
    f ("phDepth", "Phaser Depth", 0.0f, 1.0f, 0.5f);
    f ("phFb", "Phaser Feedback", -0.95f, 0.95f, 0.4f);
    f ("phMix", "Phaser Mix", 0.0f, 1.0f, 0.0f);
    c ("dlyTime", "Delay Time", syncDivs, 10);
    f ("dlyFb", "Delay Feedback", 0.0f, 0.95f, 0.35f);
    f ("dlyMix", "Delay Mix", 0.0f, 1.0f, 0.0f);
    f ("dlyTone", "Delay Tone", 0.0f, 1.0f, 0.7f);
    b ("dlyPing", "Ping Pong", true);
    f ("rvSize", "Reverb Size", 0.0f, 1.0f, 0.5f);
    f ("rvDamp", "Reverb Damping", 0.0f, 1.0f, 0.5f);
    f ("rvWidth", "Reverb Width", 0.0f, 1.0f, 1.0f);
    f ("rvMix", "Reverb Mix", 0.0f, 1.0f, 0.0f);
    f ("width", "Stereo Width", 0.0f, 2.0f, 1.0f);
    f ("pan", "Master Pan", -1.0f, 1.0f, 0.0f);
    f ("volume", "Volume", 0.0f, 1.0f, 0.6f);
    // arp
    b ("arp", "Arp", false);
    c ("arpMode", "Arp Mode", StringArray { "Up", "Down", "Up down", "Random", "As played", "Chord" }, 0);
    b ("arpSync", "Arp Sync", true);
    f ("arpRate", "Arp Speed (Hz)", 1.0f, 40.0f, 8.0f, 0.5f);
    c ("arpDiv", "Arp Rate", syncDivs, 12);
    i ("octaves", "Arp Octaves", 1, 4, 1);
    f ("arpGate", "Arp Gate", 0.05f, 1.0f, 0.6f);
    // sequencer
    b ("seq", "Sequencer", true);
    i ("seqSteps", "Steps", 1, maxSteps, 16);
    c ("seqRes", "Step Length", StringArray { "1/4", "1/8", "1/16", "1/32", "1/8 trip", "1/16 trip" }, 2);
    f ("seqGate", "Gate Length", 0.05f, 1.0f, 0.5f);
    c ("seqOct", "Octave", StringArray { "Oct 1", "Oct 2", "Oct 3", "Oct 4", "Oct 5" }, 1);
    c ("seqDir", "Direction", StringArray { "Forward", "Backward", "Ping pong", "Random" }, 0);
    f ("swing", "Swing", 0.0f, 0.6f, 0.0f);
    i ("transpose", "Transpose", -12, 12, 0);
    f ("accent", "Accent Amount", 0.0f, 1.0f, 0.35f);
    f ("chance", "Step Chance", 0.0f, 1.0f, 1.0f);
    c ("bank", "Pattern", StringArray { "A", "B", "C", "D" }, 0);
    return l;
}

//============================================================================== presets
juce::StringArray TelefaxBleepProcessor::presetNames()
{
    return { "Init", "Ceefax Lead", "Page 888 Bass", "Fastext Arp", "Teletext Pad", "Noise Hats", "Broken Telly",
             "Night Service", "Supersaw Bulletin", "Wobble Desk", "Sub Station", "Breaking News Pluck", "Test Card Drone", "Red Button FM" };
}

void TelefaxBleepProcessor::applyPreset (int index)
{
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = rp->getParameterID();
            if (id != "seq" && id != "bank" && id != "seqSteps")
                rp->setValueNotifyingHost (rp->getDefaultValue());
        }

    switch (index)
    {
        case 1: set ("o1wave", 1); set ("o1pw", 0.125f); set ("o2wave", 3); set ("o2semi", 0); set ("o2fine", 12); set ("o2level", 0.4f);
                set ("lfo1destA", D_Pitch); set ("lfo1amtA", 0.015f); set ("lfo1fade", 0.4f); set ("dlyMix", 0.25f);
                set ("glide", 0.05f); set ("mono", 1); set ("legato", 1); break;
        case 2: set ("o1wave", 4); set ("o2wave", 2); set ("o2semi", 0); set ("o2oct", -1); set ("o2level", 0.6f); set ("sub", 0.5f);
                set ("f1cut", 700.0f); set ("f1res", 0.6f); set ("f1env", 0.6f); set ("fenvD", 0.2f);
                set ("ampD", 0.25f); set ("ampS", 0.4f); set ("f1drive", 3.0f); set ("seqOct", 0); set ("mono", 1); break;
        case 3: set ("o1pw", 0.25f); set ("seqRes", 3); set ("seqGate", 0.35f); set ("dlyMix", 0.35f); set ("dlyTime", 9);
                set ("dlyFb", 0.45f); set ("bits", 8); set ("seqOct", 2); break;
        case 4: set ("o1wave", 4); set ("o2wave", 4); set ("o2semi", 0); set ("o2fine", 18); set ("o2level", 0.8f); set ("unison", 3);
                set ("ampA", 0.6f); set ("ampR", 2.0f); set ("ampS", 0.9f); set ("f1cut", 2500.0f);
                set ("lfo2destA", D_C1); set ("lfo2amtA", 0.3f); set ("lfo2rate", 0.2f); set ("chMix", 0.4f);
                set ("rvMix", 0.4f); set ("rvSize", 0.85f); set ("seqRes", 1); set ("seqGate", 1.0f); break;
        case 5: set ("o1wave", 0); set ("noise", 1.0f); set ("noiseCol", 1); set ("f1type", 3); set ("f1cut", 6000.0f); set ("f1res", 0.3f);
                set ("ampD", 0.05f); set ("ampS", 0.0f); set ("ampR", 0.04f); set ("seqGate", 0.2f); set ("seqOct", 4); break;
        case 6: set ("o1pw", 0.4f); set ("bits", 4); set ("rate", 8.0f); set ("lfo1wave", 5); set ("lfo1destA", D_PW); set ("lfo1amtA", 0.7f);
                set ("lfo1rate", 8.0f); set ("distType", 4); set ("distAmt", 0.5f); break;
        case 7: set ("o1wave", 5); set ("o2wave", 3); set ("o2semi", 7); set ("o2level", 0.3f); set ("ampA", 0.08f); set ("ampR", 0.8f);
                set ("f1cut", 3000.0f); set ("dlyMix", 0.5f); set ("dlyTime", 6); set ("dlyFb", 0.55f); set ("swing", 0.25f);
                set ("rvMix", 0.3f); break;
        case 8: set ("o1wave", 4); set ("o2wave", 4); set ("o2semi", 0); set ("o2level", 0.7f); set ("unison", 4); set ("uniDetune", 25.0f);
                set ("uniSpread", 1.0f); set ("f1cut", 6000.0f); set ("chMix", 0.3f); set ("rvMix", 0.25f); set ("width", 1.4f); break;
        case 9: set ("o1wave", 4); set ("sub", 0.6f); set ("f1cut", 300.0f); set ("f1res", 0.75f); set ("lfo1sync", 1); set ("lfo1div", 9);
                set ("lfo1destA", D_C1); set ("lfo1amtA", 0.7f); set ("lfo1trig", 1); set ("distAmt", 0.3f);
                set ("seqOct", 0); set ("mono", 1); break;
        case 10: set ("o1wave", 5); set ("o1oct", -1); set ("sub", 0.8f); set ("subWave", 1); set ("ampS", 1.0f); set ("seqOct", 0);
                 set ("seqGate", 0.9f); set ("distAmt", 0.15f); break;
        case 11: set ("o1wave", 2); set ("o2wave", 3); set ("o2oct", 1); set ("f1cut", 400.0f); set ("f1env", 0.8f); set ("fenvD", 0.12f);
                 set ("ampD", 0.3f); set ("ampS", 0.0f); set ("ampR", 0.3f); set ("dlyMix", 0.3f); set ("rvMix", 0.2f); break;
        case 12: set ("o1wave", 4); set ("o2wave", 1); set ("o2fine", -8); set ("o3wave", 5); set ("o3oct", -1); set ("ampA", 2.0f);
                 set ("ampS", 1.0f); set ("ampR", 4.0f); set ("lfo1wave", 6); set ("lfo1rate", 0.1f); set ("lfo1destA", D_C1);
                 set ("lfo1amtA", 0.5f); set ("lfo2destA", D_PW); set ("lfo2amtA", 0.4f); set ("lfo2rate", 0.3f);
                 set ("rvMix", 0.6f); set ("rvSize", 0.95f); set ("seqRes", 0); set ("seqGate", 1.0f); break;
        case 13: set ("o1wave", 5); set ("o3wave", 5); set ("o3oct", 1); set ("o3level", 0.0f); set ("fm", 0.6f);
                 set ("m1src", S_EnvM); set ("m1dst", D_FM); set ("m1amt", 0.5f); set ("menvD", 0.4f);
                 set ("ampD", 0.6f); set ("ampS", 0.2f); set ("dlyMix", 0.2f); break;
        default: break;
    }
}

void TelefaxBleepProcessor::randomPatch()
{
    auto& r = juce::Random::getSystemRandom();
    auto set = [this] (const juce::String& id, float v01)
    { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (v01); };
    for (int o = 0; o < 3; ++o)
    {
        set (oid (o, "wave"), r.nextFloat());
        set (oid (o, "level"), 0.3f + 0.7f * r.nextFloat());
        set (oid (o, "pw"), r.nextFloat());
        set (oid (o, "fine"), 0.4f + 0.2f * r.nextFloat());
    }
    set ("o1wave", (1.0f + r.nextInt (7)) / 7.0f);
    set ("f1type", (1.0f + r.nextInt (7)) / 7.0f);
    set ("f1cut", 0.3f + 0.7f * r.nextFloat());
    set ("f1res", r.nextFloat() * 0.8f);
    set ("f1env", r.nextFloat());
    for (int k = 0; k < numLfos; ++k)
    {
        set (lid (k, "wave"), r.nextFloat());
        set (lid (k, "rate"), r.nextFloat() * 0.6f);
        set (lid (k, "amtA"), 0.5f + (r.nextFloat() - 0.5f) * 0.3f);
    }
    set ("dlyMix", r.nextFloat() * 0.4f);
    set ("rvMix", r.nextFloat() * 0.4f);
}

//============================================================================== voices
void TelefaxBleepProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto& v : voices) v = Voice();
    for (auto& l : lfos) l = Lfo();
    heldNotes.clear(); playedOrder.clear();
    arpNote = -1; arpSamplesLeft = 0.0; arpIndex = -1;
    lastStepIdx = -1; lastPlayedStep = -1; seqNote = -1; seqGateOpen = false;
    currentStep.store (-1);
    delayL.assign ((size_t) (sr * 12.0) + 1, 0.0f);
    delayR.assign ((size_t) (sr * 12.0) + 1, 0.0f);
    delayWrite = 0;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, samplesPerBlock), 2 };
    chorus.prepare (spec); chorus.reset();
    phaser.prepare (spec); phaser.reset();
    reverb.setSampleRate (sr); reverb.reset();
    work.setSize (2, juce::jmax (1, samplesPerBlock));
}

bool TelefaxBleepProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void TelefaxBleepProcessor::noteOn (int note, float vel, bool mono, bool legato, int maxVoices)
{
    samplesSinceNote = 0.0;
    for (int k = 0; k < numLfos; ++k)
    {
        const int trig = (int) apvts.getRawParameterValue (lid (k, "trig"))->load();
        if (trig > 0) lfos[k].phase = apvts.getRawParameterValue (lid (k, "phase"))->load();
    }

    Voice* target = nullptr;
    maxVoices = juce::jlimit (1, numVoices, maxVoices);
    if (mono) target = &voices[0];
    else
    {
        for (int i = 0; i < maxVoices; ++i) if (voices[i].note == note && voices[i].active()) { target = &voices[i]; break; }
        if (target == nullptr) for (int i = 0; i < maxVoices; ++i) if (! voices[i].active()) { target = &voices[i]; break; }
        if (target == nullptr)
        {
            target = &voices[0];
            for (int i = 0; i < maxVoices; ++i) if (voices[i].age < target->age) target = &voices[i];
        }
    }
    const bool wasSounding = target->active();
    const bool wasGated = target->gate;
    const bool slide = mono && wasSounding;
    if (! slide) target->pitch = note;
    if (! wasSounding)
    {
        auto& r = juce::Random::getSystemRandom();
        for (int o = 0; o < 3; ++o)
        {
            const bool rp = apvts.getRawParameterValue (oid (o, "rphase"))->load() > 0.5f;
            for (int u = 0; u < maxUnison; ++u) target->phase[o][u] = rp ? r.nextDouble() : 0.0;
        }
        for (int c = 0; c < 2; ++c) for (int s = 0; s < 2; ++s) { target->f1[c][s].reset(); target->f2[c][s].reset(); }
    }
    target->note = note;
    target->velocity = vel;
    target->rand = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
    target->gate = true;
    target->age = ++ageCounter;
    if (! (legato && slide && wasGated))
        for (auto& e : target->env) e.on();
}

void TelefaxBleepProcessor::noteOff (int note)
{
    for (auto& v : voices)
        if (v.note == note && v.gate) { v.gate = false; for (auto& e : v.env) e.off(); }
}

//============================================================================== audio
void TelefaxBleepProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (work.getNumSamples() < numSamples) work.setSize (2, numSamples, false, false, true);
    work.clear();

    auto P = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    auto coef = [this] (float seconds) { return 1.0f - std::exp (-1.0f / (float) (juce::jmax (0.0005f, seconds) * sr)); };

    // --- read everything once per block
    int oWave[3], oOct[3], oSemi[3]; float oFine[3], oLevel[3], oPw[3], oPan[3];
    for (int o = 0; o < 3; ++o)
    {
        oWave[o] = (int) P (oid (o, "wave")); oOct[o] = (int) P (oid (o, "oct")); oSemi[o] = (int) P (oid (o, "semi"));
        oFine[o] = P (oid (o, "fine")); oLevel[o] = P (oid (o, "level")); oPw[o] = P (oid (o, "pw")); oPan[o] = P (oid (o, "pan"));
    }
    const float subLvl = P ("sub"), noiseLvl = P ("noise"), ringLvl = P ("ring"), fmAmt = P ("fm");
    const int subWave = (int) P ("subWave"), noiseCol = (int) P ("noiseCol");
    const bool hardSync = P ("sync") > 0.5f;
    const int unison = juce::jlimit (1, maxUnison, (int) P ("unison"));
    const float uniDetune = P ("uniDetune"), uniSpread = P ("uniSpread");
    const float glide = P ("glide");
    const float glideCoef = glide <= 0.0005f ? 1.0f : coef (glide);
    const bool mono = P ("mono") > 0.5f, legato = P ("legato") > 0.5f;
    const int maxVoices = (int) P ("voices");
    const float bendRange = P ("bendRange"), velSens = P ("velSens"), tune = P ("tune") / 100.0f;

    int fType[2]; float fCut[2], fRes[2], fDrive[2], fEnv[2], fKey[2], fVel[2];
    for (int k = 0; k < 2; ++k)
    {
        const juce::String p = k == 0 ? "f1" : "f2";
        fType[k] = (int) P (p + "type"); fCut[k] = P (p + "cut"); fRes[k] = P (p + "res"); fDrive[k] = P (p + "drive");
        fEnv[k] = P (p + "env"); fKey[k] = P (p + "key"); fVel[k] = P (p + "vel");
    }
    const bool parallel = (int) P ("fRoute") == 1;
    const float fMixBase = P ("fMix");

    float eA[3], eD[3], eS[3], eR[3];
    const char* envIds[] = { "amp", "fenv", "menv" };
    for (int e = 0; e < 3; ++e)
    {
        const juce::String p = envIds[e];
        eA[e] = coef (P (p + "A")); eD[e] = coef (P (p + "D")); eS[e] = P (p + "S"); eR[e] = coef (P (p + "R"));
    }

    int lWave[numLfos], lTrig[numLfos], lDiv[numLfos], lDestA[numLfos], lDestB[numLfos];
    bool lSync[numLfos], lUni[numLfos];
    float lRate[numLfos], lPhase[numLfos], lFade[numLfos], lSmooth[numLfos], lAmtA[numLfos], lAmtB[numLfos];
    for (int k = 0; k < numLfos; ++k)
    {
        lWave[k] = (int) P (lid (k, "wave")); lSync[k] = P (lid (k, "sync")) > 0.5f; lRate[k] = P (lid (k, "rate"));
        lDiv[k] = juce::jlimit (0, syncDivs.size() - 1, (int) P (lid (k, "div"))); lTrig[k] = (int) P (lid (k, "trig"));
        lPhase[k] = P (lid (k, "phase")); lFade[k] = P (lid (k, "fade")); lSmooth[k] = P (lid (k, "smooth"));
        lUni[k] = P (lid (k, "uni")) > 0.5f;
        lDestA[k] = (int) P (lid (k, "destA")); lAmtA[k] = P (lid (k, "amtA"));
        lDestB[k] = (int) P (lid (k, "destB")); lAmtB[k] = P (lid (k, "amtB"));
    }
    int mSrc[numSlots], mDst[numSlots]; float mAmt[numSlots]; int numActiveSlots = 0;
    for (int m = 0; m < numSlots; ++m)
    {
        const int s = (int) P (mid (m, "src")), d = (int) P (mid (m, "dst")); const float a = P (mid (m, "amt"));
        if (s != S_None && d != D_None && a != 0.0f) { mSrc[numActiveSlots] = s; mDst[numActiveSlots] = d; mAmt[numActiveSlots] = a; ++numActiveSlots; }
    }

    const int distType = (int) P ("distType");
    const float distAmt = P ("distAmt"), distMix = P ("distMix");
    const int bits = (int) P ("bits");
    const float crush = P ("rate");
    const float lowCut = P ("lowCut"), highCut = P ("highCut");
    const float dlyFb = P ("dlyFb"), dlyMix = P ("dlyMix"), dlyTone = P ("dlyTone");
    const bool dlyPing = P ("dlyPing") > 0.5f;
    const double dlyBeats = syncBeats[juce::jlimit (0, syncDivs.size() - 1, (int) P ("dlyTime"))];
    const float width = P ("width"), masterPan = P ("pan"), volume = P ("volume");

    const bool arpOn = P ("arp") > 0.5f, arpSync = P ("arpSync") > 0.5f;
    const int arpMode = (int) P ("arpMode"), octaves = (int) P ("octaves");
    const float arpRate = P ("arpRate"), arpGate = P ("arpGate");
    const double arpBeats = syncBeats[juce::jlimit (0, syncDivs.size() - 1, (int) P ("arpDiv"))];

    const bool seqOn      = P ("seq") > 0.5f;
    const int seqLen      = juce::jlimit (1, maxSteps, (int) P ("seqSteps"));
    const int resIdx      = juce::jlimit (0, 5, (int) P ("seqRes"));
    const float gateLen   = P ("seqGate");
    const int baseNote    = 36 + 12 * (int) P ("seqOct") + (int) P ("transpose");
    const int dir         = (int) P ("seqDir");
    const double swing    = P ("swing");
    const float accentAmt = P ("accent"), chance = P ("chance");
    const int bank        = editBank();
    const double stepsPerBeatTable[] = { 1.0, 2.0, 4.0, 8.0, 3.0, 6.0 };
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
    const int dlySamples = juce::jlimit (1, (int) delayL.size() - 1, (int) (dlyBeats * 60.0 / bpm * sr));
    const double arpStep = arpSync ? arpBeats * 60.0 / bpm * sr : sr / arpRate;

    const float levels = std::pow (2.0f, (float) bits - 1.0f);
    const float lcCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * lowCut / (float) sr);
    const float hcCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * highCut / (float) sr);
    const float toneCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * (300.0f + dlyTone * 15000.0f) / (float) sr);

    float gDst[NDST] {};   // global destinations (from LFOs / wheel / aftertouch)
    float lastGlobal[NDST] {};

    auto* wl = work.getWritePointer (0);
    auto* wr = work.getWritePointer (1);

    auto startNote = [&] (int n, float vel) { noteOn (n, 1.0f - velSens + velSens * vel, mono, legato, maxVoices); };

    auto it = midi.cbegin();
    for (int i = 0; i < numSamples; ++i)
    {
        // ---------- midi
        while (it != midi.cend() && (*it).samplePosition <= i)
        {
            const auto m = (*it).getMessage();
            if (m.isNoteOn())
            {
                const int n = m.getNoteNumber();
                if (std::find (heldNotes.begin(), heldNotes.end(), n) == heldNotes.end())
                {
                    heldNotes.push_back (n); std::sort (heldNotes.begin(), heldNotes.end());
                    playedOrder.push_back (n);
                }
                arpVelocity = m.getFloatVelocity();
                if (! arpOn) startNote (n, m.getFloatVelocity());
            }
            else if (m.isNoteOff())
            {
                const int n = m.getNoteNumber();
                heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), n), heldNotes.end());
                playedOrder.erase (std::remove (playedOrder.begin(), playedOrder.end(), n), playedOrder.end());
                if (! arpOn) noteOff (n);
            }
            else if (m.isPitchWheel()) bend = (m.getPitchWheelValue() - 8192) / 8192.0f;
            else if (m.isController() && m.getControllerNumber() == 1) modWheel = m.getControllerValue() / 127.0f;
            else if (m.isChannelPressure()) aftertouch = m.getChannelPressureValue() / 127.0f;
            else if (m.isAftertouch()) aftertouch = m.getAfterTouchValue() / 127.0f;
            else if (m.isAllNotesOff() || m.isAllSoundOff())
            {
                heldNotes.clear(); playedOrder.clear();
                for (auto& v : voices) if (v.gate) { v.gate = false; for (auto& e : v.env) e.off(); }
            }
            ++it;
        }

        const double ppqNow = ppqStart + i * ppqPerSample;

        // ---------- sequencer
        if (runSeq)
        {
            const double rawPos = ppqNow * stepsPerBeat;
            if (rawPos >= 0.0)
            {
                const long long pair = (long long) std::floor (rawPos / 2.0);
                const double within = rawPos - 2.0 * (double) pair;
                long long idx; double frac;
                if (within < 1.0 + swing) { idx = pair * 2;     frac = within / (1.0 + swing); }
                else                      { idx = pair * 2 + 1; frac = (within - 1.0 - swing) / (1.0 - swing); }

                if (idx != lastStepIdx)
                {
                    int step = 0;
                    if (dir == 1)      step = seqLen - 1 - (int) (idx % seqLen);
                    else if (dir == 2) { const int period = juce::jmax (1, 2 * seqLen - 2); const int p = (int) (idx % period); step = p < seqLen ? p : period - p; }
                    else if (dir == 3) step = juce::Random::getSystemRandom().nextInt (seqLen);
                    else               step = (int) (idx % seqLen);

                    const bool tied = lastPlayedStep >= 0 && stepTie[bank][lastPlayedStep].load() && seqNote >= 0;
                    lastStepIdx = idx; lastPlayedStep = step;
                    currentStep.store (step);
                    const bool plays = stepGate[bank][step].load() && (tied || chance >= 1.0f || juce::Random::getSystemRandom().nextFloat() < chance);
                    if (plays)
                    {
                        const int n = juce::jlimit (0, 127, baseNote + stepNote[bank][step].load());
                        const float vel = stepAccent[bank][step].load() ? 1.0f : 1.0f - accentAmt;
                        if (! (tied && n == seqNote))
                        {
                            if (seqNote >= 0 && ! (tied && mono)) noteOff (seqNote);
                            seqNote = n;
                            startNote (n, vel);
                        }
                        seqGateOpen = true;
                    }
                    else
                    {
                        if (seqNote >= 0) { noteOff (seqNote); seqNote = -1; }
                        seqGateOpen = false;
                    }
                }
                if (seqGateOpen && lastPlayedStep >= 0 && ! stepTie[bank][lastPlayedStep].load() && frac >= gateLen && seqNote >= 0)
                { noteOff (seqNote); seqNote = -1; seqGateOpen = false; }
            }
        }
        else if (seqNote >= 0 || lastStepIdx >= 0)
        {
            if (seqNote >= 0) noteOff (seqNote);
            seqNote = -1; seqGateOpen = false; lastStepIdx = -1; lastPlayedStep = -1;
            currentStep.store (-1);
        }

        // ---------- arp
        if (arpOn)
        {
            if (heldNotes.empty())
            {
                if (arpNote >= 0) { noteOff (arpNote); arpNote = -1; }
                arpSamplesLeft = 0.0; arpIndex = -1;
            }
            else
            {
                arpSamplesLeft -= 1.0; arpGateLeft -= 1.0;
                if (arpGateLeft <= 0.0 && arpNote >= 0 && arpMode != 5) { noteOff (arpNote); arpNote = -1; }
                if (arpSamplesLeft <= 0.0)
                {
                    if (arpNote >= 0) noteOff (arpNote);
                    if (arpMode == 5) for (int n : heldNotes) noteOff (n);
                    const auto& src = (arpMode == 4 && ! playedOrder.empty()) ? playedOrder : heldNotes;
                    const int count = juce::jmax (1, (int) src.size() * octaves);
                    int pos = 0;
                    switch (arpMode)
                    {
                        case 1: arpIndex = (arpIndex - 1 + count) % count; if (arpIndex < 0) arpIndex = count - 1; pos = arpIndex; break;
                        case 2:
                            if (count <= 1) { arpIndex = 0; }
                            else { arpIndex += arpDirUp; if (arpIndex >= count) { arpIndex = count - 2; arpDirUp = -1; } else if (arpIndex < 0) { arpIndex = 1; arpDirUp = 1; } }
                            pos = arpIndex; break;
                        case 3: arpIndex = juce::Random::getSystemRandom().nextInt (count); pos = arpIndex; break;
                        default: arpIndex = (arpIndex + 1) % juce::jmax (1, count); pos = arpIndex; break;
                    }
                    pos = juce::jlimit (0, juce::jmax (0, count - 1), pos);
                    if (arpMode == 5)
                    {
                        const int oct = (arpIndex = (arpIndex + 1) % octaves);
                        for (int n : heldNotes) startNote (juce::jlimit (0, 127, n + 12 * oct), arpVelocity);
                        arpNote = -1;
                    }
                    else
                    {
                        const int n = src[(size_t) (pos % (int) src.size())] + 12 * (pos / (int) src.size());
                        arpNote = juce::jlimit (0, 127, n);
                        startNote (arpNote, arpVelocity);
                    }
                    arpSamplesLeft += arpStep;
                    arpGateLeft = arpStep * arpGate;
                }
            }
        }

        // ---------- lfos (global)
        float srcVals[NSRC] {};
        samplesSinceNote += 1.0;
        for (int k = 0; k < numLfos; ++k)
        {
            auto& L = lfos[k];
            const double prev = L.phase;
            const float rateMul = std::pow (2.0f, lastGlobal[D_L1R + k] * 3.0f);
            if (lSync[k] && playing && lTrig[k] == 0)
            {
                const double x = ppqNow / syncBeats[lDiv[k]] + lPhase[k];
                L.phase = x - std::floor (x);
            }
            else
            {
                const double hz = lSync[k] ? (bpm / 60.0) / syncBeats[lDiv[k]] : (double) lRate[k];
                L.phase += hz * rateMul / sr;
                if (lTrig[k] == 2 && L.phase >= 1.0) L.phase = 0.9999;
                if (L.phase >= 1.0) L.phase -= std::floor (L.phase);
            }
            const bool wrapped = L.phase < prev;
            float v = 0.0f;
            const double ph = L.phase;
            switch (lWave[k])
            {
                case 0: v = (float) std::sin (ph * juce::MathConstants<double>::twoPi); break;
                case 1: v = 4.0f * std::abs ((float) ph - 0.5f) - 1.0f; v = -v; break;
                case 2: v = 2.0f * (float) ph - 1.0f; break;
                case 3: v = 1.0f - 2.0f * (float) ph; break;
                case 4: v = ph < 0.5 ? 1.0f : -1.0f; break;
                case 5: if (wrapped) L.hold = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f; v = L.hold; break;
                case 6: if (wrapped) { L.from = L.to; L.to = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f; }
                        { const float t = (float) ph; const float sm = t * t * (3.0f - 2.0f * t); v = L.from + (L.to - L.from) * sm; } break;
                default: { float s = 4.0f * std::abs ((float) ph - 0.5f) - 1.0f; v = std::round (-s * 4.0f) / 4.0f; } break;
            }
            if (lUni[k]) v = 0.5f * (v + 1.0f);
            if (lFade[k] > 0.0f) v *= (float) juce::jmin (1.0, samplesSinceNote / (lFade[k] * sr));
            if (lSmooth[k] > 0.0f)
            {
                const float sc = 1.0f - std::exp (-1.0f / (float) (lSmooth[k] * lSmooth[k] * 0.2f * sr + 1.0f));
                L.smoothed += (v - L.smoothed) * sc; v = L.smoothed;
            }
            else L.smoothed = v;
            L.value = v;
            srcVals[S_L1 + k] = v;
        }
        srcVals[S_Wheel] = modWheel;
        srcVals[S_Touch] = aftertouch;

        // global destination sums
        std::fill (gDst, gDst + NDST, 0.0f);
        for (int k = 0; k < numLfos; ++k)
        {
            gDst[lDestA[k]] += srcVals[S_L1 + k] * lAmtA[k];
            gDst[lDestB[k]] += srcVals[S_L1 + k] * lAmtB[k];
        }
        for (int m = 0; m < numActiveSlots; ++m)
            if (mSrc[m] <= S_L4 || mSrc[m] == S_Wheel || mSrc[m] == S_Touch)
                gDst[mDst[m]] += srcVals[mSrc[m]] * mAmt[m];
        gDst[D_None] = 0.0f;
        std::copy (gDst, gDst + NDST, lastGlobal);

        // ---------- voices
        float outL = 0.0f, outR = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active()) continue;
            const float envAmp = v.env[0].tick (eA[0], eD[0], eS[0], eR[0]);
            const float envF   = v.env[1].tick (eA[1], eD[1], eS[1], eR[1]);
            const float envM   = v.env[2].tick (eA[2], eD[2], eS[2], eR[2]);
            if (! v.active()) { v.note = -1; continue; }

            float d[NDST];
            std::copy (gDst, gDst + NDST, d);
            if (numActiveSlots > 0)
            {
                float vs[NSRC];
                std::copy (srcVals, srcVals + NSRC, vs);
                vs[S_EnvAmp] = envAmp; vs[S_EnvF] = envF; vs[S_EnvM] = envM; vs[S_Vel] = v.velocity;
                vs[S_Note] = (v.note - 60) / 60.0f; vs[S_Rand] = v.rand;
                for (int m = 0; m < numActiveSlots; ++m)
                    if (! (mSrc[m] <= S_L4 || mSrc[m] == S_Wheel || mSrc[m] == S_Touch))
                        d[mDst[m]] += vs[mSrc[m]] * mAmt[m];
            }

            v.pitch += ((double) v.note - v.pitch) * glideCoef;
            const double basePitch = v.pitch + bend * bendRange + tune + d[D_Pitch] * 12.0f;
            const float pwMod = d[D_PW] * 0.45f;
            const float fmNow = juce::jlimit (0.0f, 2.0f, fmAmt + d[D_FM]);
            const float detNow = juce::jmax (0.0f, uniDetune + d[D_Uni] * 50.0f);

            float sL = 0.0f, sR = 0.0f;
            float oscOut[3] = {};
            bool o1Wrapped = false;
            // render osc 3 first so it can FM osc 1
            const int order[3] = { 2, 0, 1 };
            for (int oi = 0; oi < 3; ++oi)
            {
                const int o = order[oi];
                if (oWave[o] == 0) continue;
                const float lvl = juce::jlimit (0.0f, 1.0f, oLevel[o] + d[D_O1L + o]);
                if (lvl <= 0.0f && ! (o == 2 && fmNow > 0.0f)) continue;
                const double p = basePitch + oOct[o] * 12 + oSemi[o] + oFine[o] / 100.0 + d[D_O1P + o] * 12.0f;
                const float duty = juce::jlimit (0.03f, 0.5f, oPw[o] + pwMod);
                float acc = 0.0f, accL = 0.0f, accR = 0.0f;
                for (int u = 0; u < unison; ++u)
                {
                    const float spread = unison == 1 ? 0.0f : ((float) u / (float) (unison - 1)) * 2.0f - 1.0f;
                    double freq = 440.0 * std::pow (2.0, (p + spread * detNow / 100.0 - 69.0) / 12.0);
                    if (o == 0 && fmNow > 0.0f) freq *= (1.0 + fmNow * 2.0 * v.lastOsc3);
                    double& ph = v.phase[o][u];
                    ph += freq / sr;
                    if (ph >= 1.0) { ph -= std::floor (ph); if (o == 0 && u == 0) o1Wrapped = true; }
                    if (ph < 0.0) ph += 1.0;
                    if (o == 1 && hardSync && o1Wrapped) ph = 0.0;
                    const float s = waveSample (oWave[o], ph, duty, v.noiseHold[o], v.noisePhase[o], freq, sr);
                    acc += s;
                    const float pan = juce::jlimit (-1.0f, 1.0f, oPan[o] + spread * uniSpread);
                    accL += s * (1.0f - juce::jmax (0.0f, pan)); accR += s * (1.0f + juce::jmin (0.0f, pan));
                }
                const float norm = 1.0f / std::sqrt ((float) unison);
                oscOut[o] = acc * norm;
                if (o == 2) v.lastOsc3 = oscOut[2];
                sL += accL * norm * lvl; sR += accR * norm * lvl;
            }
            if (ringLvl > 0.0f) { const float rm = oscOut[0] * oscOut[1] * ringLvl; sL += rm; sR += rm; }

            const float subNow = juce::jlimit (0.0f, 1.0f, subLvl + d[D_Sub]);
            if (subNow > 0.0f)
            {
                const double sf = 440.0 * std::pow (2.0, (basePitch + oOct[0] * 12 - 12.0 - 69.0) / 12.0);
                v.subPhase += sf / sr; if (v.subPhase >= 1.0) v.subPhase -= std::floor (v.subPhase);
                const float sb = subWave == 0 ? (v.subPhase < 0.5 ? 1.0f : -1.0f)
                               : subWave == 1 ? (float) std::sin (v.subPhase * juce::MathConstants<double>::twoPi)
                               : 4.0f * std::abs ((float) v.subPhase - 0.5f) - 1.0f;
                sL += sb * subNow; sR += sb * subNow;
            }
            const float noiseNow = juce::jlimit (0.0f, 1.0f, noiseLvl + d[D_Noise]);
            if (noiseNow > 0.0f)
            {
                float n = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f;
                if (noiseCol == 1) { v.noisePhase[0] += 0.08; if (v.noisePhase[0] >= 1.0) { v.noisePhase[0] -= 1.0; v.noiseHold[0] = n; } n = v.noiseHold[0]; }
                else if (noiseCol == 2) { v.noiseHold[1] += (n - v.noiseHold[1]) * 0.05f; n = v.noiseHold[1] * 3.0f; }
                sL += n * noiseNow; sR += n * noiseNow;
            }

            // filters
            float in[2] = { sL, sR }, outF[2] = { sL, sR };
            const float fMixNow = juce::jlimit (0.0f, 1.0f, fMixBase + d[D_FMix]);
            float f1Out[2] = { sL, sR };
            for (int k = 0; k < 2; ++k)
            {
                if (fType[k] == 0) continue;
                const float cutMod = (k == 0 ? d[D_C1] : d[D_C2]) * 5.0f + fEnv[k] * 6.0f * envF
                                   + fKey[k] * (v.note - 60) / 12.0f + fVel[k] * 3.0f * (v.velocity - 1.0f);
                const float cutoff = juce::jlimit (30.0f, (float) (sr * 0.45), fCut[k] * std::pow (2.0f, cutMod));
                const float res = juce::jlimit (0.0f, 0.98f, fRes[k] + (k == 0 ? d[D_R1] : d[D_R2]));
                const float g = std::tan (juce::MathConstants<float>::pi * cutoff / (float) sr);
                const float kk = 2.0f - 2.0f * res;
                for (int c = 0; c < 2; ++c)
                {
                    const float x = (k == 1 && ! parallel) ? f1Out[c] : in[c];
                    auto& st = k == 0 ? v.f1[c] : v.f2[c];
                    float lp, bp, hp, y = x;
                    st[0].tick (x, g, kk, lp, bp, hp);
                    switch (fType[k])
                    {
                        case 1: y = lp; break;
                        case 2: { float lp2, bp2, hp2; st[1].tick (lp, g, kk, lp2, bp2, hp2); y = lp2; } break;
                        case 3: y = hp; break;
                        case 4: { float lp2, bp2, hp2; st[1].tick (hp, g, kk, lp2, bp2, hp2); y = hp2; } break;
                        case 5: y = bp * kk; break;
                        case 6: y = lp + hp; break;
                        case 7: y = x + bp * (1.0f - kk) * 2.0f; break;
                        default: break;
                    }
                    if (fDrive[k] > 1.001f) y = std::tanh (y * fDrive[k]) / std::tanh (fDrive[k]);
                    if (k == 0) f1Out[c] = y;
                    else
                        outF[c] = parallel ? f1Out[c] * (1.0f - fMixNow) + y * fMixNow
                                           : f1Out[c] * (1.0f - fMixNow) + y * fMixNow;
                }
            }
            if (fType[1] == 0) { outF[0] = f1Out[0]; outF[1] = f1Out[1]; }

            const float amp = envAmp * v.velocity * juce::jlimit (0.0f, 2.0f, 1.0f + d[D_Amp]);
            const float pan = juce::jlimit (-1.0f, 1.0f, d[D_Pan]);
            outL += outF[0] * amp * (1.0f - juce::jmax (0.0f, pan));
            outR += outF[1] * amp * (1.0f + juce::jmin (0.0f, pan));
        }
        wl[i] = outL * 0.25f;
        wr[i] = outR * 0.25f;
    }

    for (int k = 0; k < numLfos; ++k) lfoView[k].store (lfos[k].value);

    // ---------- fx rack (per sample part)
    const float driveNow = juce::jlimit (0.0f, 1.0f, distAmt + lastGlobal[D_Drive]);
    const float crushNow = juce::jlimit (1.0f, 64.0f, crush * std::pow (2.0f, lastGlobal[D_Crush] * 3.0f));
    for (int i = 0; i < numSamples; ++i)
    {
        float ch[2] = { wl[i], wr[i] };
        for (int c = 0; c < 2; ++c)
        {
            float x = ch[c];
            if (driveNow > 0.0f)
            {
                const float g = 1.0f + driveNow * 20.0f;
                float y = x * g;
                switch (distType)
                {
                    case 0: y = std::tanh (y); break;
                    case 1: y = juce::jlimit (-1.0f, 1.0f, y); break;
                    case 2: y = std::sin (y); break;
                    case 3: y = y >= 0.0f ? 1.0f - std::exp (-y) : -0.6f * (1.0f - std::exp (y / 0.6f)); break;
                    default: y = std::round (std::tanh (y) * 6.0f) / 6.0f; break;
                }
                x = x * (1.0f - distMix) + y * distMix / std::sqrt (g) * 1.5f;
            }
            ch[c] = x;
        }
        crushCounter += 1.0;
        if (crushCounter >= crushNow) { crushCounter -= crushNow; holdL = ch[0]; holdR = ch[1]; }
        if (crushNow > 1.0f) { ch[0] = holdL; ch[1] = holdR; }
        if (bits < 16) for (auto& x : ch) x = std::round (x * levels) / levels;
        // low / high cut
        lcL += (ch[0] - lcL) * lcCoef; lcR += (ch[1] - lcR) * lcCoef;
        if (lowCut > 11.0f) { ch[0] -= lcL; ch[1] -= lcR; }
        hcL += (ch[0] - hcL) * hcCoef; hcR += (ch[1] - hcR) * hcCoef;
        if (highCut < 19900.0f) { ch[0] = hcL; ch[1] = hcR; }
        wl[i] = ch[0]; wr[i] = ch[1];
    }

    // chorus and phaser (block)
    juce::dsp::AudioBlock<float> block (work.getArrayOfWritePointers(), 2, (size_t) numSamples);
    const float chMixNow = juce::jlimit (0.0f, 1.0f, P ("chMix") + lastGlobal[D_Chorus]);
    if (chMixNow > 0.0f)
    {
        chorus.setRate (P ("chRate")); chorus.setDepth (P ("chDepth")); chorus.setCentreDelay (8.0f);
        chorus.setFeedback (0.1f); chorus.setMix (chMixNow);
        chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
    }
    if (P ("phMix") > 0.0f)
    {
        phaser.setRate (P ("phRate")); phaser.setDepth (P ("phDepth")); phaser.setFeedback (P ("phFb"));
        phaser.setCentreFrequency (900.0f); phaser.setMix (P ("phMix"));
        phaser.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    // delay
    const float dlyMixNow = juce::jlimit (0.0f, 1.0f, dlyMix + lastGlobal[D_Delay]);
    if (! delayL.empty())
    {
        const int size = (int) delayL.size();
        for (int i = 0; i < numSamples; ++i)
        {
            const int r = (delayWrite - dlySamples + size) % size;
            const float dl = delayL[(size_t) r], dr = delayR[(size_t) r];
            dlyToneL += (dl - dlyToneL) * toneCoef; dlyToneR += (dr - dlyToneR) * toneCoef;
            if (dlyPing)
            {
                delayL[(size_t) delayWrite] = 0.5f * (wl[i] + wr[i]) + dlyToneR * dlyFb;
                delayR[(size_t) delayWrite] = dlyToneL * dlyFb;
            }
            else
            {
                delayL[(size_t) delayWrite] = wl[i] + dlyToneL * dlyFb;
                delayR[(size_t) delayWrite] = wr[i] + dlyToneR * dlyFb;
            }
            delayWrite = (delayWrite + 1) % size;
            wl[i] += dl * dlyMixNow; wr[i] += dr * dlyMixNow;
        }
    }

    // reverb
    const float rvMixNow = juce::jlimit (0.0f, 1.0f, P ("rvMix") + lastGlobal[D_Reverb]);
    if (rvMixNow > 0.0f)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = P ("rvSize"); rp.damping = P ("rvDamp"); rp.width = P ("rvWidth");
        rp.wetLevel = rvMixNow * 0.6f; rp.dryLevel = 1.0f - rvMixNow * 0.5f; rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
        reverb.processStereo (wl, wr, numSamples);
    }

    // width, pan, volume, output
    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < numSamples; ++i)
    {
        const float m = 0.5f * (wl[i] + wr[i]), s = 0.5f * (wl[i] - wr[i]) * width;
        float l = (m + s) * (1.0f - juce::jmax (0.0f, masterPan));
        float r = (m - s) * (1.0f + juce::jmin (0.0f, masterPan));
        l = std::tanh (l * 1.2f) * volume; r = std::tanh (r * 1.2f) * volume;
        if (right != nullptr) { left[i] = l; right[i] = r; }
        else left[i] = 0.5f * (l + r);
    }
    if (! hasHost) internalPpq += numSamples * ppqPerSample;
}

//============================================================================== state
void TelefaxBleepProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (int b = 0; b < numBanks; ++b)
    {
        juce::String pat;
        for (int s = 0; s < maxSteps; ++s)
            pat << stepNote[b][s].load() << "," << (stepGate[b][s].load() ? 1 : 0) << "," << (stepTie[b][s].load() ? 1 : 0)
                << "," << (stepAccent[b][s].load() ? 1 : 0) << ";";
        state.setProperty (b == 0 ? juce::Identifier ("pattern") : juce::Identifier ("pattern" + juce::String (b)), pat, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TelefaxBleepProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            for (int b = 0; b < numBanks; ++b)
            {
                const auto pat = apvts.state.getProperty (b == 0 ? juce::Identifier ("pattern") : juce::Identifier ("pattern" + juce::String (b))).toString();
                if (pat.isEmpty()) continue;
                auto steps = juce::StringArray::fromTokens (pat, ";", "");
                for (int s = 0; s < maxSteps && s < steps.size(); ++s)
                {
                    auto f = juce::StringArray::fromTokens (steps[s], ",", "");
                    if (f.size() < 3) continue;
                    stepNote[b][s].store (juce::jlimit (0, gridNotes - 1, f[0].getIntValue()));
                    stepGate[b][s].store (f[1].getIntValue() != 0);
                    stepTie[b][s].store (f[2].getIntValue() != 0);
                    stepAccent[b][s].store (f.size() > 3 && f[3].getIntValue() != 0);
                }
            }
        }
}

juce::AudioProcessorEditor* TelefaxBleepProcessor::createEditor() { return new TelefaxBleepEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TelefaxBleepProcessor(); }
