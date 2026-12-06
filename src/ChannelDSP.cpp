#include "ChannelDSP.h"
#include <cmath>

ChannelDSP::~ChannelDSP()
{
    for (auto*& st : rnnState)
    {
        if (st != nullptr)
        {
            rnnoise_destroy(st);
            st = nullptr;
        }
    }
}

void ChannelDSP::prepare(double sampleRate, int maxBlockSize, int numChannels)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    currentNumChannels = numChannels;

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = currentSampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(maxBlockSize);
    spec.numChannels = static_cast<juce::uint32>(numChannels);

    lowShelf.prepare(spec);
    midPeak.prepare(spec);
    highShelf.prepare(spec);

    lastLowDb = 999.0f; // force coefficient update
    lastMidDb = 999.0f;
    lastHighDb = 999.0f;
    updateEQCoefficients();

    compressor.prepare(spec);
    compressor.setAttack(10.0f);
    compressor.setRelease(100.0f);
    lastCompThresh = 999.0f;
    lastCompRatio = 999.0f;
    updateCompressor();

    gateAttackCoeff        = std::exp(-1.0f / static_cast<float>(0.0015 * currentSampleRate));
    gateReleaseCoeff       = std::exp(-1.0f / static_cast<float>(0.120  * currentSampleRate));
    gateDetectAttackCoeff  = std::exp(-1.0f / static_cast<float>(0.001  * currentSampleRate));
    gateDetectReleaseCoeff = std::exp(-1.0f / static_cast<float>(0.040  * currentSampleRate));
    gateHoldSamples        = static_cast<int>(0.085 * currentSampleRate);
    gateHoldCounter        = 0;
    gateIsOpen             = false;
    gateEnvelope           = 0.0f;
    gateGain               = 0.0f;

    // 90 Hz 1-pole sidechain HPF coefficient
    gateHpfCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 90.0f / static_cast<float>(currentSampleRate));
    gateHpfPrevIn = 0.0f;
    gateHpfPrevOut = 0.0f;

    // RNNoise Neural Denoiser
    for (auto*& st : rnnState)
    {
        if (st == nullptr)
            st = rnnoise_create(nullptr);
    }
    for (auto& b : rnnInBuf) b.fill(0.0f);
    for (auto& b : rnnOutBuf) b.fill(0.0f);
    rnnPos = 0;

    // Echo (max 1.0 second stereo delay)
    const int maxEchoSamples = static_cast<int>(currentSampleRate * 1.0) + 16;
    echoBufL.assign(static_cast<size_t>(maxEchoSamples), 0.0f);
    echoBufR.assign(static_cast<size_t>(maxEchoSamples), 0.0f);
    echoWritePos = 0;
    echoLpL = 0.0f;
    echoLpR = 0.0f;
    echoLpCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * 4500.0f / static_cast<float>(currentSampleRate));
    smoothedEchoSamples.reset(currentSampleRate, 0.03);
    smoothedEchoSamples.setCurrentAndTargetValue(
        static_cast<float>(params.echoTimeMs.load(std::memory_order_relaxed) * 0.001 * currentSampleRate));

    // Reverb
    reverb.prepare(spec);
    reverbParams.damping = 0.45f;
    reverbParams.width = 1.0f;
    reverbParams.freezeMode = 0.0f;
    lastReverbSize = -1.0f;
    lastReverbMix = -1.0f;
    updateReverb();

    smoothedGain.reset(currentSampleRate, 0.02);
    smoothedGain.setCurrentAndTargetValue(1.0f);
}

void ChannelDSP::reset()
{
    lowShelf.reset();
    midPeak.reset();
    highShelf.reset();
    compressor.reset();
    gateEnvelope = 0.0f;
    gateGain = 0.0f;
    gateHoldCounter = 0;
    gateIsOpen = false;
    gateHpfPrevIn = 0.0f;
    gateHpfPrevOut = 0.0f;
    for (auto& b : rnnInBuf) b.fill(0.0f);
    for (auto& b : rnnOutBuf) b.fill(0.0f);
    rnnPos = 0;
    std::fill(echoBufL.begin(), echoBufL.end(), 0.0f);
    std::fill(echoBufR.begin(), echoBufR.end(), 0.0f);
    echoWritePos = 0;
    echoLpL = 0.0f;
    echoLpR = 0.0f;
    reverb.reset();
    peakL.store(0.0f, std::memory_order_relaxed);
    peakR.store(0.0f, std::memory_order_relaxed);
}

void ChannelDSP::updateEQCoefficients()
{
    const float lowDb  = params.eqLowGainDb.load(std::memory_order_relaxed);
    const float midDb  = params.eqMidGainDb.load(std::memory_order_relaxed);
    const float highDb = params.eqHighGainDb.load(std::memory_order_relaxed);

    if (std::abs(lowDb - lastLowDb) > 0.01f)
    {
        lastLowDb = lowDb;
        *lowShelf.state = *juce::dsp::IIR::Coefficients<float>::makeLowShelf(
            currentSampleRate, 120.0f, 0.707f, juce::Decibels::decibelsToGain(lowDb));
    }
    if (std::abs(midDb - lastMidDb) > 0.01f)
    {
        lastMidDb = midDb;
        *midPeak.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, 1000.0f, 0.8f, juce::Decibels::decibelsToGain(midDb));
    }
    if (std::abs(highDb - lastHighDb) > 0.01f)
    {
        lastHighDb = highDb;
        *highShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
            currentSampleRate, 6000.0f, 0.707f, juce::Decibels::decibelsToGain(highDb));
    }
}

