#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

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
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    struct Voice
    {
        int note = -1;
        float velocity = 0.0f;
        double phase = 0.0;
        float env = 0.0f;
        bool gate = false;
        uint64_t age = 0;
    };
    static constexpr int numVoices = 8;
    Voice voices[numVoices];
    uint64_t ageCounter = 0;

    // arp
    std::vector<int> heldNotes;
    int arpIndex = 0;
    double arpSamplesLeft = 0.0;
    int arpNote = -1;
    float arpVelocity = 0.8f;

    // crusher
    float holdL = 0.0f, holdR = 0.0f;
    double crushCounter = 0.0;

    double sr = 44100.0;

    void noteOn (int note, float vel);
    void noteOff (int note);
    float renderVoice (Voice& v, float duty, float attackCoef, float releaseCoef, int wave);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TelefaxBleepProcessor)
};
