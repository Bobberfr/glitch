#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>

class GlitchProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kNumFx = 6;          // 0 stutter, 1 reverse, 2 granular, 3 pitch, 4 degrade, 5 modulation
    static constexpr int kWaveSize = 256;
    static constexpr int kHist = 1 << 18;     // history length per effect (about 6 s at 44.1 kHz)

    GlitchProcessor();
    ~GlitchProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GLITCH"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    static juce::StringArray getPresetNames();
    void applyPreset (int index);
    void randomize (juce::uint32 seed);

    // read by the editor (written by the audio thread)
    std::array<std::atomic<float>, kWaveSize> waveform;
    std::atomic<int> waveIndex { 0 };
    std::array<std::atomic<float>, kNumFx> activity;
    std::atomic<float> outLevel { 0.0f };
    std::atomic<float> bpmNow { 0.0f };
    std::atomic<float> beatPos { 0.0f };

private:
    struct Cfg
    {
        float sr = 44100.0f;
        bool  freeze = false;
        int   stutterSlice = 4410;
        float stutterGate = 0.7f;
        int   revLen = 4410;
        float revMix = 0.5f;
        float grainSize = 3500.0f, grainDensity = 20.0f, grainSemis = 0.0f;
        float grainRand = 0.0f, grainPos = 0.3f, grainTex = 0.3f;
        float pitchSize = 2646.0f, pitchDensity = 40.0f, pitchSemis = 0.0f;
        float pitchRand = 0.0f, pitchMove = 0.0f;
        float bits = 24.0f, rateRed = 0.0f, noise = 0.0f, lofi = 0.0f, dist = 0.0f;
        float trem = 0.0f, chop = 0.0f, pan = 0.0f;
        float lfo = 0.0f, sq = 1.0f, lfoPan = 0.0f;
    };

    struct Grain
    {
        double pos = 0.0, rate = 1.0;
        int age = 0, len = 1;
        bool on = false;
    };

    struct Stage
    {
        std::vector<float> h[2];
        int w = 0, p = 0, capStart = 0, holdCount = 0;
        float amt = 0.0f, gateG = 1.0f, spawnAcc = 0.0f, pmPhase = 0.0f;
        float heldL = 0.0f, heldR = 0.0f, lpL = 0.0f, lpR = 0.0f, smoothK = 0.01f;
        juce::uint32 seed = 0x1234567u;
        Grain grains[32];

        void prepare (double sr);
        void process (float& l, float& r, const Cfg& c, float target, int id);
        void grainEngine (float& gl, float& gr, const Cfg& c, float size, float density,
                          float semis, float rnd, float pos, float tex);
        float rand01();
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setParam (const char* id, float value);

    Cfg cfg;
    Stage stages[kNumFx];
    double sampleRate = 44100.0;
    double lfoPhase = 0.0;
    float peakAcc = 0.0f;
    int peakCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlitchProcessor)
};
