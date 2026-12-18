#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

// Telefax Bleep v0.4
// 3 oscillators + sub + noise with unison, sync, FM and ring mod,
// 2 filters, 3 envelopes, 4 LFOs (free or tempo synced, each with two
// direct targets), a 16-slot mod matrix, an FX rack, arpeggiator and a
// Matrix-style step sequencer with 4 pattern banks.
class TelefaxBleepProcessor : public juce::AudioProcessor
{
public:
    TelefaxBleepProcessor();
    ~TelefaxBleepProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Telefax Bleep"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // sequencer pattern data (shared with the editor)
    static constexpr int maxSteps = 32;
    static constexpr int numBanks = 4;
    static constexpr int gridNotes = 25;
    std::atomic<int>  stepNote[numBanks][maxSteps];
    std::atomic<bool> stepGate[numBanks][maxSteps];
    std::atomic<bool> stepTie[numBanks][maxSteps];
    std::atomic<bool> stepAccent[numBanks][maxSteps];
    std::atomic<int>  currentStep { -1 };
    std::atomic<float> lfoView[4] {};   // live LFO values for the editor's meters
    int  editBank() const;
    void clearPattern();
    void randomPattern();
    void demoPattern (int bank);
    void shiftPattern (int dir);
    void transposePattern (int semis);
    void copyToNextBank();

    static juce::StringArray presetNames();
    void applyPreset (int index);
    void randomPatch();

    static constexpr int numLfos = 4;
    static constexpr int numSlots = 16;
    static const juce::StringArray& sourceNames();
    static const juce::StringArray& destNames();

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    struct Env
    {
        int stage = 0; float level = 0.0f;
        void on()  { stage = 1; }
        void off() { if (stage != 0) stage = 4; }
        float tick (float a, float d, float s, float r)
        {
            switch (stage)
            {
                case 1: level += (1.02f - level) * a; if (level >= 1.0f) { level = 1.0f; stage = 2; } break;
                case 2: level += (s - level) * d; if (std::abs (level - s) < 0.0005f) { level = s; stage = 3; } break;
                case 3: level = s; break;
                case 4: level -= level * r; if (level < 0.00005f) { level = 0.0f; stage = 0; } break;
                default: break;
            }
            return level;
        }
    };
    struct SVF
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        void reset() { ic1 = ic2 = 0.0f; }
        void tick (float x, float g, float k, float& lp, float& bp, float& hp)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
    };
    static constexpr int maxUnison = 4;
    struct Voice
    {
        int note = -1; float velocity = 0.0f; float rand = 0.0f;
        double pitch = 60.0;
        double phase[3][maxUnison] {};
        double subPhase = 0.0;
        float noiseHold[3] {}; double noisePhase[3] {};
        float lastOsc3 = 0.0f;
        bool gate = false; uint64_t age = 0;
        Env env[3];
        SVF f1[2][2], f2[2][2]; // [channel][stage]
        bool active() const { return env[0].stage != 0; }
    };
    static constexpr int numVoices = 8;
    Voice voices[numVoices];
    uint64_t ageCounter = 0;

    struct Lfo { double phase = 0.0; float value = 0.0f, smoothed = 0.0f, hold = 0.0f, from = 0.0f, to = 0.0f; };
    Lfo lfos[numLfos];
    double samplesSinceNote = 1e9;

    float modWheel = 0.0f, aftertouch = 0.0f, bend = 0.0f;

    // arp
    std::vector<int> heldNotes, playedOrder;
    int arpIndex = -1, arpDirUp = 1;
    double arpSamplesLeft = 0.0, arpGateLeft = 0.0;
    int arpNote = -1;
    float arpVelocity = 0.8f;

    // fx
    float holdL = 0.0f, holdR = 0.0f; double crushCounter = 0.0;
    float lcL = 0.0f, lcR = 0.0f, hcL = 0.0f, hcR = 0.0f;
    std::vector<float> delayL, delayR; int delayWrite = 0; float dlyToneL = 0.0f, dlyToneR = 0.0f;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Phaser<float> phaser;
    juce::Reverb reverb;
    juce::AudioBuffer<float> work;

    double sr = 44100.0;

    // sequencer playback
    double internalPpq = 0.0;
    long long lastStepIdx = -1;
    int lastPlayedStep = -1, seqNote = -1;
    bool seqGateOpen = false;

    void noteOn (int note, float vel, bool mono, bool legato, int maxVoices);
    void noteOff (int note);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TelefaxBleepProcessor)
};
