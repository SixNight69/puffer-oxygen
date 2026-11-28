#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

// 河豚製氧機 PUFFER OXYGEN — vocal air.
//   氣泡 MID AIR  : dynamic presence (≈2–6 kHz) — band lift + gentle harmonic exciter
//   氧氣 HIGH AIR : dynamic air (≈9–20 kHz)     — shelf-like lift + top-octave exciter
//   Both are "dynamic": quiet parts (breaths, tails) get more air than loud parts.
//   唇齒聲消除 DE-ESS (switch): on "s / sh / ts" the added air backs off and the sibilant band
//                              of the voice itself is pulled down (up to ~ -6 dB).
//   空靈 ETHER    : a faint, very short airy halo made only from the highs.
class PufferProcessor : public juce::AudioProcessor
{
public:
    PufferProcessor();
    ~PufferProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // live values for the GUI
    std::atomic<float> inputLevel { 0.0f };
    std::atomic<float> sibilance  { 0.0f };   // 0..1, how hard the guard is working (fish squints)

private:
    using SVF = juce::dsp::StateVariableTPTFilter<float>;

    struct Short
    {
        std::vector<float> buf; int mask = 0, w = 0;
        void prepare (int n) { const int s = juce::nextPowerOfTwo (n + 2); buf.assign ((size_t) s, 0.0f); mask = s - 1; w = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        float read (int d) const noexcept { return buf[(size_t) ((w - d) & mask)]; }
        void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
    };

    std::atomic<float>* pMid = nullptr;
    std::atomic<float>* pHigh = nullptr;
    std::atomic<float>* pEther = nullptr;
    std::atomic<float>* pDeess = nullptr;

    double sr = 44100.0;

    // per channel
    SVF midBand, midExcPre, midExcPost, highShelf, highExcPre, highExcPost, sibBand, etherIn;
    juce::dsp::IIR::Filter<float> airShelf[2];
    float envMid[2] {}, envHigh[2] {};
    float sibEnv = 0.0f, fullEnv = 0.0f, guard = 0.0f;
    float envAtt = 0.9f, envRel = 0.99f, sibAtt = 0.9f, sibRel = 0.99f;

    juce::SmoothedValue<float> midSmooth, highSmooth, etherSmooth;

    // ether: 2 diffusers + 4-line tiny FDN per channel
    Short etherDiff[2][2];
    Short etherLines[4];
    float etherDamp[4] {};
    int   etherLen[4] {}, etherDiffLen[2] {};
    float etherG = 0.8f, etherDampA = 0.5f;

    float levelEnv = 0.0f;
    int   silentBlocks = 1000;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PufferProcessor)
};