void ChannelDSP::updateCompressor()
{
    const float thresh = params.compThresholdDb.load(std::memory_order_relaxed);
    const float ratio  = juce::jlimit(1.0f, 20.0f, params.compRatio.load(std::memory_order_relaxed));

    if (std::abs(thresh - lastCompThresh) > 0.05f)
    {
        lastCompThresh = thresh;
        compressor.setThreshold(thresh);
    }
    if (std::abs(ratio - lastCompRatio) > 0.05f)
    {
        lastCompRatio = ratio;
        compressor.setRatio(ratio);
    }
}

void ChannelDSP::updateReverb()
{
    const float size = juce::jlimit(0.0f, 1.0f, params.reverbSize.load(std::memory_order_relaxed));
    const float mix  = juce::jlimit(0.0f, 1.0f, params.reverbMix.load(std::memory_order_relaxed));

    if (std::abs(size - lastReverbSize) > 0.002f || std::abs(mix - lastReverbMix) > 0.002f)
    {
        lastReverbSize = size;
        lastReverbMix = mix;
        reverbParams.roomSize = size;
        reverbParams.wetLevel = mix;
        reverbParams.dryLevel = 1.0f - mix * 0.35f;
        reverb.setParameters(reverbParams);
    }
}

void ChannelDSP::processEcho(juce::AudioBuffer<float>& buffer)
{
    const int bufLen = static_cast<int>(echoBufL.size());
    if (bufLen <= 2)
        return;

    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    const float timeMs = juce::jlimit(40.0f, 800.0f, params.echoTimeMs.load(std::memory_order_relaxed));
    const float feedback = juce::jlimit(0.0f, 0.85f, params.echoFeedback.load(std::memory_order_relaxed));
    const float mix = juce::jlimit(0.0f, 1.0f, params.echoMix.load(std::memory_order_relaxed));

    const float targetDelaySamples = juce::jlimit(1.0f, static_cast<float>(bufLen - 2),
                                                  timeMs * 0.001f * static_cast<float>(currentSampleRate));
    smoothedEchoSamples.setTargetValue(targetDelaySamples);

    float* chL = buffer.getWritePointer(0);
    float* chR = numCh > 1 ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const float delaySamp = smoothedEchoSamples.getNextValue();
        float readPos = static_cast<float>(echoWritePos) - delaySamp;
        if (readPos < 0.0f)
            readPos += static_cast<float>(bufLen);

        const int idx0 = static_cast<int>(readPos) % bufLen;
        const int idx1 = (idx0 + 1) % bufLen;
        const float frac = readPos - std::floor(readPos);

        const float delL = echoBufL[static_cast<size_t>(idx0)] * (1.0f - frac)
                         + echoBufL[static_cast<size_t>(idx1)] * frac;
        const float delR = echoBufR[static_cast<size_t>(idx0)] * (1.0f - frac)
                         + echoBufR[static_cast<size_t>(idx1)] * frac;

        // Warm 1-pole LP damping in feedback loop
        echoLpL = (1.0f - echoLpCoeff) * delL + echoLpCoeff * echoLpL;
        echoLpR = (1.0f - echoLpCoeff) * delR + echoLpCoeff * echoLpR;

        const float inL = chL[i];
        const float inR = (chR != nullptr) ? chR[i] : inL;

        echoBufL[static_cast<size_t>(echoWritePos)] = juce::jlimit(-2.0f, 2.0f, inL + echoLpL * feedback);
        echoBufR[static_cast<size_t>(echoWritePos)] = juce::jlimit(-2.0f, 2.0f, inR + echoLpR * feedback);

        chL[i] = inL + delL * mix;
        if (chR != nullptr)
            chR[i] = inR + delR * mix;

        if (++echoWritePos >= bufLen)
            echoWritePos = 0;
    }
}

