#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr float etherMs[4]     = { 7.3f, 11.9f, 17.1f, 23.3f };
    constexpr float etherDiffMs[2] = { 1.7f, 4.1f };
    constexpr float etherDecay     = 0.9f;     // seconds
    constexpr float etherLevel     = 0.45f;

    inline float harmonics (float u, float even) noexcept
    {
        // only the "new" part of a soft saturation: even (u^2) + odd (-u^3) harmonics, no fundamental
        u = jlimit (-1.5f, 1.5f, u);
        return even * u * u - (u * u * u) / 6.75f;
    }
    inline float dbOf (float g) noexcept { return 8.68588964f * std::log (g + 1.0e-9f); }
}

PufferProcessor::PufferProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PufferState", createLayout())
{
    pMid   = apvts.getRawParameterValue ("mid");
    pHigh  = apvts.getRawParameterValue ("high");
    pEther = apvts.getRawParameterValue ("ether");
    pDeess = apvts.getRawParameterValue ("deess");
}

AudioProcessorValueTreeState::ParameterLayout PufferProcessor::createLayout()
{
    auto pct = [] (float v, int) { return String (roundToInt (v)) + "%"; };
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mid", 1 }, "Bubbles (Mid Air)",
                                                  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "high", 1 }, "Oxygen (High Air)",
                                                  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "ether", 1 }, "Ether", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Link", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "deess", 1 }, "De-Ess", true));
    return l;
}

bool PufferProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void PufferProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    dsp::ProcessSpec spec { sampleRate, (uint32) samplesPerBlock, 2 };
    const float nyq = (float) (sampleRate * 0.45);

    auto setup = [&] (SVF& f, dsp::StateVariableTPTFilterType t, float hz, float res)
    {
        f.prepare (spec); f.setType (t); f.setCutoffFrequency (jmin (hz, nyq)); f.setResonance (res); f.reset();
    };
    using T = dsp::StateVariableTPTFilterType;
    setup (midBand,     T::bandpass,  4000.0f, 0.42f);   // wide presence band (~2-6 kHz)
    setup (midExcPre,   T::highpass,  1500.0f, 0.707f);
    setup (midExcPost,  T::highpass,  2500.0f, 0.707f);
    setup (highShelf,   T::highpass,  8500.0f, 0.707f);
    setup (highExcPre,  T::highpass,  4000.0f, 0.707f);
    setup (highExcPost, T::highpass, 10000.0f, 0.707f);
    setup (sibBand,     T::bandpass,  6500.0f, 1.0f);
    setup (etherIn,     T::highpass,  5500.0f, 0.707f);

    auto shelfCoefs = dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, jmin (8000.0f, nyq), 0.707f,
                                                                     Decibels::decibelsToGain (12.0f));
    for (auto& f : airShelf) { f.coefficients = shelfCoefs; f.reset(); }
    envMid[0] = envMid[1] = envHigh[0] = envHigh[1] = 0.0f;
    envAtt = (float) std::exp (-1.0 / (0.002 * sr));
    envRel = (float) std::exp (-1.0 / (0.060 * sr));
    sibAtt = (float) std::exp (-1.0 / (0.001 * sr));
    sibRel = (float) std::exp (-1.0 / (0.080 * sr));
    sibEnv = fullEnv = guard = 0.0f;

    midSmooth.reset (sr, 0.05);   midSmooth.setCurrentAndTargetValue (pMid->load() / 100.0f);
    highSmooth.reset (sr, 0.05);  highSmooth.setCurrentAndTargetValue (pHigh->load() / 100.0f);
    etherSmooth.reset (sr, 0.08); etherSmooth.setCurrentAndTargetValue (pEther->load() > 0.5f ? 1.0f : 0.0f);

    for (int k = 0; k < 2; ++k)
    {
        etherDiffLen[k] = jmax (1, (int) (etherDiffMs[k] * 0.001 * sr));
        for (auto& ch : etherDiff) ch[k].prepare (etherDiffLen[k] + 2);
    }
    for (int i = 0; i < 4; ++i)
    {
        etherLen[i] = (int) (etherMs[i] * 0.001 * sr);
        etherLines[i].prepare (etherLen[i] + 2);
        etherDamp[i] = 0.0f;
    }
    etherG = std::pow (10.0f, -3.0f * (float) etherLen[2] / (etherDecay * (float) sr));
    etherDampA = (float) (1.0 - std::exp (-MathConstants<double>::twoPi * 12000.0 / sr));
    levelEnv = 0.0f;
    silentBlocks = 1000;
}

void PufferProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    const int n = buffer.getNumSamples();
    const int numCh = jmin (numIn, 2);
    if (numCh == 0 || n == 0) return;
    const bool stereo = numCh > 1;

    midSmooth.setTargetValue (pMid->load() / 100.0f);
    highSmooth.setTargetValue (pHigh->load() / 100.0f);
    etherSmooth.setTargetValue (pEther->load() > 0.5f ? 1.0f : 0.0f);

    float inPeak = buffer.getMagnitude (0, 0, n);
    if (stereo) inPeak = jmax (inPeak, buffer.getMagnitude (1, 0, n));
    levelEnv = jmax (inPeak, levelEnv * 0.7f);
    inputLevel.store (levelEnv);

    // idle: nothing to add -> untouched pass-through
    const bool nothingOn = pDeess->load() <= 0.5f && midSmooth.getTargetValue() <= 0.0f && highSmooth.getTargetValue() <= 0.0f
                           && etherSmooth.getTargetValue() <= 0.0f
                           && ! midSmooth.isSmoothing() && ! highSmooth.isSmoothing() && ! etherSmooth.isSmoothing();
    if (nothingOn && silentBlocks > 4)
    {
        sibilance.store (0.0f);
        return;
    }

    float* L = buffer.getWritePointer (0);
    float* R = stereo ? buffer.getWritePointer (1) : nullptr;
    float etherPeak = 0.0f;
    const bool deessOn = pDeess->load() > 0.5f;

    for (int s = 0; s < n; ++s)
    {
        const float midAmt   = midSmooth.getNextValue();
        const float highAmt  = highSmooth.getNextValue();
        const float etherAmt = etherSmooth.getNextValue();

        const float xl = L[s];
        const float xr = stereo ? R[s] : xl;

        // --- sibilance guard (linked across channels) ---
        const float sibL = sibBand.processSample (0, xl);
        const float sibR = stereo ? sibBand.processSample (1, xr) : sibL;
        const float sl = std::abs (sibL), srr = std::abs (sibR);
        const float sib = jmax (sl, srr), full = jmax (std::abs (xl), std::abs (xr));
        sibEnv  = sib  + (sib  > sibEnv  ? sibAtt : sibRel) * (sibEnv  - sib);
        fullEnv = full + (full > fullEnv ? sibAtt : sibRel) * (fullEnv - full);
        const float ratio = sibEnv / (fullEnv + 1.0e-6f);
        const float gTarget = jlimit (0.0f, 1.0f, (ratio - 0.30f) / 0.35f)
                            * jlimit (0.0f, 1.0f, (dbOf (sibEnv) + 50.0f) / 20.0f);
        guard = gTarget + (gTarget > guard ? sibAtt : sibRel) * (guard - gTarget);
        const float g = deessOn ? guard : 0.0f;
        const float reduce = 1.0f - 0.85f * g;
        const float sibCut = 0.5f * g;            // up to ~ -6 dB in the 5-9 kHz band of the voice itself

        float out[2] = { xl, xr };
        float eIn[2];
        for (int c = 0; c < (stereo ? 2 : 1); ++c)
        {
            const float x = out[c];

            // 氣泡 MID AIR: presence band + harmonics, more on quiet parts
            const float mb = midBand.processSample (c, x);
            envMid[c] = std::abs (mb) + (std::abs (mb) > envMid[c] ? envAtt : envRel) * (envMid[c] - std::abs (mb));
            const float dynM = 1.0f / (1.0f + 3.0f * envMid[c]);
            const float mh = midExcPost.processSample (c, harmonics (2.0f * midExcPre.processSample (c, x), 0.15f));
            const float midAdd = (4.0f * mb + 3.4f * mh) * dynM * midAmt;

            // 氧氣 HIGH AIR: top lift + top-octave harmonics, more on breaths and tails
            const float hs = highShelf.processSample (c, x);
            envHigh[c] = std::abs (hs) + (std::abs (hs) > envHigh[c] ? envAtt : envRel) * (envHigh[c] - std::abs (hs));
            const float dynH = 1.0f / (1.0f + 5.0f * envHigh[c]);
            const float hh = highExcPost.processSample (c, harmonics (3.0f * highExcPre.processSample (c, x), 0.2f));
            // minimum-phase high shelf (+12 dB at full) blended in: lifts the top without scooping the mids
            const float shelf = airShelf[c].processSample (x);
            const float highAdd = ((shelf - x) + 3.2f * hh) * dynH * highAmt;

            out[c] = x + (midAdd + highAdd) * reduce - sibCut * (c == 0 ? sibL : sibR);
            eIn[c] = etherIn.processSample (c, x) * reduce;
        }
        if (! stereo) eIn[1] = eIn[0];

        // 空靈 ETHER: tiny bright halo from the highs only
        float eOutL = 0.0f, eOutR = 0.0f;
        if (etherAmt > 1.0e-4f || silentBlocks <= 4)
        {
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 2; ++k)
                {
                    auto& d = etherDiff[c][k];
                    const float dv = d.read (etherDiffLen[k]);
                    const float v = eIn[c] * etherAmt + 0.6f * dv;
                    d.push (v);
                    eIn[c] = dv - 0.6f * v;
                }
            float y[4];
            for (int i = 0; i < 4; ++i)
            {
                const float v = etherLines[i].read (etherLen[i]);
                etherDamp[i] += etherDampA * (v - etherDamp[i]);
                y[i] = etherDamp[i];
            }
            const float h0 = 0.5f * (y[0] + y[1] + y[2] + y[3]);
            const float h1 = 0.5f * (y[0] - y[1] + y[2] - y[3]);
            const float h2 = 0.5f * (y[0] + y[1] - y[2] - y[3]);
            const float h3 = 0.5f * (y[0] - y[1] - y[2] + y[3]);
            etherLines[0].push (h0 * etherG + eIn[0]);
            etherLines[1].push (h1 * etherG + eIn[1]);
            etherLines[2].push (h2 * etherG + eIn[0]);
            etherLines[3].push (h3 * etherG - eIn[1]);
            eOutL = (y[0] + 0.6f * y[2]) * etherLevel;
            eOutR = (y[1] + 0.6f * y[3]) * etherLevel;
            etherPeak = jmax (etherPeak, std::abs (eOutL), std::abs (eOutR));
        }

        L[s] = out[0] + eOutL;
        if (stereo) R[s] = out[1] + eOutR;
    }

    for (auto* f : { &midBand, &midExcPre, &midExcPost, &highShelf, &highExcPre, &highExcPost, &sibBand, &etherIn })
        f->snapToZero();
    for (auto& f : airShelf) f.snapToZero();

    sibilance.store (deessOn ? guard : 0.0f);
    silentBlocks = (etherPeak < 1.0e-5f) ? silentBlocks + 1 : 0;
}

void PufferProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PufferProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* PufferProcessor::createEditor()
{
    return new PufferEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PufferProcessor();
}