void ChannelDSP::process(juce::AudioBuffer<float>& buffer, bool isMuted)
{
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples == 0 || numCh == 0)
        return;

    // 1. RNNoise Neural Noise Suppression + Noise Gate
    if (params.gateEnabled.load(std::memory_order_relaxed))
    {
        processRNNoise(buffer);

        const float threshDb = params.gateThresholdDb.load(std::memory_order_relaxed);
        const float openThresh  = juce::Decibels::decibelsToGain(threshDb);
        const float closeThresh = openThresh * 0.631f; // ~4 dB hysteresis

        for (int i = 0; i < numSamples; ++i)
        {
            // Sum/average across channels for detector
            float detectorIn = 0.0f;
            for (int c = 0; c < numCh; ++c)
                detectorIn += buffer.getSample(c, i);
            detectorIn /= static_cast<float>(numCh);

            // Sidechain 90 Hz HPF to reject low-frequency rumble/fan noise
            const float hpfOut = gateHpfCoeff * (gateHpfPrevOut + detectorIn - gateHpfPrevIn);
            gateHpfPrevIn = detectorIn;
            gateHpfPrevOut = hpfOut;

            const float absSample = std::abs(hpfOut);
            if (absSample > gateEnvelope)
                gateEnvelope = gateDetectAttackCoeff * gateEnvelope + (1.0f - gateDetectAttackCoeff) * absSample;
            else
                gateEnvelope = gateDetectReleaseCoeff * gateEnvelope + (1.0f - gateDetectReleaseCoeff) * absSample;

            if (gateEnvelope >= openThresh)
            {
                gateIsOpen = true;
                gateHoldCounter = gateHoldSamples;
            }
            else if (gateIsOpen)
            {
                if (gateEnvelope >= closeThresh)
                {
                    gateHoldCounter = gateHoldSamples;
                }
                else if (gateHoldCounter > 0)
                {
                    --gateHoldCounter;
                }
                else
                {
                    gateIsOpen = false;
                }
            }

            const float targetGate = gateIsOpen ? 1.0f : 0.0f;
            const float coeff = (targetGate > gateGain) ? gateAttackCoeff : gateReleaseCoeff;
            gateGain = coeff * gateGain + (1.0f - coeff) * targetGate;
            if (gateGain < 1.0e-5f)
                gateGain = 0.0f;

            for (int c = 0; c < numCh; ++c)
                buffer.setSample(c, i, buffer.getSample(c, i) * gateGain);
        }
    }

    // 2. 3-Band EQ
    if (params.eqEnabled.load(std::memory_order_relaxed))
    {
        updateEQCoefficients();
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        lowShelf.process(ctx);
        midPeak.process(ctx);
        highShelf.process(ctx);
    }

    // 3. Compressor + Makeup
    if (params.compEnabled.load(std::memory_order_relaxed))
    {
        updateCompressor();
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        compressor.process(ctx);

        const float makeupLin = juce::Decibels::decibelsToGain(
            params.compMakeupDb.load(std::memory_order_relaxed));
        if (std::abs(makeupLin - 1.0f) > 0.001f)
            buffer.applyGain(makeupLin);
    }

    // 4. Stereo Echo (Delay)
    if (params.echoEnabled.load(std::memory_order_relaxed))
        processEcho(buffer);

    // 5. Reverb
    if (params.reverbEnabled.load(std::memory_order_relaxed))
    {
        updateReverb();
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        reverb.process(ctx);
    }

    // 6. Fader Gain & Mute
    float targetGain = 0.0f;
    if (!isMuted)
    {
        const float db = params.gainDb.load(std::memory_order_relaxed);
        targetGain = (db <= -59.5f) ? 0.0f : juce::Decibels::decibelsToGain(db);
    }
    smoothedGain.setTargetValue(targetGain);

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = smoothedGain.getNextValue();
        for (int c = 0; c < numCh; ++c)
            buffer.setSample(c, i, buffer.getSample(c, i) * g);
    }

    // 5. Update Peak Meters
    float maxL = 0.0f;
    float maxR = 0.0f;
    const float* ch0 = buffer.getReadPointer(0);
    for (int i = 0; i < numSamples; ++i)
        maxL = juce::jmax(maxL, std::abs(ch0[i]));

    if (numCh > 1)
    {
        const float* ch1 = buffer.getReadPointer(1);
        for (int i = 0; i < numSamples; ++i)
            maxR = juce::jmax(maxR, std::abs(ch1[i]));
    }
    else
    {
        maxR = maxL;
    }

    // Store max with atomic CAS or simple max-hold for UI polling
    float prevL = peakL.load(std::memory_order_relaxed);
    if (maxL > prevL) peakL.store(maxL, std::memory_order_relaxed);
    float prevR = peakR.load(std::memory_order_relaxed);
    if (maxR > prevR) peakR.store(maxR, std::memory_order_relaxed);
}

void ChannelDSP::processRNNoise(juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numCh = juce::jmin(2, buffer.getNumChannels());
    if (numSamples == 0 || numCh == 0 || rnnState[0] == nullptr)
        return;

    constexpr float toInt16   = 32767.0f;
    constexpr float fromInt16 = 1.0f / 32767.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < numCh; ++c)
        {
            const float inSample = buffer.getSample(c, i);
            buffer.setSample(c, i, rnnOutBuf[c][rnnPos] * fromInt16);
            rnnInBuf[c][rnnPos] = inSample * toInt16;
        }

        ++rnnPos;
        if (rnnPos >= rnnFrameSize)
        {
            for (int c = 0; c < numCh; ++c)
            {
                if (rnnState[c] != nullptr)
                    rnnoise_process_frame(rnnState[c], rnnOutBuf[c].data(), rnnInBuf[c].data());
            }
            rnnPos = 0;
        }
    }
}
